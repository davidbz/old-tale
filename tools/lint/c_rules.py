"""Checks the C rules that clang-tidy can't express (docs/decisions/0005-c-rules-lint.md).

Usage: c_rules.py <file>...   (paths inside this repository)

Rules:
    banned: strcpy, strcat, sprintf, gets, atoi, atof, rand, srand, time,
        localtime, and mktime are never called (docs/BRIEF.md §9.5).
    sim-alloc: no heap allocation calls in src/sim/.
    sim-float: no float, double, or floating-point literal in src/sim/.
    sim-include: src/sim/ includes no I/O, clock, math, or SDL header.
    nolint: every NOLINT names its check and gives a reason, as in
        // NOLINT(check-name): reason
    void-result: an OT_MUST_USE result is never discarded with a (void) cast.

Macro bodies are checked like code. Prints one line per finding, as
file:line: rule: message, and exits 1 when there is any, 2 on bad usage.
"""

import re
import sys
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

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
SIM = "src/sim/"
SIM_ALLOC = frozenset({"malloc", "calloc", "realloc", "free", "aligned_alloc", "strdup", "strndup"})
SIM_FLOAT = frozenset({"float", "double"})
SIM_INCLUDE = re.compile(r"#\s*include\s*[<\"](?:stdio|time|math|float|threads)\.h[>\"]|SDL")

NOLINT = re.compile(r"NOLINT\w*")
NOLINT_OK = re.compile(r"NOLINT(?:NEXTLINE|BEGIN|END)?\([\w.,-]+\): \S")
TOKEN = re.compile(
    r"""
    (?P<comment>//[^\n]*|/\*.*?\*/)
    | (?P<string>"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*')
    | (?P<directive>^[ \t]*\#(?:[^\n\\]|\\.)*)
    | (?P<number>\.?[0-9](?:[eEpP][+-]|[0-9A-Za-z_.])*)
    | (?P<ident>[A-Za-z_]\w*)
    | (?P<newline>\n)
    | (?P<space>[ \t\r\f\v]+)
    | (?P<other>.)
    """,
    re.VERBOSE | re.DOTALL | re.MULTILINE,
)
DEFINE = re.compile(r"#\s*define\s+\w+(?:\([^)]*\))?")
HEX = re.compile(r"0[xX]")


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


def tokenize(source: str, first_line: int = 1) -> list[Token]:
    """Splits C source into tokens, keeping comments and directives whole."""
    tokens: list[Token] = []
    line = first_line
    for match in TOKEN.finditer(source):
        kind = match.lastgroup
        if kind is None:
            continue
        text = match.group()
        if kind not in ("space", "newline"):
            tokens.append(Token(kind, text, line))
        line += text.count("\n")
    return tokens


def code(tokens: list[Token]) -> list[Token]:
    """Returns the code tokens, with each macro body tokenized in place of its #define."""
    result: list[Token] = []
    for t in tokens:
        if t.kind in ("ident", "number", "other"):
            result.append(t)
            continue
        define = DEFINE.match(t.text.strip()) if t.kind == "directive" else None
        if define:
            body = t.text.strip()[define.end() :].replace("\\\n", " \n")
            result.extend(x for x in tokenize(body, t.line) if x.kind != "comment")
    return result


def is_float_literal(text: str) -> bool:
    lowered = text.lower()
    if HEX.match(text):
        return "." in text or "p" in lowered
    return "." in text or "e" in lowered


def calls(tokens: list[Token], names: frozenset[str]) -> list[Token]:
    """Returns each name in names that is called as a function, not as a member."""
    found: list[Token] = []
    for i, t in enumerate(tokens[:-1]):
        member = i > 0 and (
            tokens[i - 1].text == "." or (i > 1 and tokens[i - 2].text + tokens[i - 1].text == "->")
        )
        if t.kind == "ident" and t.text in names and tokens[i + 1].text == "(" and not member:
            found.append(t)
    return found


def void_casts(tokens: list[Token], must_use: frozenset[str]) -> list[Token]:
    """Returns each OT_MUST_USE name called right after a (void) cast, through ! or (."""
    found: list[Token] = []
    for i in range(len(tokens) - 3):
        if [t.text for t in tokens[i : i + 3]] != ["(", "void", ")"]:
            continue
        j = i + 3
        while j < len(tokens) and tokens[j].text in ("!", "("):
            j += 1
        if j + 1 < len(tokens) and tokens[j].text in must_use and tokens[j + 1].text == "(":
            found.append(tokens[j])
    return found


def must_use_names(tokens: list[Token]) -> tuple[set[str], set[str]]:
    """Returns the (non-static, static) functions this file declares with OT_MUST_USE."""
    public: set[str] = set()
    static: set[str] = set()
    for i, t in enumerate(tokens):
        if t.text != "OT_MUST_USE":
            continue
        start = i
        while start > 0 and tokens[start - 1].text not in (";", "}", "{"):
            start -= 1
        end = i
        while end < len(tokens) and tokens[end].text != "(":
            end += 1
        if end == len(tokens) or tokens[end - 1].kind != "ident":
            continue
        is_static = any(x.text == "static" for x in tokens[start:i])
        (static if is_static else public).add(tokens[end - 1].text)
    return public, static


def check_file(path: str, source: str, public_must_use: frozenset[str]) -> list[Finding]:
    tokens = tokenize(source)
    c_code = code(tokens)
    findings = [
        Finding(path, t.line, "banned", f"'{t.text}' is banned") for t in calls(c_code, BANNED)
    ]
    if path.startswith(SIM):
        findings += [
            Finding(path, t.line, "sim-alloc", f"'{t.text}' in the simulation")
            for t in calls(c_code, SIM_ALLOC)
        ]
        findings += [
            Finding(path, t.line, "sim-float", f"'{t.text}' in the simulation")
            for t in c_code
            if t.text in SIM_FLOAT or (t.kind == "number" and is_float_literal(t.text))
        ]
        findings += [
            Finding(path, t.line, "sim-include", f"'{t.text.strip()}' in the simulation")
            for t in tokens
            if t.kind == "directive" and SIM_INCLUDE.search(t.text)
        ]
    for t in tokens:
        if t.kind != "comment":
            continue
        for match in NOLINT.finditer(t.text):
            if not NOLINT_OK.match(t.text, match.start()):
                findings.append(
                    Finding(path, t.line, "nolint", "write // NOLINT(check-name): reason")
                )
    _, static_must_use = must_use_names(c_code)
    must_use = public_must_use | static_must_use
    findings += [
        Finding(path, t.line, "void-result", f"the result of '{t.text}' is discarded")
        for t in void_casts(c_code, must_use)
    ]
    return findings


def repo_path(name: str) -> str | None:
    """Returns name as a path relative to the repository root, or None if it is outside."""
    path = Path(name).resolve()
    if not path.is_relative_to(ROOT):
        return None
    return path.relative_to(ROOT).as_posix()


def main(argv: list[str]) -> int:
    if not argv:
        print(__doc__, file=sys.stderr)
        return 2
    sources: dict[str, str] = {}
    for name in argv:
        path = repo_path(name)
        if path is None:
            print(f"{name}: not inside {ROOT}", file=sys.stderr)
            return 2
        sources[path] = (ROOT / path).read_text(encoding="utf-8")
    public: set[str] = set()
    for source in sources.values():
        public |= must_use_names(code(tokenize(source)))[0]
    findings = [
        f for path, source in sources.items() for f in check_file(path, source, frozenset(public))
    ]
    for finding in findings:
        print(finding)
    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
