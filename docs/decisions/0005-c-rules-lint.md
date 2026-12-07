# 0005: A script checks the C rules that clang-tidy can't

- **Status:** accepted
- **Date (UTC):** 2026-12-07
- **Source:** `docs/design/M00-bootstrap.md`, `docs/BRIEF.md` §9.1 and §9.5, `.claude/rules/sim.md`

## Context

Some C rules in the brief have no clang-tidy check:

- the banned functions list in §9.5,
- no heap allocation, floating point, I/O, clock, or SDL in `src/sim/` (`AGENTS.md` and `.claude/rules/sim.md`),
- a check name and a reason on every `NOLINT` (§9.5).

`OT_MUST_USE` has one gap too: Clang accepts `(void)f();` on an `OT_MUST_USE` function without a warning, and both compilers accept `(void)!f();`.

## Decision

`tools/lint/c_rules.py` checks these rules on every C file in the repository except `tests/compile_fail/`. `tools/lint/c_lint.sh` runs it after `clang-format`, locally and in CI. It needs only the Python standard library.

- It works on tokens. Comments, strings, and character literals don't count, and macro bodies are checked like code. A name called as a member, such as `p->free(p)`, isn't a call to the banned function.
- **`banned`.** No call to `strcpy`, `strcat`, `sprintf`, `gets`, `atoi`, `atof`, `rand`, `srand`, `time`, `localtime`, or `mktime`.
- **`sim-alloc`, `sim-float`, `sim-include`.** In `src/sim/`, the script reports these:
  - calls to `malloc`, `calloc`, `realloc`, `free`, `aligned_alloc`, `strdup`, and `strndup`;
  - `float`, `double`, and floating-point literals;
  - including `stdio.h`, `time.h`, `math.h`, `float.h`, `threads.h`, or any SDL header.
- **`nolint`.** Every `NOLINT`, `NOLINTNEXTLINE`, `NOLINTBEGIN`, and `NOLINTEND` names its checks without wildcards and gives a reason: `// NOLINT(check-name): reason`.
- **`void-result`.** No `(void)` cast discards the result of a function declared with `OT_MUST_USE`. That includes casts through `!` or parentheses.
- Paths are taken relative to the repository root, so the `src/sim/` rules apply however a path is written. A path outside the repository is an error.
- Its tests, in `tools/lint/test_c_rules.py`, cover a passing and a failing case for each rule, plus the exit codes. `tools/lint/py_lint.sh` runs them with the pinned Python tools in the CI `lint` job, not in `ctest`. They need Python 3.10, and the build runners don't all have it.

Module prefixes (§9.1) are not checked here. A token scanner can't find every file-scope declaration in a header. Function-pointer typedefs and anonymous structs defeat it. The prefix rule will use Clang's own syntax tree, in a later PR with its own ADR.

## Consequences

- The rules from §9.5 and `.claude/rules/sim.md` that clang-tidy misses now fail the lint job.
- The script relies on the layout that `clang-format` enforces, and `c_lint.sh` runs `clang-format` first.
