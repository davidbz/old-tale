"""Tests for c_rules.py: for each rule, one source that passes and one that fails."""

import unittest

from c_rules import check_file, must_use_functions

NONE: frozenset[str] = frozenset()


def rules(path: str, source: str, must_use: frozenset[str] = NONE) -> list[str]:
    return [finding.rule for finding in check_file(path, source, must_use)]


class BannedTest(unittest.TestCase):
    def test_banned_call_is_reported(self) -> None:
        self.assertEqual(rules("src/core/a.c", "int f(void) { return atoi(s); }"), ["banned"])

    def test_names_in_comments_strings_and_identifiers_pass(self) -> None:
        source = '// atoi(x)\nconst char *s = "sprintf(";\nint timeout(void);\nint time_left;\n'
        self.assertEqual(rules("src/core/a.c", source), [])


class SimTest(unittest.TestCase):
    def test_malloc_and_float_in_sim_are_reported(self) -> None:
        source = "void f(void) { float x = 1; void *p = malloc(4); free(p); }"
        self.assertEqual(
            sorted(rules("src/sim/a.c", source)), ["sim-alloc", "sim-alloc", "sim-float"]
        )

    def test_malloc_and_float_outside_sim_pass(self) -> None:
        source = "void f(void) { float x = 1; void *p = malloc(4); free(p); }"
        self.assertEqual(rules("src/render/a.c", source), [])


class NolintTest(unittest.TestCase):
    def test_bare_nolint_is_reported(self) -> None:
        self.assertEqual(rules("src/core/a.c", "int x; // NOLINT\n"), ["nolint"])

    def test_nolint_without_reason_is_reported(self) -> None:
        self.assertEqual(rules("src/core/a.c", "int x; // NOLINT(bugprone-foo)\n"), ["nolint"])

    def test_nolint_with_check_and_reason_passes(self) -> None:
        source = "int x; // NOLINTNEXTLINE(bugprone-foo): the reason\n"
        self.assertEqual(rules("src/core/a.c", source), [])


class PrefixTest(unittest.TestCase):
    def test_prefixed_header_passes(self) -> None:
        source = (
            "#ifndef PLAT_X_H\n#define PLAT_X_H\n"
            "typedef enum plat_mode { PLAT_MODE_A, PLAT_MODE_B = 2, } plat_mode;\n"
            "typedef struct plat_x { int a; } plat_x;\n"
            '_Static_assert(PLAT_MODE_A == 0, "zero");\n'
            "int plat_run(int (*cb)(void), plat_x *x);\n"
            "static inline int plat_one(void) { return 1; }\n"
            "#endif\n"
        )
        self.assertEqual(rules("src/platform/x.h", source), [])

    def test_each_kind_of_unprefixed_name_is_reported(self) -> None:
        source = (
            "#define WIDTH 4\n"
            "typedef enum plat_mode { MODE_A } plat_mode;\n"
            "typedef struct point { int x; } point;\n"
            "int run(void);\n"
            "extern int counter;\n"
        )
        found = [str(f).split(": ", 2)[2] for f in check_file("src/platform/x.h", source, NONE)]
        for name in ("WIDTH", "MODE_A", "point", "run", "counter"):
            self.assertTrue(any(f"'{name}'" in message for message in found), name)

    def test_source_files_are_not_checked_for_prefixes(self) -> None:
        self.assertEqual(rules("src/platform/x.c", "static int run(void) { return 0; }"), [])

    def test_header_in_unmapped_folder_is_reported(self) -> None:
        self.assertEqual(rules("src/audio/x.h", "int aud_run(void);"), ["prefix"])

    def test_core_may_use_the_project_prefix(self) -> None:
        self.assertEqual(rules("src/core/e.h", "typedef enum ot_err { OT_OK } ot_err;"), [])


class VoidResultTest(unittest.TestCase):
    def test_void_cast_of_must_use_call_is_reported(self) -> None:
        sources = {"src/core/a.h": "OT_MUST_USE ot_err core_load(void);"}
        must_use = must_use_functions(sources)
        self.assertEqual(must_use, frozenset({"core_load"}))
        self.assertEqual(
            rules("src/core/b.c", "void f(void) { (void)core_load(); }", must_use), ["void-result"]
        )

    def test_void_cast_of_other_call_passes(self) -> None:
        must_use = frozenset({"core_load"})
        self.assertEqual(rules("src/core/b.c", 'void f(void) { (void)printf("x"); }', must_use), [])


if __name__ == "__main__":
    unittest.main()
