"""Checks the C rules that clang-tidy can't express (docs/decisions/0005-c-rules-lint.md).

Usage: c_rules.py <file>...   (paths relative to the current directory)

Rules:
  banned       strcpy, strcat, sprintf, gets, atoi, atof, rand, srand, time,
               localtime, and mktime are never called (docs/BRIEF.md §9.5).
  sim-alloc    malloc, calloc, realloc, and free are never called in src/sim/.
  sim-float    float and double never appear in src/sim/.
  nolint       Every NOLINT names its check and gives a reason:
               // NOLINT(check-name): reason
  prefix       Every name a header declares at file scope starts with its
               module's prefix, as PREFIXES maps them.
  void-result  An OT_MUST_USE result is never discarded with a (void) cast.

Prints one line per finding, as file:line: rule: message, and exits 1 when
there is any.
"""

import re
import sys
from dataclasses import dataclass
from itertools import pairwise
from pathlib import Path

BANNED = frozenset(
    {
        "strcpy",
        "strcat",
        "sprintf",
        "gets",
        "atoi",
        "atof",
        "rand",
        "srand",
        "time",
        "localtime",
        "mktime",
    }
)
SIM_ALLOC = frozenset({"malloc", "calloc", "realloc", "free"})
SIM_FLOAT = frozenset({"float", "double"})

# Folder prefix -> the name prefixes its headers may declare. The first folder
# that matches wins. A header in a folder with no entry fails the check.
PREFIXES: tuple[tuple[str, tuple[str, ...]], ...] = (
    # ot_err is the project's one error type, named in docs/BRIEF.md §9.2.
    ("src/core/", ("core_", "ot_")),
    ("src/platform/", ("plat_",)),
    ("src/sim/", ("sim_",)),
    ("src/render/", ("ren_",)),
    ("src/ui/", ("ui_",)),
    ("src/net/", ("net_",)),
    ("tests/", ("ot_",)),
)

NOLINT_OK = re.compile(r"NOLINT(?:NEXTLINE|BEGIN|END)?\([\w.*,-]+\): \S")
TOKEN = re.compile(
    r"""
      (?P<comment>//[^\n]*|/\*.*?\*/)
    | (?P<string>"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*')
    | (?P<directive>^[ \t]*\#(?:[^\n\\]|\\.)*)
    | (?P<ident>[A-Za-z_]\w*)
    | (?P<punct>[(){};,=*\[\]])
    | (?P<space>\s+)
    | (?P<other>.)
    """,
    re.VERBOSE | re.DOTALL | re.MULTILINE,
)
DEFINE = re.compile(r"#\s*define\s+(\w+)")


@dataclass(frozen=True)
class Token:
    kind: str
    text: str
    line: int


@dataclass(frozen=True)
class Finding:
    path: str
    line: int
    rule: str
    message: str

    def __str__(self) -> str:
        return f"{self.path}:{self.line}: {self.rule}: {self.message}"


def tokenize(source: str) -> list[Token]:
    """Splits C source into tokens, keeping comments and directives whole."""
    tokens: list[Token] = []
    line = 1
    for match in TOKEN.finditer(source):
        kind = match.lastgroup
        if kind is None:
            continue
        text = match.group()
        if kind != "space":
            tokens.append(Token(kind, text, line))
        line += text.count("\n")
    return tokens


def code(tokens: list[Token]) -> list[Token]:
    """Returns the tokens of C code proper: no comments, strings, or directives."""
    return [t for t in tokens if t.kind in ("ident", "punct", "other")]


def calls(tokens: list[Token], names: frozenset[str]) -> list[Token]:
    """Returns each identifier in names that is followed by an opening parenthesis."""
    return [
        t
        for t, after in pairwise(tokens)
        if t.kind == "ident" and t.text in names and after.text == "("
    ]


def statements(tokens: list[Token]) -> list[list[Token]]:
    """Splits file-scope code into statements that end at ; or a closing brace at depth 0."""
    result: list[list[Token]] = []
    current: list[Token] = []
    depth = 0
    for t in tokens:
        current.append(t)
        if t.text in ("{", "(", "["):
            depth += 1
        if t.text in ("}", ")", "]"):
            depth -= 1
        ends_function_body = t.text == "}" and depth == 0 and not _is_type_body(current)
        if (t.text == ";" and depth == 0) or ends_function_body:
            result.append(current)
            current = []
    return result


def _is_type_body(statement: list[Token]) -> bool:
    words = [t.text for t in statement if t.kind == "ident"]
    return any(word in ("struct", "enum", "union") for word in words[:3]) and "(" not in [
        t.text for t in statement[: _first_brace(statement)]
    ]


def _first_brace(statement: list[Token]) -> int:
    for index, t in enumerate(statement):
        if t.text == "{":
            return index
    return len(statement)


def declared_names(statement: list[Token]) -> list[Token]:
    """Returns the file-scope names one statement declares, at depth 0 or as enum constants."""
    if statement and statement[0].text in ("_Static_assert", "static_assert"):
        return []
    names: list[Token] = []
    depth = 0
    first_paren: Token | None = None
    previous: Token | None = None
    last_ident: Token | None = None
    is_enum = any(t.text == "enum" for t in statement[:3])
    for t in statement:
        if t.text in ("{", "(", "["):
            if t.text == "(" and depth == 0 and first_paren is None and previous is not None:
                first_paren = previous
            if t.text == "{" and depth == 0 and previous is not None and previous.kind == "ident":
                names.append(previous)  # struct, enum, or union tag
            depth += 1
        elif t.text in ("}", ")", "]"):
            depth -= 1
        elif (
            is_enum
            and depth == 1
            and t.kind == "ident"
            and previous is not None
            and previous.text in ("{", ",")
        ):
            names.append(t)
        elif depth == 0 and t.kind == "ident":
            last_ident = t
        previous = t
    if first_paren is not None and first_paren.kind == "ident":
        names.append(first_paren)  # function
    elif last_ident is not None and last_ident.text not in ("struct", "enum", "union"):
        names.append(last_ident)  # typedef or variable
    return names


def check_prefixes(path: str, tokens: list[Token]) -> list[Finding]:
    allowed = next((prefixes for folder, prefixes in PREFIXES if path.startswith(folder)), None)
    if allowed is None:
        return [
            Finding(path, 1, "prefix", "no module prefix is defined for this folder in c_rules.py")
        ]
    findings: list[Finding] = []
    names = [
        Token("ident", m.group(1), t.line)
        for t in tokens
        if t.kind == "directive"
        for m in [DEFINE.match(t.text.strip())]
        if m
    ]
    for statement in statements(code(tokens)):
        names.extend(declared_names(statement))
    for name in names:
        if not name.text.lower().startswith(allowed):
            expected = " or ".join(allowed)
            findings.append(
                Finding(path, name.line, "prefix", f"'{name.text}' must start with {expected}")
            )
    return findings


def check_file(path: str, source: str, must_use: frozenset[str]) -> list[Finding]:
    tokens = tokenize(source)
    c_code = code(tokens)
    findings = [
        Finding(path, t.line, "banned", f"'{t.text}' is banned") for t in calls(c_code, BANNED)
    ]
    if path.startswith("src/sim/"):
        findings += [
            Finding(path, t.line, "sim-alloc", f"'{t.text}' in the simulation")
            for t in calls(c_code, SIM_ALLOC)
        ]
        findings += [
            Finding(path, t.line, "sim-float", f"'{t.text}' in the simulation")
            for t in c_code
            if t.text in SIM_FLOAT
        ]
    for t in tokens:
        if t.kind == "comment" and "NOLINT" in t.text and not NOLINT_OK.search(t.text):
            findings.append(Finding(path, t.line, "nolint", "write // NOLINT(check-name): reason"))
    findings += _void_casts(path, c_code, must_use)
    if path.endswith(".h"):
        findings += check_prefixes(path, tokens)
    return findings


def _void_casts(path: str, c_code: list[Token], must_use: frozenset[str]) -> list[Finding]:
    """Reports `(void) name(` where name was declared OT_MUST_USE."""
    findings: list[Finding] = []
    for i in range(len(c_code) - 4):
        window = [t.text for t in c_code[i : i + 5]]
        if window[:3] == ["(", "void", ")"] and window[3] in must_use and window[4] == "(":
            name = c_code[i + 3]
            message = f"the result of '{name.text}' is discarded"
            findings.append(Finding(path, name.line, "void-result", message))
    return findings


def must_use_functions(sources: dict[str, str]) -> frozenset[str]:
    """Returns the names of every function declared with OT_MUST_USE."""
    names: set[str] = set()
    for source in sources.values():
        for statement in statements(code(tokenize(source))):
            if any(t.text == "OT_MUST_USE" for t in statement):
                names.update(t.text for t in declared_names(statement))
    return frozenset(names)


def main(argv: list[str]) -> int:
    if not argv:
        print(__doc__, file=sys.stderr)
        return 2
    sources = {path: Path(path).read_text(encoding="utf-8") for path in argv}
    must_use = must_use_functions(sources)
    findings = [f for path, source in sources.items() for f in check_file(path, source, must_use)]
    for finding in findings:
        print(finding)
    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
