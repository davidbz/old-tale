"""Checks that every file-scope name in a header has its module's prefix (ADR 0006)."""

import json
import shlex
import sys
from collections.abc import Callable
from dataclasses import dataclass
from pathlib import Path

USAGE = (
    "usage: prefixes.py flags <compile_commands.json>\n"
    "       prefixes.py check [--root <dir>] <dump-dir> <header>..."
)
EXIT_FINDINGS = 1
EXIT_USAGE = 2

ROOT = Path(__file__).resolve().parents[2]

PREFIXES: tuple[tuple[str, tuple[str, ...]], ...] = (
    ("src/core/ot_err.h", ("ot_",)),
    ("src/core/", ("core_",)),
    ("src/platform/", ("plat_",)),
    ("src/sim/", ("sim_",)),
    ("src/render/", ("ren_",)),
    ("src/ui/", ("ui_",)),
    ("src/net/", ("net_",)),
    ("tools/spritetracer/", ("tracer_",)),
    ("tests/", ("ot_",)),
)

# Fixed by libFuzzer, so allowed in any header.
EXTERNAL_NAMES = frozenset({"LLVMFuzzerTestOneInput"})

DECL_KINDS = frozenset(
    {"FunctionDecl", "VarDecl", "TypedefDecl", "RecordDecl", "EnumDecl", "EnumConstantDecl"}
)
# C puts nested tags and enum constants at file scope.
NESTED_KINDS = frozenset({"RecordDecl", "EnumDecl", "EnumConstantDecl"})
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


class CompileDbError(TypeError):
    """A compile database entry has neither `command` nor `arguments`."""

    def __init__(self, path: str) -> None:
        super().__init__(f"{path}: an entry has neither command nor arguments")


def include_flags(compile_db: str) -> list[str]:
    entries: list[dict[str, object]] = json.loads(Path(compile_db).read_text(encoding="utf-8"))
    flags: list[str] = []
    seen: set[tuple[str, str]] = set()
    for entry in entries:
        arguments = entry.get("arguments")
        command = entry.get("command")
        if isinstance(arguments, list):
            args = [str(a) for a in arguments]
        elif isinstance(command, str):
            args = shlex.split(command)
        else:
            raise CompileDbError(compile_db)
        directory = Path(str(entry.get("directory", ".")))
        for i in range(len(args)):
            flag = _flag_at(args, i)
            if flag is None:
                continue
            name, value = flag
            if name != "-D" and not Path(value).is_absolute():
                value = str((directory / value).resolve())
            if (name, value) not in seen:
                seen.add((name, value))
                flags.extend([name, value])
    return flags


def _flag_at(args: list[str], i: int) -> tuple[str, str] | None:
    """Returns the (-I | -isystem | -D, value) flag that starts at args[i], if any."""
    arg = args[i]
    for name in ("-isystem", "-I", "-D"):
        if arg == name:
            return (name, args[i + 1]) if i + 1 < len(args) else None
        if arg.startswith(name):
            return name, arg[len(name) :]
    return None


def _is_const(node: Json) -> bool:
    """A pointer to const (`const int *p`) can still change."""
    node_type = node.get("type")
    qual = node_type.get("qualType") if isinstance(node_type, dict) else None
    if node.get("kind") != "VarDecl" or not isinstance(qual, str):
        return False
    base = qual.split("[")[0].strip()
    if "*" in base:
        return base.endswith("const")
    return base.startswith("const ") or " const" in base


def _children(node: Json) -> list[Json]:
    inner = node.get("inner")
    return [child for child in inner if isinstance(child, dict)] if isinstance(inner, list) else []


def ast_names(ast: Json, header: str) -> list[Name]:
    """Clang omits a location's file and line when they repeat the last ones printed."""
    target = (ROOT / header).resolve()
    names: list[Name] = []
    state: dict[str, object] = {"file": None, "line": None}

    def apply(part: object) -> None:
        if isinstance(part, dict):
            if isinstance(part.get("file"), str):
                state["file"] = part["file"]
            if isinstance(part.get("line"), int):
                state["line"] = part["line"]

    def update(loc: object) -> None:
        if not isinstance(loc, dict):
            return
        if "spellingLoc" in loc or "expansionLoc" in loc:
            apply(loc.get("spellingLoc"))
            apply(loc.get("expansionLoc"))
            return
        apply(loc)

    def visit(node: Json, depth: int) -> None:
        loc = node.get("loc")
        update(loc)
        node_file, node_line = state["file"], state["line"]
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
        if (
            is_name
            and isinstance(loc, dict)
            and bool(loc)
            and isinstance(node_file, str)
            and isinstance(node_line, int)
            and (ROOT / node_file).resolve() == target
        ):
            names.append(Name(node_line, str(kind), str(node["name"]), _is_const(node)))
        for child in _children(node):
            if kind == "FunctionDecl":
                _skip(child, update)
                continue
            visit(child, depth + 1)

    visit(ast, 0)
    return names


def _skip(node: Json, update: Callable[[object], None]) -> None:
    """Applies a subtree's locations to the walk's state without collecting names."""
    update(node.get("loc"))
    node_range = node.get("range")
    if isinstance(node_range, dict):
        update(node_range.get("begin"))
        update(node_range.get("end"))
    for child in _children(node):
        _skip(child, update)


def macro_names(defs: str, header: str) -> list[Name]:
    """Returns the macros that `clang -E -dD` output defines in header itself."""
    target = (ROOT / header).resolve()
    names: list[Name] = []
    current: Path | None = None
    line = 0
    seen: set[str] = set()
    for text in defs.splitlines():
        if text.startswith("# ") and '"' in text:
            current = (ROOT / text.split('"')[1]).resolve()
            line = int(text.split()[1])
            continue
        if text.startswith("#define ") and current == target:
            name = text.split()[1].split("(")[0]
            if name not in seen:
                seen.add(name)
                names.append(Name(line, "macro", name))
        line += 1
    return names


def check(header: str, names: list[Name]) -> list[Finding]:
    """Returns a finding for each name without the prefix that PREFIXES gives header."""
    allowed = next((prefixes for path, prefixes in PREFIXES if header.startswith(path)), None)
    if allowed is None:
        return [Finding(header, 1, "no module prefix is defined for this folder in prefixes.py")]
    findings: list[Finding] = []
    for name in names:
        if name.text in EXTERNAL_NAMES:
            continue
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
        names = ast_names(ast, header) + macro_names(defs, header)
        if not any(name.kind == "macro" for name in names):
            # Every header has an include guard: no macro means the dump paths didn't match.
            findings.append(Finding(logical, 1, "no include guard found; was the header dumped?"))
        findings += check(logical, names)
    return findings


def main(argv: list[str]) -> int:
    if len(argv) < USAGE_ARGS or argv[0] not in ("flags", "check"):
        print(USAGE, file=sys.stderr)
        return EXIT_USAGE
    if argv[0] == "flags":
        try:
            print("\n".join(include_flags(argv[1])))
        except CompileDbError as error:
            print(error, file=sys.stderr)
            return EXIT_USAGE
        return 0
    args = argv[1:]
    root = ""
    if args[:1] == ["--root"]:
        if len(args) < USAGE_ARGS + 1:
            print(USAGE, file=sys.stderr)
            return EXIT_USAGE
        root, args = args[1], args[2:]
    findings = check_dumps(args[0], args[1:], root)
    for finding in findings:
        print(finding)
    return EXIT_FINDINGS if findings else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
