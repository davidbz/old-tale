"""Checks that every name a header declares at file scope has its module's prefix.

Usage:
    prefixes.py flags <compile_commands.json>
        Prints the -I, -isystem, and -D flags of the compile database, one per
        line, for running clang on a header the way the build does.
    prefixes.py check [--root <dir>] <dump-dir> <header>...
        Reads <dump-dir>/<header>.ast.json (clang -Xclang -ast-dump=json) and
        <dump-dir>/<header>.defs (clang -E -dD) for each header, as
        tools/lint/c_lint.sh writes them, and checks the names. With --root,
        each header is checked as its path relative to <dir>, so the test
        fixtures in tools/lint/fixtures/prefixes/ map like src/.

The names are the ones clang sees: functions, variables, typedefs, struct,
union, and enum tags (nested ones too, since C puts them at file scope), enum
constants, and macros. A name passes when it starts with a prefix that
PREFIXES gives the header's folder, in any case. A `const` variable may add
the `k_` that clang-tidy requires: k_plat_table. A header in a folder with no
entry fails. See docs/decisions/0006-module-prefixes.md.

Prints file:line: prefix: message for each finding, and exits 1 when there is
any, 2 on bad usage.
"""

import json
import shlex
import sys
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# Path prefix -> allowed name prefixes. The first match wins.
PREFIXES: tuple[tuple[str, tuple[str, ...]], ...] = (
    # The project's one error type keeps the name the brief gives it (§9.2).
    ("src/core/ot_err.h", ("ot_",)),
    ("src/core/", ("core_",)),
    ("src/platform/", ("plat_",)),
    ("src/sim/", ("sim_",)),
    ("src/render/", ("ren_",)),
    ("src/ui/", ("ui_",)),
    ("src/net/", ("net_",)),
    ("tests/", ("ot_",)),
)

DECL_KINDS = frozenset(
    {"FunctionDecl", "VarDecl", "TypedefDecl", "RecordDecl", "EnumDecl", "EnumConstantDecl"}
)
# Tags and enum constants are file-scope names in C even when they are nested.
NESTED_KINDS = frozenset({"RecordDecl", "EnumDecl", "EnumConstantDecl"})
FLAG_WITH_VALUE = frozenset({"-I", "-isystem"})
JOINED_FLAGS = ("-I", "-D", "-isystem")
USAGE_ARGS = 2

type Json = dict[str, object]


@dataclass(frozen=True)
class Name:
    line: int
    kind: str
    text: str
    is_const: bool = False


@dataclass(frozen=True)
class Finding:
    path: str
    line: int
    message: str

    def __str__(self) -> str:
        return f"{self.path}:{self.line}: prefix: {self.message}"


def include_flags(compile_db: str) -> list[str]:
    """Returns every -I, -isystem, and -D flag in the compile database, without repeats."""
    entries: list[dict[str, str]] = json.loads(Path(compile_db).read_text(encoding="utf-8"))
    flags: list[str] = []
    seen: set[tuple[str, ...]] = set()
    for entry in entries:
        args = shlex.split(entry["command"])
        for i, arg in enumerate(args):
            flag: tuple[str, ...] = ()
            if arg in FLAG_WITH_VALUE and i + 1 < len(args):
                flag = (arg, args[i + 1])
            elif arg.startswith(JOINED_FLAGS) and arg not in FLAG_WITH_VALUE:
                flag = (arg,)
            if flag and flag not in seen:
                seen.add(flag)
                flags.extend(flag)
    return flags


def _file_of(loc: Json) -> str | None:
    for key in ("spellingLoc", "expansionLoc"):
        inner = loc.get(key)
        if isinstance(inner, dict) and isinstance(inner.get("file"), str):
            return str(inner["file"])
    value = loc.get("file")
    return value if isinstance(value, str) else None


def _is_const(node: Json) -> bool:
    node_type = node.get("type")
    qual = node_type.get("qualType") if isinstance(node_type, dict) else None
    return node.get("kind") == "VarDecl" and isinstance(qual, str) and qual.startswith("const ")


def _children(node: Json) -> list[Json]:
    inner = node.get("inner")
    return [child for child in inner if isinstance(child, dict)] if isinstance(inner, list) else []


def ast_names(ast: Json, header: str) -> list[Name]:
    """Returns the file-scope names in clang's JSON AST whose location is in header.

    Clang prints a location's file and line only when they differ from the last
    ones it printed, so the walk visits every location in print order and
    carries the current file and line forward.
    """
    target = (ROOT / header).resolve()
    names: list[Name] = []
    current: dict[str, object] = {"file": None, "line": None}

    def update(loc: object) -> None:
        if not isinstance(loc, dict):
            return
        spelling = loc.get("spellingLoc")
        source = spelling if isinstance(spelling, dict) else loc
        found = _file_of(loc)
        if found is not None:
            current["file"] = found
        if isinstance(source.get("line"), int):
            current["line"] = source["line"]

    def visit(node: Json, depth: int) -> None:
        loc = node.get("loc")
        update(loc)
        node_file = current["file"]
        node_line = current["line"]
        node_range = node.get("range")
        if isinstance(node_range, dict):
            update(node_range.get("begin"))
            update(node_range.get("end"))
        kind = node.get("kind")
        is_name = (
            kind in DECL_KINDS
            and bool(node.get("name"))
            and not node.get("isImplicit")
            and (depth == 1 or kind in NESTED_KINDS)
        )
        in_header = (
            isinstance(loc, dict)
            and bool(loc)
            and isinstance(node_file, str)
            and isinstance(node_line, int)
            and (ROOT / node_file).resolve() == target
        )
        if is_name and in_header and isinstance(node_line, int):
            names.append(Name(node_line, str(kind), str(node["name"]), _is_const(node)))
        for child in _children(node):
            visit(child, depth + 1)

    visit(ast, 0)
    return names


def macro_names(defs: str, header: str) -> list[Name]:
    """Returns the macros that `clang -E -dD` output defines in header itself."""
    target = (ROOT / header).resolve()
    names: list[Name] = []
    current: Path | None = None
    line = 0
    for text in defs.splitlines():
        if text.startswith("# ") and '"' in text:
            current = (ROOT / text.split('"')[1]).resolve()
            line = int(text.split()[1])
            continue
        if text.startswith("#define ") and current == target:
            names.append(Name(line, "macro", text.split()[1].split("(")[0]))
        line += 1
    return names


def check(header: str, names: list[Name]) -> list[Finding]:
    """Returns a finding for each name without the prefix that PREFIXES gives header."""
    allowed = next((prefixes for path, prefixes in PREFIXES if header.startswith(path)), None)
    if allowed is None:
        return [Finding(header, 1, "no module prefix is defined for this folder in prefixes.py")]
    findings: list[Finding] = []
    for name in names:
        prefixes = allowed + tuple(f"k_{p}" for p in allowed) if name.is_const else allowed
        if not name.text.lower().startswith(prefixes):
            message = f"{name.kind} '{name.text}' must start with {' or '.join(prefixes)}"
            findings.append(Finding(header, name.line, message))
    return findings


def check_dumps(dump_dir: str, headers: list[str], root: str = "") -> list[Finding]:
    findings: list[Finding] = []
    for header in headers:
        ast: Json = json.loads(Path(dump_dir, f"{header}.ast.json").read_text(encoding="utf-8"))
        defs = Path(dump_dir, f"{header}.defs").read_text(encoding="utf-8")
        logical = Path(header).relative_to(root).as_posix() if root else header
        findings += check(logical, ast_names(ast, header) + macro_names(defs, header))
    return findings


def main(argv: list[str]) -> int:
    if len(argv) < USAGE_ARGS or argv[0] not in ("flags", "check"):
        print(__doc__, file=sys.stderr)
        return 2
    if argv[0] == "flags":
        print("\n".join(include_flags(argv[1])))
        return 0
    args = argv[1:]
    root = ""
    if args[:1] == ["--root"]:
        if len(args) < USAGE_ARGS + 1:
            print(__doc__, file=sys.stderr)
            return 2
        root, args = args[1], args[2:]
    findings = check_dumps(args[0], args[1:], root)
    for finding in findings:
        print(finding)
    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
