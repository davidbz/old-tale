"""The guardrail check (docs/BRIEF.md §14): a PR must not weaken a check.

Usage:
    guardrails.py --labels-json '["a", "b"]' <changes> <base-dir> <head-dir> <codeowners>

<changes> lists the changed paths, NUL-separated, as `git diff -z --name-only`
prints them, so any file name survives. <base-dir>/<path> and
<head-dir>/<path> hold the file before and after the PR, and a missing file
means it doesn't exist on that side.
tools/lint/guardrails.sh gathers all of these with git; this script only
reads them.

Each rule compares a file's base and head text. A finding is an error that
fails the check, unless the PR has the owner's `approved-exception` label;
then it is printed as a warning, so the owner still sees every exception.
Every changed path that CODEOWNERS protects gets a warning either way.

Output is GitHub workflow annotations. Exits 1 on any error, 2 on bad usage.
"""

import argparse
import configparser
import io
import json
import re
import sys
import tokenize
import tomllib
from collections import Counter
from collections.abc import Callable
from dataclasses import dataclass
from pathlib import Path

EXCEPTION_LABEL = "approved-exception"


@dataclass(frozen=True)
class Change:
    path: str
    base: str | None
    head: str | None


@dataclass(frozen=True)
class Finding:
    rule: str
    path: str
    line: int
    message: str


type Rule = Callable[[Change], list[Finding]]


def _added_lines(change: Change, pattern: re.Pattern[str]) -> list[tuple[int, str]]:
    """Returns the head lines that match pattern and have no identical line in base.

    Comparing whole lines, not counts, keeps a moved line from counting as new.
    """
    if change.head is None:
        return []
    base_lines = Counter(line.strip() for line in (change.base or "").splitlines())
    added: list[tuple[int, str]] = []
    for number, line in enumerate(change.head.splitlines(), start=1):
        key = line.strip()
        if not pattern.search(line):
            continue
        if base_lines[key] > 0:
            base_lines[key] -= 1
            continue
        added.append((number, key))
    return added


# Suppressions, by file type. clang-tidy honors NOLINT anywhere on a line,
# string literals and comment continuation lines included, so any NOLINT
# counts. Pragmas cover GCC, Clang, _Pragma, system_header, and MSVC.
C_SUPPRESSION = re.compile(
    r"\bNOLINT|\bcppcheck-suppress"
    r"|(?:#\s*pragma\b|_Pragma\s*\()\s*\(?\s*\"?\s*"
    r"(?:(?:GCC|clang)\s+(?:diagnostic|system_header)|warning\b)"
)
# Searched in Python comments only; ruff, flake8, and mypy match their
# directives case-insensitively.
PY_SUPPRESSION = re.compile(
    r"#\s*(?:noqa\b|type:\s*ignore\b|(?:ruff|flake8|mypy)\s*:)", re.IGNORECASE
)
SHELL_SUPPRESSION = re.compile(r"#\s*shellcheck\s+disable")
C_FILES = (".c", ".h", ".inc", ".cc", ".cpp", ".cxx", ".hh", ".hpp", ".hxx", ".C")
PY_FILES = (".py", ".pyi")
SHELL_FILES = (".sh", ".bash", ".yml", ".yaml")


class UntokenizableError(ValueError):
    """Python source that tokenize can't read."""


def _python_comments(text: str) -> list[tuple[int, str]]:
    """Returns (line, text) for every comment token in Python source."""
    try:
        tokens = list(tokenize.generate_tokens(io.StringIO(text).readline))
    except (tokenize.TokenError, SyntaxError) as error:
        raise UntokenizableError(str(error)) from error
    return [(t.start[0], t.string) for t in tokens if t.type == tokenize.COMMENT]


def _new_python_suppressions(change: Change) -> list[tuple[int, str]]:
    def found(text: str | None) -> list[tuple[int, str]]:
        return [(n, c) for n, c in _python_comments(text or "") if PY_SUPPRESSION.search(c)]

    base = Counter(c for _, c in found(change.base))
    added: list[tuple[int, str]] = []
    for line, comment in found(change.head):
        if base[comment] > 0:
            base[comment] -= 1
            continue
        added.append((line, comment))
    return added


def suppressions(change: Change) -> list[Finding]:
    """A new suppression comment: NOLINT, cppcheck-suppress, a diagnostic pragma,
    noqa, type: ignore, or shellcheck disable."""
    if change.path.endswith(PY_FILES):
        try:
            added = _new_python_suppressions(change)
        except UntokenizableError:
            return [Finding("suppression", change.path, 1, "can't tokenize this Python file")]
    elif change.path.endswith(C_FILES):
        added = _added_lines(change, C_SUPPRESSION)
    elif change.path.endswith(SHELL_FILES):
        added = _added_lines(change, SHELL_SUPPRESSION)
    else:
        return []
    return [
        Finding("suppression", change.path, line, f"adds a suppression: {text}")
        for line, text in added
    ]


# CMake command names are case-insensitive.
TEST_CALL = re.compile(
    r"\b(ot_add_test|ot_add_failing_test|ot_add_fuzz_target|add_test|add_subdirectory)"
    r"\s*\(\s*(?:NAME\s+)?([\w${}./-]+)",
    re.IGNORECASE,
)
TEST_SKIP = re.compile(r"\b(DISABLED|WILL_FAIL|SKIP_RETURN_CODE|SKIP_REGULAR_EXPRESSION)\b")
CMAKE_COMMENT = re.compile(r"#\[(=*)\[.*?\]\1\]|#[^\n]*", re.DOTALL)


def _registered_tests(text: str | None) -> set[str]:
    """Returns the test registrations and add_subdirectory calls in CMake code.

    Comments are stripped first, so a commented-out registration counts as removed.
    """
    code = CMAKE_COMMENT.sub("", text or "")
    return {f"{m.group(1).lower()}({m.group(2)})" for m in TEST_CALL.finditer(code)}


def tests(change: Change) -> list[Finding]:
    """A deleted file under tests/, a test or test folder no longer registered,
    or a test set to skip or fail."""
    findings: list[Finding] = []
    if change.path.startswith("tests/") and change.base is not None and change.head is None:
        findings.append(Finding("tests", change.path, 1, "deletes a file under tests/"))
    if change.path.endswith(("CMakeLists.txt", ".cmake")):
        removed = sorted(_registered_tests(change.base) - _registered_tests(change.head))
        findings.extend(
            Finding("tests", change.path, 1, f"no longer registers {name}") for name in removed
        )
        for line, text in _added_lines(change, TEST_SKIP):
            findings.append(
                Finding("tests", change.path, line, f"marks a test to skip or fail: {text}")
            )
    return findings


# --- Timeouts, durations, and thresholds --------------------------------------
# Each entry: (which files, the number to watch). A file's numbers are compared
# in sorted order, so lowering any one of them is a finding; a change that only
# reorders or raises them is not.
NUMBERS: tuple[tuple[re.Pattern[str], re.Pattern[str], str], ...] = (
    (
        re.compile(r"^\.github/workflows/.*\.ya?ml$"),
        re.compile(r"timeout-minutes:\s*(\d+)"),
        "timeout-minutes",
    ),
    (
        re.compile(r"^\.github/workflows/.*\.ya?ml$"),
        re.compile(r"run-fuzzers\.sh\s+(\d+)"),
        "fuzz duration",
    ),
    (
        re.compile(r"(^|/)CMakePresets\.json$"),
        re.compile(r'"timeout"\s*:\s*(\d+)'),
        "ctest timeout",
    ),
    (
        re.compile(r"(^|/)(CMakeLists\.txt|.*\.cmake)$"),
        re.compile(r"\bTIMEOUT\s+(\d+)"),
        "test TIMEOUT",
    ),
    (re.compile(r"^tests/e2e/.*\.scn$"), re.compile(r"\btimeout\s+(\d+)"), "scenario timeout"),
    (re.compile(r"(^|/)[^/]*threshold[^/]*$"), re.compile(r"=\s*(\d+(?:\.\d+)?)"), "threshold"),
)


def lowered_numbers(change: Change) -> list[Finding]:
    """A lowered timeout, fuzz duration, or performance threshold."""
    if change.base is None or change.head is None:
        return []
    findings: list[Finding] = []
    for files, number, what in NUMBERS:
        if not files.search(change.path):
            continue
        before = sorted(float(m.group(1)) for m in number.finditer(change.base))
        after = sorted(float(m.group(1)) for m in number.finditer(change.head))
        if len(before) != len(after):
            if len(after) < len(before):
                findings.append(Finding("timeouts", change.path, 1, f"removes a {what}"))
            continue
        if any(a < b for a, b in zip(after, before, strict=True)):
            findings.append(Finding("timeouts", change.path, 1, f"lowers a {what}"))
    return findings


# --- Compiler warnings and sanitizers ------------------------------------------
WARNING_FLAG = re.compile(r"(?:/clang:)?-W[\w=+-]+|/W[X\d]|/WX")
SANITIZER = re.compile(r"-f(?:no-)?sanitize(?:-recover)?=([\w,-]+)")
CMAKE_FILES = re.compile(r"(^|/)(CMakeLists\.txt|.*\.cmake|CMakePresets\.json)$")


def _sanitizers(text: str) -> set[str]:
    return {
        f"{m.group(0).split('=')[0]}={v}"
        for m in SANITIZER.finditer(text)
        for v in m.group(1).split(",")
    }


def warnings(change: Change) -> list[Finding]:
    """A flag removed from cmake/warnings.cmake, a new -Wno- flag, or a sanitizer removed."""
    if not CMAKE_FILES.search(change.path) or change.base is None:
        return []
    head = CMAKE_COMMENT.sub("", change.head or "")
    base = CMAKE_COMMENT.sub("", change.base)
    findings: list[Finding] = []
    if change.path == "cmake/warnings.cmake":
        removed = set(WARNING_FLAG.findall(base)) - set(WARNING_FLAG.findall(head))
        findings += [
            Finding("warnings", change.path, 1, f"removes {flag}") for flag in sorted(removed)
        ]
    added_no = {f for f in WARNING_FLAG.findall(head) if "-Wno-" in f} - set(
        WARNING_FLAG.findall(base)
    )
    findings += [Finding("warnings", change.path, 1, f"adds {flag}") for flag in sorted(added_no)]
    removed_san = _sanitizers(base) - _sanitizers(head)
    findings += [Finding("warnings", change.path, 1, f"removes {s}") for s in sorted(removed_san)]
    return findings


# --- Lint configs --------------------------------------------------------------
def _tidy_checks(text: str) -> tuple[set[str], set[str]]:
    """Returns the (enabled, excluded) check globs of a .clang-tidy Checks list.

    Reads line by line: the Checks: line, then its indented continuation lines.
    A plain loop, so no input can make it backtrack.
    """
    parts: list[str] = []
    collecting = False
    for line in text.splitlines():
        if line.startswith("Checks:"):
            collecting = True
            parts.append(line.removeprefix("Checks:"))
            continue
        if collecting and line[:1] in (" ", "\t"):
            parts.append(line)
            continue
        collecting = False
    words = re.split(r"[,\s]+", " ".join(parts))
    names = [w.strip("'\"") for w in words if w.strip("'\">|-")]
    return {n for n in names if not n.startswith("-")}, {n[1:] for n in names if n.startswith("-")}


def _tidy_errors(text: str) -> str:
    match = re.search(r"^WarningsAsErrors:\s*['\"]?([^'\"\n]*)", text, re.MULTILINE)
    return match.group(1).strip() if match else ""


def _ruff(text: str) -> dict[str, set[str]]:
    data = tomllib.loads(text)
    lint = data.get("lint", {})

    def codes(key: str) -> set[str]:
        return {str(c) for c in lint.get(key, [])} | {str(c) for c in data.get(key, [])}

    ignores = codes("ignore") | codes("extend-ignore")
    per_file = lint.get("per-file-ignores", {}) | data.get("per-file-ignores", {})
    ignores |= {f"{glob}:{c}" for glob, cs in per_file.items() for c in cs}
    return {"select": codes("select") | codes("extend-select"), "ignore": ignores}


MYPY_REQUIRED = ("strict", "warn_unreachable", "extra_checks")
MYPY_LOOSE = ("ignore_errors", "ignore_missing_imports", "disable_error_code", "follow_imports")


def _mypy(text: str) -> dict[str, str]:
    parser = configparser.ConfigParser()
    parser.read_string(text)
    return {
        f"[{section}] {key}": value
        for section in parser.sections()
        for key, value in parser[section].items()
    }


def lint_configs(change: Change) -> list[Finding]:
    """A loosened .clang-tidy, ruff.toml, mypy.ini, .cppcheck, or .editorconfig."""
    if change.base is None:
        return []
    head = change.head or ""
    name = Path(change.path).name
    found: list[str] = []
    if name == ".clang-tidy":
        on_before, off_before = _tidy_checks(change.base)
        on_after, off_after = _tidy_checks(head)
        found += [f"stops enabling {c}" for c in sorted(on_before - on_after)]
        found += [f"excludes {c}" for c in sorted(off_after - off_before)]
        if _tidy_errors(change.base) != _tidy_errors(head):
            found.append("changes WarningsAsErrors")
    elif name == "ruff.toml":
        before, after = _ruff(change.base), _ruff(head)
        found += [f"stops selecting {c}" for c in sorted(before["select"] - after["select"])]
        found += [f"ignores {c}" for c in sorted(after["ignore"] - before["ignore"])]
    elif name == "mypy.ini":
        mypy_before, mypy_after = _mypy(change.base), _mypy(head)
        for key, value in mypy_before.items():
            kept = mypy_after.get(key, "").lower() == "true"
            if key.endswith(MYPY_REQUIRED) and value.lower() == "true" and not kept:
                found.append(f"turns off {key}")
        added = sorted(set(mypy_after) - set(mypy_before))
        found += [f"sets {key}" for key in added if key.endswith(MYPY_LOOSE)]
    elif name == ".cppcheck":
        for tag in ("suppression", "path"):
            if head.count(f"<{tag}") > change.base.count(f"<{tag}"):
                found.append(f"adds a <{tag}> entry")
    elif name == ".editorconfig" and head.count("unset") > change.base.count("unset"):
        found.append("unsets a rule")
    return [Finding("lint-config", change.path, 1, text) for text in found]


# --- CI workflows --------------------------------------------------------------
WORKFLOW = re.compile(r"^\.github/workflows/.*\.ya?ml$")
JOB_ID = re.compile(r"^  ([\w-]+):\s*$", re.MULTILINE)
MATRIX_ENTRY = re.compile(r"^\s*- \{", re.MULTILINE)
DISABLED = re.compile(r"continue-on-error:\s*true|if:\s*\$?\{?\{?\s*false\b")


def _jobs(text: str) -> set[str]:
    _, found, body = text.partition("\njobs:")
    return set(JOB_ID.findall(body)) if found else set()


def ci(change: Change) -> list[Finding]:
    """A workflow or job removed, a matrix entry removed, or a job or step made non-blocking."""
    if not WORKFLOW.search(change.path) or change.base is None:
        return []
    if change.head is None:
        return [Finding("ci", change.path, 1, "deletes a workflow")]
    findings = [
        Finding("ci", change.path, 1, f"removes job {job}")
        for job in sorted(_jobs(change.base) - _jobs(change.head))
    ]
    if len(MATRIX_ENTRY.findall(change.head)) < len(MATRIX_ENTRY.findall(change.base)):
        findings.append(Finding("ci", change.path, 1, "removes a matrix entry"))
    findings += [
        Finding("ci", change.path, line, f"makes a job or step non-blocking: {text}")
        for line, text in _added_lines(change, DISABLED)
    ]
    return findings


RULES: tuple[Rule, ...] = (suppressions, tests, lowered_numbers, warnings, lint_configs, ci)


def codeowners_patterns(text: str) -> list[re.Pattern[str]]:
    """Turns CODEOWNERS path patterns into regular expressions over repository paths.

    Supports what .github/CODEOWNERS uses: a leading / anchors at the root, a
    trailing / matches a folder and everything in it, * matches within one
    path part, and a pattern without a / matches at any depth.
    """
    patterns: list[re.Pattern[str]] = []
    for line in text.splitlines():
        fields = line.split("#", 1)[0].split()
        if not fields:
            continue
        glob = fields[0]
        anchored = glob.startswith("/") or "/" in glob.rstrip("/")
        folder = glob.endswith("/")
        body = re.escape(glob.strip("/")).replace(r"\*", "[^/]*")
        prefix = "^" if anchored else "^(?:.*/)?"
        suffix = "/.*$" if folder else "(?:/.*)?$"
        patterns.append(re.compile(prefix + body + suffix))
    return patterns


def is_protected(path: str, patterns: list[re.Pattern[str]]) -> bool:
    return any(pattern.match(path) for pattern in patterns)


def check(changes: list[Change]) -> list[Finding]:
    return [finding for change in changes for rule in RULES for finding in rule(change)]


def annotation(level: str, path: str, line: int, message: str) -> str:
    safe = message.replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")
    return f"::{level} file={path},line={line}::{safe}"


class MissingChangeError(ValueError):
    """A changed path exists on neither side, so the inputs are wrong."""

    def __init__(self, path: str) -> None:
        super().__init__(f"{path}: listed as changed, but found in neither base nor head")


def load_changes(changes_file: str, base_dir: str, head_dir: str) -> list[Change]:
    """Reads the NUL-separated paths that `git diff -z --name-only` writes."""

    def read(folder: str, path: str) -> str | None:
        file = Path(folder) / path
        return file.read_text(encoding="utf-8", errors="replace") if file.is_file() else None

    paths = [p for p in Path(changes_file).read_text(encoding="utf-8").split("\0") if p]
    changes = [Change(path, read(base_dir, path), read(head_dir, path)) for path in paths]
    for change in changes:
        if change.base is None and change.head is None:
            raise MissingChangeError(change.path)
    return changes


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--labels-json", default="[]", help="the PR's label names, as a JSON list")
    parser.add_argument("changes")
    parser.add_argument("base_dir")
    parser.add_argument("head_dir")
    parser.add_argument("codeowners")
    args = parser.parse_args(argv)

    labels = json.loads(args.labels_json)
    if not isinstance(labels, list) or not all(isinstance(label, str) for label in labels):
        print("--labels-json must be a JSON list of strings", file=sys.stderr)
        return 2
    approved = EXCEPTION_LABEL in labels
    try:
        changes = load_changes(args.changes, args.base_dir, args.head_dir)
    except MissingChangeError as error:
        print(error, file=sys.stderr)
        return 2
    patterns = codeowners_patterns(Path(args.codeowners).read_text(encoding="utf-8"))

    for change in changes:
        if is_protected(change.path, patterns):
            print(annotation("warning", change.path, 1, "changes a protected path (CODEOWNERS)"))
    findings = check(changes)
    level = "warning" if approved else "error"
    for finding in findings:
        print(annotation(level, finding.path, finding.line, f"{finding.rule}: {finding.message}"))
    if findings and not approved:
        print(
            f"{len(findings)} guardrail finding(s); the owner's {EXCEPTION_LABEL} label allows them"
        )
        return 1
    print(f"guardrails: {len(findings)} finding(s), {len(changes)} changed file(s)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
