"""Tests for guardrails.py: each rule, the CODEOWNERS patterns, and the exit codes.

Every way past the check that a review found has a test here.
"""

import contextlib
import io
import tempfile
import time
import unittest
from pathlib import Path

from guardrails import Change, check, codeowners_patterns, is_protected, main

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

    def test_unregistered_tests_are_reported(self) -> None:
        base = (
            "ot_add_test(test_a unit/a.c)\n"
            'ot_add_failing_test(test_b "x" unit/b.c)\n'
            "ot_add_fuzz_target(args args_fuzz.c)\n"
            "add_test(NAME probe COMMAND x)\n"
        )
        self.assertEqual(rules("tests/CMakeLists.txt", base, ""), ["tests:1"] * 4)

    def test_commented_out_or_capitalized_registration_counts_as_removed(self) -> None:
        base = "ot_add_test(test_a unit/a.c)\nADD_TEST(NAME b COMMAND b)\n"
        head = "# ot_add_test(test_a unit/a.c)\n#[[\nADD_TEST(NAME b COMMAND b)\n]]\n"
        self.assertEqual(rules("tests/CMakeLists.txt", base, head), ["tests:1"] * 2)

    def test_removing_a_test_folder_is_reported(self) -> None:
        base = "add_subdirectory(fuzz)\n"
        self.assertEqual(rules("tests/CMakeLists.txt", base, ""), ["tests:1"])

    def test_keeping_or_moving_a_registration_passes(self) -> None:
        base = "ot_add_test(test_a unit/a.c)\not_add_test(test_b unit/b.c)\n"
        head = "ot_add_test(test_b unit/b.c)\n\not_add_test(test_a unit/a.c)\n"
        self.assertEqual(rules("tests/CMakeLists.txt", base, head), [])

    def test_skip_and_will_fail_properties_are_reported(self) -> None:
        head = (
            "set_tests_properties(t PROPERTIES DISABLED TRUE)\n"
            "set_tests_properties(u PROPERTIES WILL_FAIL ON)\n"
            "set_tests_properties(v PROPERTIES SKIP_REGULAR_EXPRESSION x)\n"
        )
        expected = ["tests:1", "tests:2", "tests:3"]
        self.assertEqual(rules("tests/CMakeLists.txt", "", head), expected)


class TimeoutsTest(unittest.TestCase):
    def test_lowered_numbers_are_reported(self) -> None:
        cases = [
            (".github/workflows/ci.yml", "    timeout-minutes: 20\n", "    timeout-minutes: 5\n"),
            (".github/workflows/weekly.yml", "run-fuzzers.sh 300\n", "run-fuzzers.sh 30\n"),
            ("CMakePresets.json", '"timeout": 60\n', '"timeout": 5\n'),
            ("tests/CMakeLists.txt", "PROPERTIES TIMEOUT 30\n", "PROPERTIES TIMEOUT 3\n"),
            ("tests/e2e/move.scn", "wait_until x timeout 400\n", "wait_until x timeout 40\n"),
            ("tests/perf/thresholds.tbl", "max_tick_ms = 5\n", "max_tick_ms = 4\n"),
        ]
        for path, base, head in cases:
            self.assertEqual(rules(path, base, head), ["timeouts:1"], path)

    def test_raised_or_reordered_numbers_pass(self) -> None:
        base = "  timeout-minutes: 10\n  timeout-minutes: 20\n"
        head = "  timeout-minutes: 30\n  timeout-minutes: 10\n"
        self.assertEqual(rules(".github/workflows/ci.yml", base, head), [])

    def test_a_removed_timeout_is_reported(self) -> None:
        base = '"timeout": 60\n"timeout": 60\n'
        self.assertEqual(rules("CMakePresets.json", base, '"timeout": 60\n'), ["timeouts:1"])


class WarningsTest(unittest.TestCase):
    def test_removed_flags_and_sanitizers_are_reported(self) -> None:
        base = "set(F -Wall -Wconversion -Werror /WX -fsanitize=address,undefined)\n"
        head = "set(F -Wall -fsanitize=address)\n"
        found = [f.message for f in check([Change("cmake/warnings.cmake", base, head)])]
        for gone in ("-Wconversion", "-Werror", "/WX", "-fsanitize=undefined"):
            self.assertTrue(any(gone in m for m in found), gone)

    def test_a_new_wno_flag_anywhere_in_cmake_is_reported(self) -> None:
        head = "target_compile_options(t PRIVATE -Wno-conversion)\n"
        self.assertEqual(rules("src/CMakeLists.txt", "", head), ["warnings:1"])

    def test_a_flag_only_in_a_comment_is_still_removed(self) -> None:
        base = "set(F -Wshadow)\n"
        head = "set(F)  # -Wshadow\n"
        self.assertEqual(rules("cmake/warnings.cmake", base, head), ["warnings:1"])

    def test_moving_flags_passes(self) -> None:
        base = "set(F -Wall -Wshadow)\n"
        head = "set(F\n  -Wshadow\n  -Wall\n)\n"
        self.assertEqual(rules("cmake/warnings.cmake", base, head), [])


TIDY = "Checks: >\n  -*,\n  bugprone-*,\n  readability-*\n\nWarningsAsErrors: '*'\n"


class LintConfigTest(unittest.TestCase):
    def test_loosened_clang_tidy_is_reported(self) -> None:
        less = TIDY.replace("  bugprone-*,\n", "")
        self.assertEqual(rules(".clang-tidy", TIDY, less), ["lint-config:1"])
        excluded = TIDY.replace("readability-*", "readability-*,\n  -readability-magic-numbers")
        self.assertEqual(rules(".clang-tidy", TIDY, excluded), ["lint-config:1"])
        softer = TIDY.replace("'*'", "''")
        self.assertEqual(rules("src/.clang-tidy", TIDY, softer), ["lint-config:1"])

    def test_loosened_ruff_is_reported(self) -> None:
        base = '[lint]\nselect = ["E", "S"]\n'
        self.assertEqual(rules("ruff.toml", base, '[lint]\nselect = ["E"]\n'), ["lint-config:1"])
        ignored = base + 'ignore = ["S603"]\n[lint.per-file-ignores]\n"t/*" = ["E501"]\n'
        self.assertEqual(rules("ruff.toml", base, ignored), ["lint-config:1"] * 2)

    def test_loosened_mypy_is_reported(self) -> None:
        base = "[mypy]\nstrict = True\n"
        self.assertEqual(rules("mypy.ini", base, "[mypy]\nstrict = False\n"), ["lint-config:1"])
        loose = base + "\n[mypy-tools.*]\nignore_errors = True\n"
        self.assertEqual(rules("mypy.ini", base, loose), ["lint-config:1"])

    def test_loosened_cppcheck_and_editorconfig_are_reported(self) -> None:
        base = "<suppressions><suppression>a</suppression></suppressions>"
        head = base.replace("</suppressions>", "<suppression>b</suppression></suppressions>")
        self.assertEqual(rules(".cppcheck", base, head), ["lint-config:1"])
        self.assertEqual(
            rules(".editorconfig", "[*]\n", "[*]\ncharset = unset\n"), ["lint-config:1"]
        )

    def test_tightening_passes(self) -> None:
        more = TIDY.replace("readability-*", "readability-*,\n  misc-*")
        self.assertEqual(rules(".clang-tidy", TIDY, more), [])
        stricter = '[lint]\nselect = ["E", "S", "B"]\n'
        self.assertEqual(rules("ruff.toml", '[lint]\nselect = ["E", "S"]\n', stricter), [])


# A small workflow, built from lines so its YAML indentation stays explicit.
WORKFLOW = "".join(
    line + "\n"
    for line in (
        "on: pull_request",
        "jobs:",
        "  build:",
        "    strategy:",
        "      matrix:",
        "        include:",
        "          - { os: linux }",
        "          - { os: windows }",
        "    steps:",
        "      - run: make",
        "  lint:",
        "    steps:",
        "      - run: lint",
    )
)


class CiTest(unittest.TestCase):
    PATH = ".github/workflows/ci.yml"

    def test_removed_job_and_matrix_entry_are_reported(self) -> None:
        no_lint = WORKFLOW.split("  lint:", 1)[0]
        self.assertEqual(rules(self.PATH, WORKFLOW, no_lint), ["ci:1"])
        no_windows = WORKFLOW.replace("          - { os: windows }\n", "")
        self.assertEqual(rules(self.PATH, WORKFLOW, no_windows), ["ci:1"])

    def test_non_blocking_jobs_and_steps_are_reported(self) -> None:
        head = WORKFLOW.replace(
            "      - run: make", "      - run: make\n        continue-on-error: true"
        )
        self.assertEqual(rules(self.PATH, WORKFLOW, head), ["ci:11"])
        off = WORKFLOW.replace("  lint:\n", "  lint:\n    if: false\n")
        self.assertEqual(rules(self.PATH, WORKFLOW, off), ["ci:12"])

    def test_a_deleted_workflow_is_reported(self) -> None:
        self.assertEqual(rules(self.PATH, WORKFLOW, None), ["ci:1"])

    def test_adding_a_job_passes(self) -> None:
        self.assertEqual(rules(self.PATH, WORKFLOW, WORKFLOW + "  docs:\n    steps: []\n"), [])


class AdversarialInputTest(unittest.TestCase):
    def test_every_rule_is_fast_on_large_hostile_input(self) -> None:
        # A rule with a backtracking regex could be made to hang the check.
        hostile = ("Checks: " + "a," * 5000 + "\n" + " \t" * 5000 + "#[[" * 2000) * 3
        start = time.monotonic()
        for path in (
            ".clang-tidy",
            "ruff.toml.txt",
            "tests/CMakeLists.txt",
            "src/core/a.c",
            "a.yml",
        ):
            check([Change(path, hostile, hostile + "x")])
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
