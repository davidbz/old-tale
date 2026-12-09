# AGENTS.md: Old Tale

Old Tale is a skirmish-only, real-time tactics game: WW2 feel, ruined rural Europe in the rain. It is written in **C17** with our own engine on top of SDL3.

- **Full design and requirements:** [`docs/BRIEF.md`](docs/BRIEF.md). Read it in full at the start of every milestone.
- **This file:** the rules that apply to every session. When this file and the brief disagree, the brief wins. Point out the conflict in your PR.

## Workflow

1. Work milestone by milestone (`docs/BRIEF.md` §11). Don't start a milestone until the previous one is merged.
2. The first PR of each milestone is a design note in `docs/design/MNN-title.md`: data layout, module boundaries, test plan, open questions. Wait for approval before writing code.
3. **Stacked PRs.** Each PR targets the branch below it. Keep each PR under about 400 changed lines (generated files excluded), doing one thing, and green on its own.
4. **Never push to `main`.** Use Conventional Commits: `feat(sim): …`, `fix(render): …`, `test(e2e): …`, `chore(ci): …`.
5. Every PR description has: what and why, design notes, test plan, links to gallery pages or E2E videos for anything visible, and how to try it in the sandbox.
6. Every gameplay or UI feature comes with an E2E scenario (`tests/e2e/*.scn`).
7. Any PR that changes balance or unit behavior includes before-and-after bot-vs-bot numbers (once M8 is done).
8. Write a retro after each milestone in `docs/retros/MNN.md`, using `docs/retros/TEMPLATE.md`.
9. Record architecture decisions as ADRs in `docs/decisions/NNNN-title.md`. Settled decisions are in `docs/BRIEF.md` §13. Don't reopen them without an ADR.

## Hard rules

- **Never weaken a check to make CI pass.** Don't add `NOLINT` or suppressions, delete or skip tests, regenerate golden images, loosen warnings, or lower thresholds. If a check seems wrong, stop and explain why in the PR. Only the project owner can approve an exception, with the `approved-exception` label.
- **The agent never merges, approves, or labels PRs.** The owner's merge is the approval, and `approved-exception` is the owner's label alone.
- **Golden images change only in their own PR**, with the old and new images side by side. Hash goldens in `tests/golden/determinism/` are the one exception (ADR 0013, `.claude/rules/testing.md`).
- **Fail fast.** When an error happens, return it immediately. No best-effort fallbacks, no "log it and carry on", no default values on failure.
- **Return early.** Avoid `else`, and never write an `else` after a `return`, `break`, or `continue`.
- **UTC only** for every wall-clock time. The simulation never reads the clock; it counts ticks.
- **The simulation is pure and deterministic.** No I/O, clock, SDL, floating point, or `malloc` in `src/sim/`. The simulation's random numbers come only from its seeded PRNG.
- **No test-only branches in game logic.** If something is hard to test, change the design.
- **Third-party code is a black box.** SDL3 and every other vendored or fetched library is built and linked, never scanned, analyzed, linted, or fixed. Lint and analysis tools exclude it, our warning set never applies to it, and its headers come in as system headers.
- **Data-oriented design:** structure-of-arrays pools, entity handles, arenas, plain functions over arrays.
- Every visible change must be viewable in the gallery or the sandbox. **If the owner can't see it, it isn't done.**
- Prefer boring, explicit C over clever C.
- **Code explains itself.** Make the best effort to write no comments: choose names, types, and small functions that say what the code does. A comment is allowed only for a reason the code can't show, such as a security limit, a workaround for an outside tool, or the version next to a pinned Action. No file headers that repeat the brief.
- **No magic numbers.** Every literal with a meaning gets a named constant: an `enum` or `static const` in C, a module-level `UPPER_CASE` name in Python, and a named variable in shell, CMake, and workflows. `0`, `1`, and an empty string or list don't need one.

## Layout (target)

```
src/platform/   SDL3 layer, input sources (SDL and scripted)
src/sim/        deterministic simulation: pure, headless
src/render/     renderer, reads snapshots only
src/ui/         immediate-mode UI, HUD, menus, editor panels
src/net/        lockstep networking (ENet wrapped)
src/core/       ot_err, arenas, pools, fixed-point math, UTC time, logging
tools/          spritetracer (C), asset models (Python), lint, stats
data/           *.tbl tables, strings
tests/          unit, scenario, determinism, golden, e2e, fuzz
docs/           BRIEF, design notes, decisions, retros, art direction
```

## Commands

Details are in [`docs/ENGINEERING.md`](docs/ENGINEERING.md).

```
cmake --preset dev && cmake --build --preset dev   # build
ctest --preset dev                                 # tests
tools/gate.sh                                      # the full local gate, before every PR
tools/lint/c_lint.sh && tools/lint/py_lint.sh      # all linters
tools/lint/guardrails.sh main HEAD                 # preview the guardrail check
```

The `assets` target (sprites and gallery) arrives with M1.
