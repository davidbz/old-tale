# 0006: Clang's syntax tree checks module prefixes

- **Status:** accepted
- **Date (UTC):** 2026-12-07
- **Source:** `docs/BRIEF.md` §9.1 and §9.2, ADR 0005

## Context

§9.1 asks for a module prefix on every public symbol. `readability-identifier-naming` in clang-tidy checks case style, but it can't choose a prefix by folder. The first version of the C rules script found declarations with a token scanner. Its review showed that function-pointer typedefs, anonymous structs, nested tags, and same-line declarations defeat a token scanner (ADR 0005).

## Decision

`tools/lint/prefixes.py` checks the names that Clang itself sees.

- For every header, `tools/lint/c_lint.sh` runs `clang -Xclang -ast-dump=json` and `clang -E -dD` with the include flags of the compile database, and saves the output. `prefixes.py` only reads those files. It never runs a process, so no lint suppression is needed.
- The names checked are functions, variables, typedefs, struct, union, and enum tags, enum constants, and macros. Nested tags and enum constants count too, because C puts them at file scope. Fields, parameters, and implicit declarations don't count.
- A name passes when it starts with its folder's prefix, in any case, so macros and enum constants use the uppercase form. A `const` variable may also add the `k_` that `.clang-tidy` requires, as in `k_plat_table`.

  | Path | Prefix |
  |---|---|
  | `src/core/ot_err.h` | `ot_`, the project's one error type (§9.2) |
  | `src/core/` | `core_` |
  | `src/platform/` | `plat_` |
  | `src/sim/` | `sim_` |
  | `src/render/` | `ren_` |
  | `src/ui/` | `ui_` |
  | `src/net/` | `net_` |
  | `tests/` | `ot_`, the test harness |

  A header in a path with no entry fails. A new module adds its folder and prefix to `PREFIXES` in the same PR.
- **Golden test.** The fixture headers in `tools/lint/fixtures/prefixes/` hold good and bad names of every kind. `c_lint.sh` dumps them with the same Clang and requires exactly the findings in `expected.txt`. The test runs on Clang's real output, not on a model of it.

## Consequences

- The prefix rule is exact for anything Clang can parse. The cost is two Clang runs per header in the lint job.
- Clang prints a location's file and line only when they change, so the script carries both forward in print order. The golden test fails if that logic breaks.
- A change to the fixtures or to the rule updates `expected.txt` in the same PR, and the diff shows the new findings.
