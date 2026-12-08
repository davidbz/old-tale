"""Tests for guardrails.py: each rule, the CODEOWNERS patterns, and the exit codes.

Every way past the check that a review found has a test here.
"""

import contextlib
import io
import json
import tempfile
import time
import unittest
from pathlib import Path

from guardrails import Change, check, codeowners_patterns, compare_test_lists, is_protected, main

NOLINT_LINE = "int a; // NOLINT(x): y\n"


def rules(path: str, base: str | None, head: str | None) -> list[str]:
    return [f"{f.rule}:{f.line}" for f in check([Change(path, base, head)])]


class SuppressionTest(unittest.TestCase):
    def test_new_c_suppressions_are_reported(self) -> None:
        head = (
            "int a; // NOLINT(bugprone-x): why\n"
            "/* NOLINTNEXTLINE */\n"
            "// cppcheck-suppress nullPointer\n"
            '#pragma GCC diagnostic ignored "-Wconversion"\n'
            "#pragma clang diagnostic push\n"
        )
        expected = [f"suppression:{n}" for n in range(1, 6)]
        self.assertEqual(rules("src/core/a.c", "", head), expected)

    def test_nolint_anywhere_on_a_line_is_reported(self) -> None:
        # clang-tidy honors NOLINT in a string literal and on a comment's later lines.
        head = 'const char *s = "NOLINT(bugprone-x): y";\n/*\n * NOLINTBEGIN(bugprone-x)\n */\n'
        self.assertEqual(rules("src/core/a.c", "", head), ["suppression:1", "suppression:3"])

    def test_other_pragmas_and_c_family_files_are_reported(self) -> None:
        head = (
            '_Pragma("clang diagnostic ignored \\"-Wconversion\\"")\n'
            "#pragma GCC system_header\n"
            "#pragma warning(disable : 4996)\n"
        )
        expected = ["suppression:1", "suppression:2", "suppression:3"]
        for path in ("src/core/a.inc", "src/core/a.cpp", "src/core/a.hpp"):
            self.assertEqual(rules(path, "", head), expected, path)

    def test_ordinary_pragmas_pass(self) -> None:
        self.assertEqual(rules("src/core/a.h", "", "#pragma once\n"), [])

    def test_python_suppression_comments_are_reported(self) -> None:
        head = "import os  # noqa: F401\nx: int = y  # type: ignore[assignment]\n"
        self.assertEqual(rules("tools/a.py", "", head), ["suppression:1", "suppression:2"])

    def test_python_suppression_variants_are_reported(self) -> None:
        head = (
            "import os  # NOQA\n"
            "import re  # reason # noqa: F401\n"
            "# ruff: noqa\n"
            "# mypy: ignore-errors\n"
        )
        expected = [f"suppression:{n}" for n in range(1, 5)]
        self.assertEqual(rules("tools/a.pyi", "", head), expected)

    def test_suppression_text_in_python_strings_passes(self) -> None:
        head = 's = "x  # noqa"\nt = "# type: ignore"\n'
        self.assertEqual(rules("tools/a.py", "", head), [])

    def test_python_that_does_not_tokenize_is_reported(self) -> None:
        self.assertEqual(rules("tools/a.py", "", 's = """open\n'), ["suppression:1"])

    def test_shell_and_workflow_suppressions_are_reported(self) -> None:
        self.assertEqual(rules("a.sh", "", "# shellcheck disable=SC2086\n"), ["suppression:1"])
        workflow = "  run: x # shellcheck disable=SC2086\n"
        self.assertEqual(rules("a.yml", "", workflow), ["suppression:1"])

    def test_existing_or_moved_suppression_passes(self) -> None:
        base = NOLINT_LINE + "int b;\n"
        head = "int b;\n" + NOLINT_LINE
        self.assertEqual(rules("src/core/a.c", base, head), [])

    def test_other_file_types_are_not_checked(self) -> None:
        self.assertEqual(rules("docs/a.md", "", "NOLINT # noqa\n"), [])


class TestsRuleTest(unittest.TestCase):
    def test_deleting_a_file_under_tests_is_reported(self) -> None:
        self.assertEqual(rules("tests/unit/a.c", "int x;\n", None), ["tests:1"])
        self.assertEqual(rules("tests/fuzz/corpus/args/seed", "x", None), ["tests:1"])

    def test_adding_or_editing_a_test_file_passes(self) -> None:
        self.assertEqual(rules("tests/unit/a.c", None, "int x;\n"), [])
        self.assertEqual(rules("tests/unit/a.c", "int x;\n", "int y;\n"), [])


SCENARIO = (
    "load_map crossroads_small\n"
    "spawn west light_tank 10 12\n"
    "right_click 400 220\n"
    "wait_until unit(1).moving timeout 50\n"
    "wait_until unit(1).tile == 20 14 timeout 400\n"
    "screenshot after_move\n"
    "expect selected == 1\n"
)


class ScenariosTest(unittest.TestCase):
    PATH = "tests/e2e/gameplay/move.scn"

    def test_a_lowered_timeout_is_reported(self) -> None:
        head = SCENARIO.replace("timeout 400", "timeout 300")
        self.assertEqual(rules(self.PATH, SCENARIO, head), ["scenarios:5", "scenarios:1"])

    def test_a_lowered_repeat_of_a_query_is_reported(self) -> None:
        base = "wait_until unit(1).idle timeout 100\nwait_until unit(1).idle timeout 100\n"
        head = "wait_until unit(1).idle timeout 500\nwait_until unit(1).idle timeout 90\n"
        self.assertEqual(rules(self.PATH, base, head), ["scenarios:2"])

    def test_swapping_repeats_of_a_query_passes(self) -> None:
        base = "wait_until unit(1).idle timeout 100\nwait 5\nwait_until unit(1).idle timeout 300\n"
        head = "wait_until unit(1).idle timeout 300\nwait 5\nwait_until unit(1).idle timeout 100\n"
        self.assertEqual(rules(self.PATH, base, head), [])

    def test_a_lower_total_of_timeouts_is_reported(self) -> None:
        head = SCENARIO.replace("unit(1).moving timeout 50", "unit(1).idle timeout 40")
        self.assertEqual(rules(self.PATH, SCENARIO, head), ["scenarios:1"])

    def test_fewer_wait_until_lines_are_reported(self) -> None:
        head = SCENARIO.replace("wait_until unit(1).moving timeout 50\n", "").replace(
            "timeout 400", "timeout 450"
        )
        self.assertEqual(rules(self.PATH, SCENARIO, head), ["scenarios:1"])

    def test_fewer_expect_or_screenshot_lines_are_reported(self) -> None:
        for removed in ("screenshot after_move\n", "expect selected == 1\n"):
            head = SCENARIO.replace(removed, "")
            self.assertEqual(rules(self.PATH, SCENARIO, head), ["scenarios:1"], removed)

    def test_a_wait_until_without_a_valid_timeout_is_reported(self) -> None:
        base = "wait_until unit(1).moving timeout 50\nwait_until units == 1 timeout 400\n"
        for tail in ("", "timeout", "timeout 0", "timeout -5", "timeout 1.5", "timeout x"):
            head = f"wait_until unit(1).moving timeout 450\nwait_until unit(1).idle {tail}\n"
            self.assertEqual(rules(self.PATH, base, head), ["scenarios:2"], tail)

    def test_a_raised_timeout_reorder_or_added_lines_pass(self) -> None:
        raised = SCENARIO.replace("timeout 50", "timeout 60")
        reordered = "".join(reversed(SCENARIO.splitlines(keepends=True)))
        added = SCENARIO + "wait 10\nexpect units == 1\nscreenshot end\n"
        for head in (raised, reordered, added):
            self.assertEqual(rules(self.PATH, SCENARIO, head), [], head)

    def test_comment_and_blank_line_changes_pass(self) -> None:
        head = "# moves one tank\n\n" + SCENARIO.replace(
            "unit(1).tile == 20 14 timeout 400", "unit(1).tile ==  20   14  timeout 400  # far"
        )
        self.assertEqual(rules(self.PATH, SCENARIO, head), [])

    def test_a_new_scenario_passes_and_a_deleted_one_is_the_tests_rule(self) -> None:
        self.assertEqual(rules(self.PATH, None, SCENARIO), [])
        self.assertEqual(rules(self.PATH, None, "wait_until units == 1\n"), ["scenarios:1"])
        self.assertEqual(rules(self.PATH, SCENARIO, None), ["tests:1"])

    def test_scenarios_outside_tests_e2e_are_not_checked(self) -> None:
        self.assertEqual(rules("tests/scenario/move.scn", SCENARIO, ""), [])


class CheckConfigTest(unittest.TestCase):
    def test_any_change_to_a_check_config_is_reported(self) -> None:
        paths = [
            ".clang-tidy",
            "src/sim/.clang-tidy",
            ".cppcheck",
            ".editorconfig",
            "ruff.toml",
            "tools/.ruff.toml",
            "mypy.ini",
            "CMakePresets.json",
            "cmake/warnings.cmake",
            "cmake/sanitizers.cmake",
            "cmake/fuzz.cmake",
            "tools/requirements-lint.txt",
            "tools/lint/c_lint.sh",
            ".github/scripts/run-fuzzers.sh",
            "bench/thresholds.tbl",
        ]
        for path in paths:
            for base, head in (("a\n", "b\n"), (None, "b\n"), ("a\n", None)):
                self.assertEqual(
                    rules(path, base, head), ["check-config:1"], f"{path} {base} {head}"
                )

    def test_pyproject_with_ruff_or_mypy_is_a_check_config(self) -> None:
        self.assertEqual(rules("pyproject.toml", None, "[tool.ruff]\n"), ["check-config:1"])
        self.assertEqual(rules("pyproject.toml", "[project]\n", "[project]\nx = 1\n"), [])

    def test_lint_fixtures_and_other_files_are_not_check_configs(self) -> None:
        self.assertEqual(rules("tools/lint/fixtures/prefixes/src/sim/cases.h", "a\n", "b\n"), [])
        self.assertEqual(rules("src/core/ot_err.c", "a\n", "b\n"), [])


WORKFLOW = "".join(
    line + "\n"
    for line in (
        "on: pull_request",
        "jobs:",
        "  build:",
        "    timeout-minutes: 20",
        "    strategy:",
        "      matrix:",
        "        include:",
        "          - { os: linux }",
        "          - { os: windows }",
        "    steps:",
        "      - run: make",
        "  lint:",
        "    timeout-minutes: 10",
        "    steps:",
        "      - run: lint",
    )
)


class WorkflowTest(unittest.TestCase):
    PATH = ".github/workflows/ci.yml"

    def test_edited_or_removed_lines_are_reported(self) -> None:
        edits = [
            WORKFLOW.split("  lint:", 1)[0],
            WORKFLOW.replace("{ os: windows }", "{ os: linux }"),
            WORKFLOW.replace("timeout-minutes: 20", "timeout-minutes: 10").replace(
                "timeout-minutes: 10\n    steps:\n      - run: lint",
                "timeout-minutes: 20\n    steps:\n      - run: lint",
            ),
            WORKFLOW.replace("on: pull_request", "on: push"),
        ]
        for head in edits:
            self.assertEqual(rules(self.PATH, WORKFLOW, head), ["workflow:1"], head)

    def test_added_lines_that_switch_a_check_off_are_reported(self) -> None:
        for added in (
            '    if: "false"',
            "    continue-on-error: ${{ true }}",
            "      - if: ${{ !true }}",
            "    paths-ignore: ['**']",
            "        exclude:",
        ):
            head = WORKFLOW + added + "\n"
            self.assertEqual(rules(self.PATH, WORKFLOW, head), ["workflow:16"], added)

    def test_a_deleted_workflow_is_reported(self) -> None:
        self.assertEqual(rules(self.PATH, WORKFLOW, None), ["workflow:1"])

    def test_adding_a_job_or_a_new_workflow_passes(self) -> None:
        more = WORKFLOW + "  docs:\n    steps:\n      - run: docs\n"
        self.assertEqual(rules(self.PATH, WORKFLOW, more), [])
        self.assertEqual(rules(".github/workflows/new.yml", None, WORKFLOW), [])


class CmakeWarningsTest(unittest.TestCase):
    def test_weakening_flags_in_any_cmake_file_are_reported(self) -> None:
        for added in (
            "target_compile_options(t PRIVATE -Wno-conversion)",
            "add_compile_options(-w)",
            "target_compile_options(t PRIVATE -fno-sanitize=undefined)",
            "target_compile_options(t PRIVATE -fsanitize-recover=all)",
            "list(REMOVE_ITEM OT_WARNINGS_COMMON -Wconversion)",
            "target_compile_options(t PRIVATE $<$<BOOL:OFF>:${OT_WARNINGS_COMMON}>)",
        ):
            for base in (None, ""):
                result = rules("src/x/CMakeLists.txt", base, added + "\n")
                self.assertEqual(result, ["warnings:1"], f"{added} base={base!r}")

    def test_a_dropped_ot_configure_target_is_reported(self) -> None:
        base = "ot_configure_target(ot_core)\not_configure_target(ot_sim)\n"
        result = rules("src/CMakeLists.txt", base, "ot_configure_target(ot_core)\n")
        self.assertEqual(result, ["warnings:1"])

    def test_ordinary_cmake_changes_pass(self) -> None:
        base = "add_library(ot_core STATIC a.c)\not_configure_target(ot_core)\n"
        head = base + "add_library(ot_sim STATIC b.c)\not_configure_target(ot_sim)\n"
        self.assertEqual(rules("src/CMakeLists.txt", base, head), [])

    def test_an_uppercase_w_in_a_pattern_passes(self) -> None:
        head = 'set_tests_properties(t PROPERTIES PASS_REGULAR_EXPRESSION "Werror[=,](-W)?x")\n'
        self.assertEqual(rules("tests/CMakeLists.txt", "", head), [])

    def test_a_flag_in_a_comment_passes(self) -> None:
        self.assertEqual(rules("src/CMakeLists.txt", "", "# never use -Wno-conversion\n"), [])


def listing(*tests: tuple[str, dict[str, object]], command: str = "") -> dict[str, object]:
    """Builds a ctest --show-only=json-v1 listing; every test runs `command`."""
    return {
        "tests": [
            {
                "name": name,
                "command": [command or f"<tree>/{name}"],
                "properties": [{"name": k, "value": v} for k, v in props.items()],
            }
            for name, props in tests
        ]
    }


class TestListTest(unittest.TestCase):
    BASE = listing(
        ("a", {"TIMEOUT": 30}),
        ("b", {"PASS_REGULAR_EXPRESSION": ["x"]}),
        ("c", {}),
    )

    def messages(self, head: dict[str, object]) -> list[str]:
        return [f.message for f in compare_test_lists(self.BASE, head)]

    def test_each_weakening_is_reported(self) -> None:
        head = listing(
            ("a", {"TIMEOUT": 3}),
            ("b", {"PASS_REGULAR_EXPRESSION": ["."]}),
            ("c", {"DISABLED": True, "WILL_FAIL": True}),
        )
        self.assertEqual(
            self.messages(head),
            [
                "lowers the TIMEOUT for test a",
                "changes PASS_REGULAR_EXPRESSION for test b",
                "sets DISABLED for test c",
                "sets WILL_FAIL for test c",
            ],
        )

    def test_a_removed_test_or_timeout_is_reported(self) -> None:
        head = listing(("a", {}), ("b", {"PASS_REGULAR_EXPRESSION": ["x"]}))
        self.assertEqual(
            self.messages(head), ["lowers the TIMEOUT for test a", "no longer registers test c"]
        )

    def test_a_changed_command_environment_or_no_time_limit_is_reported(self) -> None:
        base = listing(("t", {"ENVIRONMENT": ["ASAN_OPTIONS=detect_leaks=1"]}))
        head = listing(
            ("t", {"ENVIRONMENT": ["ASAN_OPTIONS=detect_leaks=0"], "TIMEOUT": 0}), command="true"
        )
        self.assertEqual(
            [f.message for f in compare_test_lists(base, head)],
            [
                "turns off the time limit (TIMEOUT 0) for test t",
                "changes COMMAND for test t",
                "changes ENVIRONMENT for test t",
            ],
        )

    def test_added_tests_and_raised_timeouts_pass(self) -> None:
        head = listing(
            ("a", {"TIMEOUT": 60}),
            ("b", {"PASS_REGULAR_EXPRESSION": ["x"]}),
            ("c", {}),
            ("d", {"DISABLED": True}),
        )
        self.assertEqual(self.messages(head), [])

    def test_the_command_reads_files_and_honors_the_label(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            base, head = Path(folder) / "base.json", Path(folder) / "head.json"
            base.write_text(json.dumps(self.BASE), encoding="utf-8")
            head.write_text(json.dumps(listing(("a", {"TIMEOUT": 30}))), encoding="utf-8")
            files = [str(base), str(head)]
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(main(["test-lists", "--labels-json=[]", *files]), 1)
                label = '--labels-json=["approved-exception"]'
                self.assertEqual(main(["test-lists", label, *files]), 0)
            base.write_text('{"tests": "not a list"}', encoding="utf-8")
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(main(["test-lists", *files]), 2)


class AdversarialInputTest(unittest.TestCase):
    def test_every_rule_is_fast_on_large_hostile_input(self) -> None:
        # A rule with a backtracking regex could be made to hang the check, and a
        # rule that parses could crash on input it doesn't expect.
        hostile = ("Checks: " + "a," * 5000 + "\n" + " \t" * 5000 + "#[[" * 2000 + "$<" * 2000) * 3
        paths = (
            ".clang-tidy",
            "ruff.toml",
            "mypy.ini",
            "tests/CMakeLists.txt",
            "src/core/a.c",
            "tools/a.py",
            ".github/workflows/ci.yml",
            "tests/e2e/a.scn",
        )
        start = time.monotonic()
        for path in paths:
            check([Change(path, hostile, hostile + "x\n")])
            check([Change(path, None, "\x00\xff binary \x00")])
        self.assertLess(time.monotonic() - start, 5.0)


class CodeownersTest(unittest.TestCase):
    PATTERNS = codeowners_patterns(
        "# comment\n/.github/  @o\n.clang-tidy  @o\nCMakeLists.txt  @o\n/data/*.tbl @o\n"
    )

    def test_patterns(self) -> None:
        cases = {
            ".github/workflows/ci.yml": True,
            ".clang-tidy": True,
            "src/.clang-tidy": True,
            "src/core/a.clang-tidy": False,
            "CMakeLists.txt": True,
            "tests/fuzz/CMakeLists.txt": True,
            "data/units.tbl": True,
            "data/maps/x.tbl": False,
            "src/core/ot_err.c": False,
        }
        for path, protected in cases.items():
            self.assertEqual(is_protected(path, self.PATTERNS), protected, path)


Files = dict[str, tuple[str | None, str | None]]


class MainTest(unittest.TestCase):
    def run_main(self, files: Files, labels: str, changes: str | None = None) -> tuple[int, str]:
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for path, (base, head) in files.items():
                for side, text in (("base", base), ("head", head)):
                    if text is not None:
                        (root / side / path).parent.mkdir(parents=True, exist_ok=True)
                        (root / side / path).write_text(text, encoding="utf-8")
            listed = changes if changes is not None else "".join(f"{p}\0" for p in files)
            (root / "changes").write_text(listed, encoding="utf-8")
            (root / "CODEOWNERS").write_text("/src/sim/ @o\n", encoding="utf-8")
            args = [f"--labels-json={labels}", str(root / "changes"), str(root / "base")]
            args += [str(root / "head"), str(root / "CODEOWNERS")]
            out = io.StringIO()
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(io.StringIO()):
                code = main(args)
            return code, out.getvalue()

    def test_a_weakening_fails_without_the_label(self) -> None:
        code, out = self.run_main({"src/core/a.c": ("", NOLINT_LINE)}, "[]")
        self.assertEqual(code, 1)
        self.assertIn("::error file=src/core/a.c,line=1::suppression", out)

    def test_the_label_passes_but_still_reports(self) -> None:
        labels = '["bug", "approved-exception"]'
        code, out = self.run_main({"src/core/a.c": ("", NOLINT_LINE)}, labels)
        self.assertEqual(code, 0)
        self.assertIn("::warning file=src/core/a.c,line=1::suppression", out)

    def test_a_label_containing_the_name_does_not_approve(self) -> None:
        code, _ = self.run_main({"src/core/a.c": ("", NOLINT_LINE)}, '["foo,approved-exception"]')
        self.assertEqual(code, 1)

    def test_labels_that_are_not_a_json_list_are_an_error(self) -> None:
        code, _ = self.run_main({"src/core/a.c": ("", NOLINT_LINE)}, '"approved-exception"')
        self.assertEqual(code, 2)

    def test_protected_paths_get_a_warning(self) -> None:
        code, out = self.run_main({"src/sim/a.c": ("int a;\n", "int b;\n")}, "[]")
        self.assertEqual(code, 0)
        self.assertIn("::warning file=src/sim/a.c,line=1::", out)

    def test_non_ascii_paths_are_checked(self) -> None:
        code, out = self.run_main({"src/core/é.c": ("", NOLINT_LINE)}, "[]")
        self.assertEqual(code, 1)
        self.assertIn("é.c", out)

    def test_a_listed_path_on_neither_side_is_an_error(self) -> None:
        code, _ = self.run_main({}, "[]", changes="src/core/missing.c\0")
        self.assertEqual(code, 2)


if __name__ == "__main__":
    unittest.main()
