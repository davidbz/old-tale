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
  | `tools/spritetracer/` | `tracer_`, the sprite tracer |
  | `tests/` | `ot_`, the test harness |

  A header in a path with no entry fails. A new module adds its folder and prefix to `PREFIXES` in the same PR.
- **Golden test.** The fixture headers in `tools/lint/fixtures/prefixes/` hold good and bad names of every kind. `c_lint.sh` dumps them with the same Clang and requires exactly the findings in `expected.txt`. The test runs on Clang's real output, not on a model of it.

  `map_` and `ast_` from `.claude/rules/c-style.md` join the table in the PR that adds their folder.
- **Location tracking.** Clang prints a location's file and line only when they change. Inside a macro expansion it prints the spelling location, then the expansion location. The script applies them in that order, as Clang does, and places each name at its expansion site: the line in the header that declares it.
- `prefixes.py flags` reads only our own entries of the compile database, so none of SDL3's private include paths or defines apply. A header that yields no macros at all, not even its include guard, is an error, so a header can't pass unchecked.

## Consequences

- The cost is two Clang runs per header in the lint job.
- **The limits.** Clang sees one configuration, Linux with the lint preset's defines. A name inside an `#if` branch that isn't taken, such as `#ifdef _WIN32`, is not checked. Platform-specific declarations belong in `src/platform/`, where a review catches them.
- **The golden test covers every kind of name**: plain, nested, and same-line declarations, declarations through a macro from the same header or another header, `##` pasting, function-like macros, unions, enum tags, `static inline`, `_Thread_local`, extern arrays, forward declarations, `k_` constants, and pointers to const. A change to the fixtures or to the rule updates `expected.txt` in the same PR, and the diff shows the new findings.
