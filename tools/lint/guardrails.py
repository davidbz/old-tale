"""The guardrail check (docs/BRIEF.md §14): a PR must not weaken a check."""

import argparse
import io
import json
import re
import sys
import tokenize
from collections import Counter
from collections.abc import Callable, Mapping
from dataclasses import dataclass
from pathlib import Path

EXCEPTION_LABEL = "approved-exception"
EXIT_FINDINGS = 1
EXIT_USAGE = 2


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
type Json = dict[str, object]


class TestListError(ValueError):
    """A ctest JSON listing without the expected shape."""

    def __init__(self, what: str) -> None:
        super().__init__(f"{what} does not have the json-v1 shape")


def _added_lines(change: Change, pattern: re.Pattern[str]) -> list[tuple[int, str]]:
    """Whole lines, not counts, so a moved line isn't new."""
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


# clang-tidy honors NOLINT anywhere on a line, string literals included.
C_SUPPRESSION = re.compile(
    r"\bNOLINT|\bcppcheck-suppress"
    r"|(?:#\s*pragma\b|_Pragma\s*\()\s*\(?\s*\"?\s*"
    r"(?:(?:GCC|clang)\s+(?:diagnostic|system_header)|warning\b)"
)
# ruff, flake8, and mypy match their directives case-insensitively.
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


CMAKE_COMMENT = re.compile(r"#\[(=*)\[.*?\]\1\]|#[^\n]*", re.DOTALL)


def tests(change: Change) -> list[Finding]:
    """A deleted file under tests/. guardrails_tests.sh compares what ctest registers."""
    if change.path.startswith("tests/") and change.base is not None and change.head is None:
        return [Finding("tests", change.path, 1, "deletes a file under tests/")]
    return []


SCENARIO_FOLDER = "tests/e2e/"
SCENARIO_SUFFIX = ".scn"
SCENARIO_COMMENT = "#"
WAIT_UNTIL = "wait_until"
COUNTED_COMMANDS = (WAIT_UNTIL, "expect", "screenshot")
TIMEOUT_KEYWORD = "timeout"
TIMEOUT_TAIL = 2
TIMEOUT_DIGITS = re.compile(r"[0-9]+")


@dataclass(frozen=True)
class Wait:
    line: int
    timeout: int


@dataclass(frozen=True)
class ScenarioChecks:
    waits: Mapping[str, tuple[Wait, ...]]
    counts: Mapping[str, int]
    total_timeout: int
    untimed_waits: tuple[int, ...]


def _timeout(args: list[str]) -> int | None:
    if len(args) <= TIMEOUT_TAIL or args[-TIMEOUT_TAIL] != TIMEOUT_KEYWORD:
        return None
    if not TIMEOUT_DIGITS.fullmatch(args[-1]) or int(args[-1]) == 0:
        return None
    return int(args[-1])


def _scenario_checks(text: str) -> ScenarioChecks:
    waits: dict[str, list[Wait]] = {}
    counts: Counter[str] = Counter()
    untimed: list[int] = []
    for number, line in enumerate(text.splitlines(), start=1):
        tokens = line.split(SCENARIO_COMMENT, 1)[0].split()
        if not tokens:
            continue
        command, args = tokens[0], tokens[1:]
        counts[command] += 1
        if command != WAIT_UNTIL:
            continue
        timeout = _timeout(args)
        if timeout is None:
            untimed.append(number)
            continue
        waits.setdefault(" ".join(args[:-TIMEOUT_TAIL]), []).append(Wait(number, timeout))
    return ScenarioChecks(
        waits={query: tuple(found) for query, found in waits.items()},
        counts={command: counts[command] for command in COUNTED_COMMANDS},
        total_timeout=sum(wait.timeout for found in waits.values() for wait in found),
        untimed_waits=tuple(untimed),
    )


def _longest_first(waits: tuple[Wait, ...]) -> list[Wait]:
    """Pairs a query's waits by timeout, not position, so reordering them weakens nothing."""
    return sorted(waits, key=lambda wait: (-wait.timeout, wait.line))


def scenarios(change: Change) -> list[Finding]:
    """A weakened E2E scenario. A deleted one is the tests rule's."""
    path = change.path
    if not (path.startswith(SCENARIO_FOLDER) and path.endswith(SCENARIO_SUFFIX)):
        return []
    if change.head is None:
        return []
    head = _scenario_checks(change.head)
    findings = [
        Finding("scenarios", path, line, "wait_until without a valid timeout")
        for line in head.untimed_waits
    ]
    if change.base is None:
        return findings
    base = _scenario_checks(change.base)
    for query, waits in head.waits.items():
        for was, now in zip(
            _longest_first(base.waits.get(query, ())), _longest_first(waits), strict=False
        ):
            if now.timeout < was.timeout:
                message = f"lowers wait_until {query} from timeout {was.timeout} to {now.timeout}"
                findings.append(Finding("scenarios", path, now.line, message))
    if head.total_timeout < base.total_timeout:
        message = f"lowers the total of timeouts from {base.total_timeout} to {head.total_timeout}"
        findings.append(Finding("scenarios", path, 1, message))
    for command in COUNTED_COMMANDS:
        was_count, now_count = base.counts[command], head.counts[command]
        if now_count < was_count:
            message = f"has fewer {command} lines: {now_count}, was {was_count}"
            findings.append(Finding("scenarios", path, 1, message))
    return findings


# Any change, tightening included, needs the label: text can't tell a loosening from a tightening.
CONFIG_NAMES = frozenset(
    {
        ".clang-tidy",
        ".cppcheck",
        ".editorconfig",
        "ruff.toml",
        ".ruff.toml",
        "mypy.ini",
        ".mypy.ini",
    }
)
CONFIG_PATHS = frozenset(
    {
        "CMakePresets.json",
        "cmake/warnings.cmake",
        "cmake/sanitizers.cmake",
        "cmake/fuzz.cmake",
        "cmake/coverage.cmake",
        "tools/requirements-lint.txt",
    }
)
CONFIG_FOLDERS = ("tools/lint/", ".github/scripts/")
PYPROJECT_TOOL = re.compile(r"^\s*\[tool\.(?:ruff|mypy)\b", re.MULTILINE)


def _is_check_config(change: Change) -> bool:
    path = change.path
    name = Path(path).name
    if name in CONFIG_NAMES or path in CONFIG_PATHS or "threshold" in name:
        return True
    if path.startswith(CONFIG_FOLDERS) and not path.startswith("tools/lint/fixtures/"):
        return True
    return name == "pyproject.toml" and any(
        PYPROJECT_TOOL.search(text or "") for text in (change.base, change.head)
    )


def check_configs(change: Change) -> list[Finding]:
    if not _is_check_config(change):
        return []
    if change.base is None:
        what = "adds"
    elif change.head is None:
        what = "deletes"
    else:
        what = "changes"
    return [Finding("check-config", change.path, 1, f"{what} a check config")]


WORKFLOW = re.compile(r"^\.github/workflows/[^/]+\.ya?ml$")
SWITCH_OFF = re.compile(
    r"^\s*(?:-\s*)?(?:if|continue-on-error|paths|paths-ignore|branches|branches-ignore|exclude)\s*:"
)


def workflows(change: Change) -> list[Finding]:
    if not WORKFLOW.search(change.path):
        return []
    if change.head is None:
        return [Finding("workflow", change.path, 1, "deletes a workflow")]
    base = Counter(key for _, key in _keyed_lines(change.base or ""))
    head_lines = _keyed_lines(change.head)
    head = Counter(key for _, key in head_lines)
    findings: list[Finding] = []
    removed = base - head
    if removed:
        job, first = min(removed)
        message = (
            f"removes or edits {sum(removed.values())} line(s), such as {job}: {first.strip()}"
        )
        findings.append(Finding("workflow", change.path, 1, message))
    for number, key in head_lines:
        if SWITCH_OFF.search(key[1]) and head[key] > base[key]:
            head[key] -= 1
            message = f"adds a line that can switch a check off: {key[1].strip()}"
            findings.append(Finding("workflow", change.path, number, message))
    return findings


TOP_KEY = re.compile(r"^(\S[^:]*):")
JOB_KEY = re.compile(r"^  ([^\s:#][^:]*):")


def _keyed_lines(text: str) -> list[tuple[int, tuple[str, str]]]:
    """Keyed by top-level key or job id, so a line moved between jobs is an edit."""
    keyed: list[tuple[int, tuple[str, str]]] = []
    top = section = ""
    for number, line in enumerate(text.splitlines(), start=1):
        if not line.strip():
            continue
        if found := TOP_KEY.match(line):
            top = section = found.group(1)
        elif top == "jobs" and (job := JOB_KEY.match(line)):
            section = f"jobs.{job.group(1).strip()}"
        keyed.append((number, (section, line.rstrip())))
    return keyed


# Compiler flags are case-sensitive (-w turns warnings off); CMake command names are not.
CMAKE_FILES = re.compile(r"(^|/)(CMakeLists\.txt|[^/]*\.cmake)$")
WEAKENING = re.compile(
    r"(?<![\w-])(?:-Wno-[\w=+-]+|-w|/w|-fno-sanitize[=\w,-]*|-fsanitize-recover[=\w,-]*)(?![\w-])"
    r"|\$<.*\b(?:OT_WARN|OT_SANITIZ)"
    r"|\b(?i:REMOVE_ITEM|FILTER|TRANSFORM)\s+(?:OT_WARN|OT_SANITIZ)"
)
CONFIGURE_CALL = re.compile(r"\bot_configure_target\s*\(\s*([\w${}.-]+)", re.IGNORECASE)


def cmake_warnings(change: Change) -> list[Finding]:
    if not CMAKE_FILES.search(change.path) or change.path in CONFIG_PATHS:
        return []
    base = CMAKE_COMMENT.sub("", change.base or "")
    head = CMAKE_COMMENT.sub("", change.head or "")
    findings = [
        Finding("warnings", change.path, line, f"turns a warning or sanitizer off: {text}")
        for line, text in _added_lines(Change(change.path, base, head), WEAKENING)
    ]
    dropped = Counter(CONFIGURE_CALL.findall(base)) - Counter(CONFIGURE_CALL.findall(head))
    findings += [
        Finding("warnings", change.path, 1, f"no longer calls ot_configure_target({target})")
        for target in sorted(dropped)
    ]
    return findings


SKIPPING = ("DISABLED", "WILL_FAIL")
# A changed command, environment, or pattern can make a test pass without testing anything.
COMPARED = (
    "COMMAND",
    "ENVIRONMENT",
    "WORKING_DIRECTORY",
    "PASS_REGULAR_EXPRESSION",
    "FAIL_REGULAR_EXPRESSION",
    "SKIP_REGULAR_EXPRESSION",
    "SKIP_RETURN_CODE",
)
CTEST_JSON = "the ctest JSON test list"


def _ctest_tests(listing: Json) -> dict[str, dict[str, object]]:
    """Returns {test name: {property: value}} from ctest's json-v1 listing."""
    tests = listing.get("tests")
    if not isinstance(tests, list):
        raise TestListError(CTEST_JSON)
    found: dict[str, dict[str, object]] = {}
    for test in tests:
        if not isinstance(test, dict) or not isinstance(test.get("name"), str):
            raise TestListError(CTEST_JSON)
        properties = test.get("properties", [])
        values = {
            str(p["name"]): p.get("value")
            for p in properties
            if isinstance(p, dict) and "name" in p
        }
        values["COMMAND"] = test.get("command")
        found[test["name"]] = values
    return found


def compare_test_lists(base: Json, head: Json) -> list[Finding]:
    before, after = _ctest_tests(base), _ctest_tests(head)
    messages: list[str] = []
    for name in sorted(before):
        if name not in after:
            messages.append(f"no longer registers test {name}")
            continue
        messages.extend(
            f"{change} for test {name}" for change in _weakened(before[name], after[name])
        )
    return [Finding("test-list", "ctest", 1, message) for message in messages]


def _weakened(was: dict[str, object], now: dict[str, object]) -> list[str]:
    """Returns how one test's properties got weaker from was to now."""
    changes = [
        f"sets {key}" for key in SKIPPING if now.get(key) is True and was.get(key) is not True
    ]
    old_timeout, new_timeout = was.get("TIMEOUT"), now.get("TIMEOUT")
    if isinstance(old_timeout, int | float) and (
        not isinstance(new_timeout, int | float) or new_timeout < old_timeout
    ):
        changes.append("lowers the TIMEOUT")
    # TIMEOUT 0 means no limit, which also defeats the preset's timeout.
    if new_timeout == 0 and old_timeout != 0:
        changes.append("turns off the time limit (TIMEOUT 0)")
    changes.extend(f"changes {key}" for key in COMPARED if was.get(key) != now.get(key))
    return changes


RULES: tuple[Rule, ...] = (
    suppressions,
    tests,
    scenarios,
    check_configs,
    workflows,
    cmake_warnings,
)


def codeowners_patterns(text: str) -> list[re.Pattern[str]]:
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


def _report(findings: list[Finding], approved: bool, summary: str) -> int:
    level = "warning" if approved else "error"
    for finding in findings:
        print(annotation(level, finding.path, finding.line, f"{finding.rule}: {finding.message}"))
    if findings and not approved:
        print(
            f"{len(findings)} guardrail finding(s); the owner's {EXCEPTION_LABEL} label allows them"
        )
        return EXIT_FINDINGS
    print(f"guardrails: {len(findings)} finding(s), {summary}")
    return 0


def _parse_labels(labels_json: str) -> list[str] | None:
    labels = json.loads(labels_json)
    if not isinstance(labels, list) or not all(isinstance(label, str) for label in labels):
        return None
    return labels


def test_lists_main(argv: list[str]) -> int:
    """guardrails.py test-lists --labels-json <json> <base.json> <head.json>"""
    parser = argparse.ArgumentParser(prog="guardrails.py test-lists")
    parser.add_argument("--labels-json", default="[]")
    parser.add_argument("base")
    parser.add_argument("head")
    args = parser.parse_args(argv)
    labels = _parse_labels(args.labels_json)
    if labels is None:
        print("--labels-json must be a JSON list of strings", file=sys.stderr)
        return EXIT_USAGE
    try:
        base = json.loads(Path(args.base).read_text(encoding="utf-8"))
        head = json.loads(Path(args.head).read_text(encoding="utf-8"))
        findings = compare_test_lists(base, head)
    except (json.JSONDecodeError, TestListError, AttributeError) as error:
        print(f"can't read the test lists: {error}", file=sys.stderr)
        return EXIT_USAGE
    return _report(findings, EXCEPTION_LABEL in labels, "test lists compared")


def main(argv: list[str]) -> int:
    if argv[:1] == ["test-lists"]:
        return test_lists_main(argv[1:])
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
        return EXIT_USAGE
    approved = EXCEPTION_LABEL in labels
    try:
        changes = load_changes(args.changes, args.base_dir, args.head_dir)
    except MissingChangeError as error:
        print(error, file=sys.stderr)
        return EXIT_USAGE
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
        return EXIT_FINDINGS
    print(f"guardrails: {len(findings)} finding(s), {len(changes)} changed file(s)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
