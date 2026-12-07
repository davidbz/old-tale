"""Tests for c_rules.py: for each rule, sources that pass and sources that fail."""

import contextlib
import io
import tempfile
import unittest
from pathlib import Path

from c_rules import ROOT, check_file, main

NONE: frozenset[str] = frozenset()


def rules(path: str, source: str, must_use: frozenset[str] = NONE) -> list[str]:
    return sorted(finding.rule for finding in check_file(path, source, must_use))


class BannedTest(unittest.TestCase):
    def test_banned_calls_are_reported(self) -> None:
        source = "int f(void) { return atoi(s) + atof (s); }"
        self.assertEqual(rules("src/core/a.c", source), ["banned", "banned"])

    def test_banned_call_in_a_macro_body_is_reported(self) -> None:
        source = "#define COPY(a, b) \\\n    strcpy(a, b)\n"
        self.assertEqual(rules("src/core/a.c", source), ["banned"])

    def test_names_in_comments_strings_identifiers_and_members_pass(self) -> None:
        source = (
            '// atoi(x)\nconst char *s = "sprintf(";\nchar q = \'"\';\n'
            "int timeout(void);\nint time_left;\nint g(struct c *c) { return c->time(c); }\n"
        )
        self.assertEqual(rules("src/core/a.c", source), [])


class SimTest(unittest.TestCase):
    def test_allocation_is_reported(self) -> None:
        source = "void f(void) { void *p = malloc(4); free(p); char *d = strdup(s); }"
        self.assertEqual(rules("src/sim/a.c", source), ["sim-alloc"] * 3)

    def test_allocation_in_a_header_or_macro_is_reported(self) -> None:
        self.assertEqual(rules("src/sim/a.h", "#define SIM_NEW(n) malloc(n)\n"), ["sim-alloc"])

    def test_member_named_free_passes(self) -> None:
        self.assertEqual(rules("src/sim/a.c", "void f(struct p *p) { p->free(p); }"), [])

    def test_floating_point_is_reported(self) -> None:
        cases = [
            "float x;",
            "int f(int x) { return (int)(double)x; }",
            "int f(int x) { return x > 0.5; }",
            "int f(int x) { return x * 1e3; }",
            "int f(int x) { return x * 1e+3; }",
            "int f(int x) { return x * .5f; }",
            "int f(int x) { return x * 0x1p4; }",
            "#define SIM_REAL double\n",
        ]
        for source in cases:
            self.assertEqual(rules("src/sim/a.c", source), ["sim-float"], source)

    def test_integer_literals_pass(self) -> None:
        source = "int f(int x) { return x * 10 + 0x1E + 0xff + 7UL + 1000000; }"
        self.assertEqual(rules("src/sim/a.c", source), [])

    def test_forbidden_includes_are_reported(self) -> None:
        source = (
            "#include <stdio.h>\n#include <math.h>\n#include <SDL3/SDL.h>\n#include <stdint.h>\n"
        )
        self.assertEqual(rules("src/sim/a.c", source), ["sim-include"] * 3)

    def test_rules_apply_only_in_sim(self) -> None:
        source = "#include <stdio.h>\nvoid f(void) { float x = 0.5; free(malloc(4)); }"
        self.assertEqual(rules("src/render/a.c", source), [])


class NolintTest(unittest.TestCase):
    def test_nolint_without_check_or_reason_is_reported(self) -> None:
        cases = [
            "int x; // NOLINT\n",
            "int x; // NOLINT(bugprone-foo)\n",
            "int x; // NOLINT(*): reason\n",
            "int x; // NOLINT(bugprone-*): reason\n",
            "int x; // NOLINT(a): reason. NOLINT\n",
            "int x; /* NOLINTNEXTLINE */\n",
        ]
        for source in cases:
            self.assertEqual(rules("src/core/a.c", source), ["nolint"], source)

    def test_nolint_with_check_and_reason_passes(self) -> None:
        source = "// NOLINTNEXTLINE(bugprone-foo,cert-err33-c): the reason\nint x;\n"
        self.assertEqual(rules("src/core/a.c", source), [])


class VoidResultTest(unittest.TestCase):
    MUST_USE = frozenset({"core_load"})

    def test_discarded_must_use_result_is_reported(self) -> None:
        for call in [
            "(void)core_load();",
            "(void) core_load ();",
            "(void)!core_load();",
            "(void)(core_load());",
        ]:
            source = f"void f(void) {{ {call} }}"
            self.assertEqual(rules("src/core/b.c", source, self.MUST_USE), ["void-result"], call)

    def test_static_must_use_function_in_the_same_file_is_reported(self) -> None:
        source = "static OT_MUST_USE int load(void);\nvoid f(void) { (void)load(); }"
        self.assertEqual(rules("src/core/b.c", source), ["void-result"])

    def test_discarding_other_results_passes(self) -> None:
        source = 'void f(void) { (void)printf("x"); }'
        self.assertEqual(rules("src/core/b.c", source, self.MUST_USE), [])


class MainTest(unittest.TestCase):
    def run_main(self, args: list[str]) -> int:
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            return main(args)

    def test_exit_codes(self) -> None:
        # The files must be inside the repository; build/ is git-ignored.
        (ROOT / "build").mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
            clean = Path(folder) / "clean.c"
            clean.write_text("int x;\n", encoding="utf-8")
            dirty = Path(folder) / "dirty.c"
            dirty.write_text("int f(void) { return atoi(s); }\n", encoding="utf-8")
            self.assertEqual(self.run_main([str(clean)]), 0)
            self.assertEqual(self.run_main([str(dirty)]), 1)
        self.assertEqual(self.run_main([]), 2)
        self.assertEqual(self.run_main(["/etc/hostname"]), 2)

    def test_sim_rules_apply_however_the_path_is_written(self) -> None:
        sim = ROOT / "src" / "sim"
        sim.mkdir(parents=True, exist_ok=True)
        with tempfile.NamedTemporaryFile("w", suffix=".c", dir=sim, delete=False) as file:
            file.write("void f(void) { free(0); }\n")
        path = Path(file.name)
        try:
            relative = path.relative_to(ROOT).as_posix()
            self.assertEqual(self.run_main([str(path)]), 1)
            with contextlib.chdir(ROOT):
                self.assertEqual(self.run_main(["./" + relative]), 1)
        finally:
            path.unlink()
            if not any(sim.iterdir()):
                sim.rmdir()


if __name__ == "__main__":
    unittest.main()
