"""Tests for guardrails.py: each rule, the CODEOWNERS patterns, and the exit codes."""

import contextlib
import io
import tempfile
import unittest
from pathlib import Path

from guardrails import Change, check, codeowners_patterns, is_protected, main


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
        self.assertEqual(
            rules("src/core/a.c", "", head),
            ["suppression:1", "suppression:2", "suppression:3", "suppression:4", "suppression:5"],
        )

    def test_word_outside_a_c_comment_passes(self) -> None:
        self.assertEqual(rules("src/core/a.c", "", 'const char *s = "NOLINT";\n'), [])

    def test_python_suppression_comments_are_reported(self) -> None:
        head = "import os  # noqa: F401\nx: int = y  # type: ignore[assignment]\n"
        self.assertEqual(rules("tools/a.py", "", head), ["suppression:1", "suppression:2"])

    def test_suppression_text_in_python_strings_passes(self) -> None:
        head = 's = "x  # noqa"\nt = "# type: ignore"\n'
        self.assertEqual(rules("tools/a.py", "", head), [])

    def test_python_that_does_not_tokenize_is_reported(self) -> None:
        self.assertEqual(rules("tools/a.py", "", 's = """open\n'), ["suppression:1"])

    def test_shell_and_workflow_suppressions_are_reported(self) -> None:
        self.assertEqual(rules("a.sh", "", "# shellcheck disable=SC2086\n"), ["suppression:1"])
        self.assertEqual(
            rules("a.yml", "", "  run: x # shellcheck disable=SC2086\n"), ["suppression:1"]
        )

    def test_existing_or_moved_suppression_passes(self) -> None:
        base = "int a; // NOLINT(x): y\nint b;\n"
        head = "int b;\nint a; // NOLINT(x): y\n"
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

    def test_keeping_or_moving_a_registration_passes(self) -> None:
        base = "ot_add_test(test_a unit/a.c)\not_add_test(test_b unit/b.c)\n"
        head = "ot_add_test(test_b unit/b.c)\n\not_add_test(test_a unit/a.c)\n"
        self.assertEqual(rules("tests/CMakeLists.txt", base, head), [])

    def test_skip_and_will_fail_properties_are_reported(self) -> None:
        head = (
            "set_tests_properties(t PROPERTIES DISABLED TRUE)\n"
            "set_tests_properties(u PROPERTIES WILL_FAIL ON)\n"
        )
        self.assertEqual(rules("tests/CMakeLists.txt", "", head), ["tests:1", "tests:2"])


class CodeownersTest(unittest.TestCase):
    PATTERNS = codeowners_patterns(
        "# comment\n/.github/  @o\n/.clang-tidy  @o\nCMakeLists.txt  @o\n/data/*.tbl @o\n"
    )

    def test_patterns(self) -> None:
        cases = {
            ".github/workflows/ci.yml": True,
            ".clang-tidy": True,
            "src/.clang-tidy": False,
            "CMakeLists.txt": True,
            "tests/fuzz/CMakeLists.txt": True,
            "data/units.tbl": True,
            "data/maps/x.tbl": False,
            "src/core/ot_err.c": False,
        }
        for path, protected in cases.items():
            self.assertEqual(is_protected(path, self.PATTERNS), protected, path)


class MainTest(unittest.TestCase):
    def run_main(
        self, files: dict[str, tuple[str | None, str | None]], labels: str
    ) -> tuple[int, str]:
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for path, (base, head) in files.items():
                for side, text in (("base", base), ("head", head)):
                    if text is not None:
                        (root / side / path).parent.mkdir(parents=True, exist_ok=True)
                        (root / side / path).write_text(text, encoding="utf-8")
            (root / "changes.txt").write_text("\n".join(files), encoding="utf-8")
            (root / "CODEOWNERS").write_text("/src/sim/ @o\n", encoding="utf-8")
            out = io.StringIO()
            args = [
                "--labels",
                labels,
                str(root / "changes.txt"),
                str(root / "base"),
                str(root / "head"),
            ]
            with contextlib.redirect_stdout(out):
                code = main([*args, str(root / "CODEOWNERS")])
            return code, out.getvalue()

    def test_a_weakening_fails_without_the_label(self) -> None:
        code, out = self.run_main({"src/core/a.c": ("", "int a; // NOLINT(x): y\n")}, "")
        self.assertEqual(code, 1)
        self.assertIn("::error file=src/core/a.c,line=1::suppression", out)

    def test_the_label_passes_but_still_reports(self) -> None:
        code, out = self.run_main(
            {"src/core/a.c": ("", "int a; // NOLINT(x): y\n")}, "bug,approved-exception"
        )
        self.assertEqual(code, 0)
        self.assertIn("::warning file=src/core/a.c,line=1::suppression", out)

    def test_protected_paths_get_a_notice(self) -> None:
        code, out = self.run_main({"src/sim/a.c": ("int a;\n", "int b;\n")}, "")
        self.assertEqual(code, 0)
        self.assertIn("::notice file=src/sim/a.c,line=1::", out)


if __name__ == "__main__":
    unittest.main()
