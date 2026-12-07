---
paths:
  - "**/*.c"
  - "**/*.h"
---

# C style (C17)

## Control flow
- **Return early.** Handle errors and edge cases first; keep the main path at the lowest indentation.
- No `else` after `return`, `break`, or `continue`. Prefer no `else` at all.
- Always use braces, even for one-line bodies.
- No recursion in `src/sim/`, no VLAs. `goto` only to a single `cleanup:` label.
- Functions stay under about 60 lines, with cognitive complexity of 15 or less.

## Errors: fail fast
- Any function that can fail returns `ot_err` (`OT_OK == 0`) and is marked `OT_MUST_USE`. Results go through out-parameters.
- After every call that can fail: `if (err != OT_OK) { return err; }`, or `goto cleanup` when resources must be released.
- **No best effort.** Never continue after an error, never log an error and carry on, and never substitute a default value or skip a bad entry.
- Log an error once, at the level that decides what to do about it, usually the top level. Lower levels only return it.
- Validate outside data (files, packets, commands) at the boundary. Inside, a broken invariant is an `assert`.

## Types and naming
- Use fixed-width integers (`int32_t`, `uint8_t`, …) and `bool` from `<stdbool.h>`.
- Every public symbol has its module prefix: `sim_`, `ren_`, `ui_`, `net_`, `map_`, `ast_`, `core_`, `plat_`, and `tracer_` in `tools/spritetracer/`. Only `src/core/ot_err.h` and the test harness in `tests/` use `ot_`. `tools/lint/prefixes.py` enforces this (ADR 0006).
- One header per module. Everything that isn't public is `static`.
- No hidden global mutable state. Pass context explicitly.

## Comments and constants
- No comments that narrate the code. Rename, extract a function, or add a type instead. Keep a comment only for a reason the code can't show.
- No magic numbers: name every meaningful literal with an `enum` or `static const`. `clang-tidy`'s `readability-magic-numbers` enforces this.

## Banned
`strcpy`, `strcat`, `sprintf`, `gets`, `atoi`, `atof`, `rand`, `srand`, `time`, `localtime`, `mktime`.
- Use the `core_` string helpers, the sim PRNG, and the UTC time module instead.
- Wall-clock time is always UTC in ISO 8601.

## Suppressions
- `// NOLINT(check-name): reason` must name the check and give a reason.
- Any new suppression needs the owner's `approved-exception` label. Fix the code instead.
