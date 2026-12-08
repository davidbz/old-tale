# 0008: The tracer's float rules and exact golden images

- **Status:** accepted
- **Date (UTC):** 2026-12-07
- **Source:** `docs/BRIEF.md` §5 and §14, ADR 0001, `docs/design/M01-asset-pipeline.md` (The tracer, Determinism)

## Context

ADR 0001 builds every asset in CI and needs the same inputs to give byte-identical sprite sheets. §5 asks for golden-image tests of the sprite tracer. The tracer computes in `double`, and a `double` result can differ between machines in four ways:

- **Contraction.** A compiler fuses a multiply and an add into one FMA instruction, which rounds once where the source rounds twice. Clang contracts by default, Apple Clang on arm64 included.
- **Math libraries.** `sin`, `cos`, and `pow` aren't correctly rounded, and each libm rounds them its own way.
- **Reordering.** A fast-math flag lets the compiler reassociate a sum.
- **Excess precision.** x87 code keeps 80-bit intermediates. The four CI targets are x86-64 and arm64, which round every `double` operation in SSE2 or NEON registers.

## Decision

The tracer's output is a pure function of its inputs on every platform. The golden tests compare decoded palette indices exactly, with no tolerance, on all four CI builds: Linux GCC, Linux Clang, Windows clang-cl, and macOS Apple Clang.

1. **No contraction.** The `ot_tracer` target builds with `-ffp-contract=off`, spelled `/clang:-ffp-contract=off` for clang-cl (`tools/spritetracer/CMakeLists.txt`). PR #65 checked the clang-cl spelling with clang-cl 23.1.5:
   - `clang-cl -### /clang:-ffp-contract=off -c x.c` passes `"-ffp-contract=off"` to the compiler. Without the flag, it passes `"-ffp-contract=on"`.
   - For `a*b+c` at `/O2 /arch:AVX2`, the default build emits `vfmadd213sd`. The flag gives `vmulsd` and then `vaddsd`.

   Windows CI runs the CMake condition that picks this spelling, `CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC"`.
2. **Only correctly rounded operations.** The tracer uses `+`, `-`, `*`, `/`, `sqrt`, `floor`, comparisons, and conversions between integers and doubles. IEEE 754 rounds each of them correctly, so each gives the same bits everywhere. The tracer calls no other libm function.
3. **Angles are constants, never libm calls.**
   - The 32 direction turns come from half-angle formulas that start at the exact cosines of 0° and 90° (`camera.c`, PR #81). `tools/assets/turn_reference.py` computes each value to 80 digits in two independent ways, a Machin series and nested radicals. It confirms that each value is the correctly rounded double, well clear of a rounding tie. It then replays the `camera.c` formula on Python doubles and gets the same 64 bit patterns. `test_tracer_camera` compares the C table with those bits, and `tools/assets/test_turn_reference.py` keeps the table and the script in step.
   - The shadow rays aim at points 22.5° apart around the sun, and their angles reuse the same turn table.
   - The sun's cos 50° and sin 50°, and tan 5° for the radius of the sun's disc, are hex float literals in `shade.c`. Each is the correctly rounded value. They were computed to 80 digits with the series in `turn_reference.py` and checked again at 100 digits in review. No test reruns that check, unlike the turn table's.
   - The compiler rounds a decimal literal such as `0.35` to the nearest double, once, at compile time. GCC and Clang both round decimal literals correctly.
4. **Integer noise.** Material noise hashes the seed and a lattice cell with 32-bit unsigned arithmetic (lowbias32), where wrap-around is defined. Doubles only blend the values at the eight corners of the cell.
5. **One fixed order.** The tracer has no fast-math flag, no parallel loops, and no threads. It tests parts in file order and samples row by row, and every sum has one order in the source.
6. **Exact goldens.** `tests/golden/tracer/` holds each golden's input `.model` file next to its color PNG and its shadow PNG. `test_tracer_golden` renders each model and compares every decoded index with the PNG's, and it prints the first pixel that differs. No golden test runs Python, because the build runners don't all have it (ADR 0005). If one platform differs, the PR stops and reports it. A tolerance would weaken a check (§14).
7. **The same code writes the goldens.** `test_tracer_golden --write DIR` renders them into `DIR`. A golden image changes only in its own PR, with the golden-diff page (`AGENTS.md`).

## Consequences

- A golden mismatch on one platform means that one of these rules broke. It is never noise to tolerate.
- The goldens are robust to last-bit differences. On an x86-64 machine with FMA, building the tracer at `-O2 -march=native -ffp-contract=fast` emits 126 fused multiply-adds with Clang and 46 with GCC, and all ten golden strips still match (measured 2026-12-08). A bit-level difference changes a pixel only when a value sits right at a sample edge, halfway between two shades, or at a noise cutoff. The flag keeps that from depending on luck as models grow. The macOS arm64 job, where Apple Clang contracts by default, is the real check of the flag.
- A target that computes in x87, such as 32-bit x86 without SSE2, would break these rules. The project builds none.
- New tracer code follows the same rules. Review watches `tools/spritetracer/` for libm calls other than `sqrt` and `floor`. A lint rule could enforce that later.
