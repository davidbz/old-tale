# 0005: A script checks the C rules that clang-tidy can't

- **Status:** accepted
- **Date (UTC):** 2026-12-07
- **Source:** `docs/design/M00-bootstrap.md`, `docs/BRIEF.md` §9.1 and §9.5

## Context

Some C rules in the brief have no clang-tidy check:

- the banned functions list in §9.5,
- no `malloc`, `free`, `float`, or `double` in `src/sim/` (`AGENTS.md` hard rules),
- a check name and a reason on every `NOLINT` (§9.5),
- module prefixes on every public symbol (§9.1). `readability-identifier-naming` checks case style, but it can't choose a prefix by folder.

`OT_MUST_USE` has one gap too: Clang accepts `(void)f();` on an `OT_MUST_USE` function without a warning, though GCC rejects it.

## Decision

`tools/lint/c_rules.py` checks these rules on every C file in the repository except `tests/compile_fail/`. `tools/lint/c_lint.sh` runs it after `clang-format`, locally and in CI. It needs only the Python standard library.

- It tokenizes each file and drops comments, strings, and preprocessor lines, so a banned name in a comment or a string doesn't count. `clang-format` fixes the layout, so a small tokenizer finds every file-scope declaration in a header. No compiler is needed.
- **Module prefixes.** Every name a header declares at file scope must start with its folder's prefix: functions, typedefs, struct and enum tags, enum constants, variables, and macros. Macros and enum constants use the uppercase form.

  | Folder | Prefix |
  |---|---|
  | `src/core/` | `core_`, or `ot_` for the project's error type (`ot_err`, BRIEF §9.2) |
  | `src/platform/` | `plat_` |
  | `src/sim/` | `sim_` |
  | `src/render/` | `ren_` |
  | `src/ui/` | `ui_` |
  | `src/net/` | `net_` |
  | `tests/` | `ot_` (the test harness) |

  A header in a folder with no entry fails the check. A new module adds its folder and prefix to `PREFIXES` in the same PR.
- **`void-result`.** It collects every function declared with `OT_MUST_USE` and reports `(void)name(…)` on any of them.
- Its tests are in `tools/lint/test_c_rules.py`, one passing and one failing case per rule. `tools/lint/py_lint.sh` runs them with the pinned Python tools.

## Consequences

- The C rules from §9.1 and §9.5 that clang-tidy misses now fail the lint job.
- `.claude/rules/c-style.md` lists module prefixes without `ot_`. This ADR adds `ot_` for the error type and the test harness only.
- The tokenizer is not a C parser. It relies on `clang-format`'s layout, and code that `clang-format` would reject can confuse it. `c_lint.sh` runs `clang-format` first, so such code never reaches it.
