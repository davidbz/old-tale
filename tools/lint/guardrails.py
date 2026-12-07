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
import io
import json
import re
import sys
import tokenize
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


RULES: tuple[Rule, ...] = (suppressions, tests)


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
