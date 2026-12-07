# M0: Bootstrap

M0 is done when a CI-built binary opens an empty window on Linux, Windows, and macOS, and every check from `docs/BRIEF.md` §9.5 that can run before game code exists is running on every PR. This note defines the repository layout, the build, the CI jobs, the guardrail check, and the stack of PRs that delivers them. It also lists what you need to install locally, and the open questions that need your answer before code starts.

## Goal and scope

These items are in scope, from the M0 row of §11:

- A CMake skeleton with the §9.5 warning set as errors on GCC, Clang, and the Windows compiler.
- A CI matrix that builds on all three operating systems and uploads the sandbox binary.
- Every lint from §9.5: `clang-format`, `clang-tidy`, `cppcheck`, the Clang static analyzer (`analyze-build`, ADR 0004), banned functions, module prefixes, `NOLINT` reasons, `ruff`, `mypy --strict`, `shellcheck`, `actionlint`, and `.editorconfig`.
- The `ot_err` error module, and a test harness wired into `ctest`.
- ASan and UBSan test runs on Linux.
- A fuzz harness with one real target, a short run on every PR, and a longer run once a week.
- The guardrail check, `tools/lint/guardrails.py` (§14).
- A PR template, licenses, third-party notices, Dependabot, and every Action pinned to a SHA.
- `docs/ENGINEERING.md`, and the commands section of `AGENTS.md` filled in.
- The agent rules kept in sync. Each PR that adds a protected file or a new command updates `CLAUDE.md`, `AGENTS.md`, `.claude/rules/`, and `.github/CODEOWNERS` in the same PR. Those paths are protected, and each PR names the ones it changes.
- `tools/stats/milestone_stats.sh` and `.py`, so the M0 retro has real numbers (§15).

These items are out of scope, and the brief places each one later:

- Arenas, pools, fixed-point math, logging, and the UTC time module come in M2, when the first caller needs them.
- The E2E harness and smoke suite come in M2.
- The performance benchmark comes in M3.
- The asset pipeline, golden images, and the gallery come in M1. GitHub Pages is already turned on, and nothing deploys to it in M0.

## Repository layout after M0

```
.github/
	CODEOWNERS                 exists; gains the new protected paths
	workflows/ci.yml           every PR and push check except the guardrails
	workflows/guardrails.yml   pull_request only, also on labeled and unlabeled
	workflows/nightly.yml      nightly fuzz run
	pull_request_template.md
	dependabot.yml             GitHub Actions and the pinned Python lint tools
CMakeLists.txt
CMakePresets.json            dev, asan, fuzz, and one preset per CI matrix entry
cmake/
	warnings.cmake             ot_set_warnings(target), per compiler
	sdl3.cmake                 pinned SDL3 fetch, see ADR 0002
	fuzz.cmake                 ot_add_fuzz_target()
src/
	core/ot_err.h, ot_err.c    error enum, OT_MUST_USE, ot_err_str()
	platform/args.h, args.c    command-line parser
	platform/main.c            opens an SDL3 window and runs the event loop
tests/
	ot_test.h                  test harness, about 100 lines
	unit/                      C unit tests
	compile_fail/              files that must not compile
	fuzz/args_fuzz.c           first fuzz target
	fuzz/corpus/args/          its seed corpus
tools/
	requirements-lint.txt      pinned ruff and mypy, with hashes
	lint/c_rules.py            banned functions, sim rules, NOLINT reasons
	lint/prefixes.py           module prefixes, from Clang's syntax tree
	lint/guardrails.py         §14 guardrail check
	lint/guardrails.sh         gathers a PR's changes with git and runs it
	lint/guardrails_tests.sh   compares the ctest test lists of base and head
	lint/test_*.py             tests for the lint scripts, run by py_lint.sh
	stats/milestone_stats.sh   fetches a milestone's PRs and CI runs with gh
	stats/milestone_stats.py   computes the retro's Numbers table from them
third_party/VERSIONS.md      SDL3 version and checksum
docs/
	ENGINEERING.md             build, test, lint, and the PR workflow
	decisions/0001 … 0005      see "Decisions recorded as ADRs"
LICENSE, LICENSE-ASSETS, THIRD_PARTY_NOTICES.md
.editorconfig, .gitignore, .clang-format, .clang-tidy, .cppcheck, ruff.toml, mypy.ini
```

`CMakePresets.json` is the one place that names build configurations. CI, `docs/ENGINEERING.md`, and local builds all call the same presets, so a CI failure reproduces locally with `cmake --preset <name>`.

## Data and module boundaries

M0 has two modules, and both stay small.

`core_` owns `ot_err`. It is an `enum` with `OT_OK == 0`. Each later value is added in the PR that first returns it. `OT_MUST_USE` expands to `__attribute__((warn_unused_result))` on every compiler in the matrix, because Windows uses `clang-cl` (ADR 0003). `ot_err_str()` returns a static string for each value. A `switch` with `-Wswitch-enum` makes the build fail if a value has no string.

`plat_` owns `main()` and the argument parser. `plat_args_parse()` takes `argc` and `argv` and fills a `plat_args` struct. An unknown flag or a bad number returns `OT_ERR_ARGS`. `main()` initializes SDL3, opens a 1280×720 window, clears it to dark grey, and polls events until it gets a quit event. A failed SDL call returns `OT_ERR_PLATFORM`. `main()` logs the error once to stderr and exits non-zero.

The optional `--max-frames N` flag makes the loop exit with code 0 after `N` frames. CI uses that flag to prove that the window opens. The M3 benchmark needs a fixed frame count too, so the flag stays after M0. It lives in the platform loop, not in game logic. The argument parser reads outside input, so it gets the first fuzz target (§9.5).

The binary is named `old-tale-sandbox` from the start, because §7 names the sandbox as the binary that CI ships.

## Build rules

- `ot_set_warnings(target)` applies the warning set to our own targets only. It never touches `CMAKE_C_FLAGS`.
- SDL3 comes in through `FetchContent` with `SYSTEM`. Its headers then count as system headers, so `-Wconversion` and `-Werror` don't fire inside SDL.
- `cmake/warnings.cmake` has three branches: GCC, Clang, and `clang-cl`. `clang-cl` reads `-Wall` as `/Wall`, which means `-Weverything`. That branch spells the set as `/W4` plus the `-W` flags that `/W4` doesn't include.
- The Windows job runs CMake and Ninja inside the MSVC developer environment. `clang-cl` needs that environment for the Windows SDK and linker.

## Test harness

Every build type that CI tests keeps `assert()` on. `CMakeLists.txt` removes `NDEBUG` from `RelWithDebInfo`. Every test preset fails when it finds no tests, and it stops a test after 60 seconds.

`tests/ot_test.h` is our own harness, about 100 lines. It has no third-party code, which §4.1 prefers. It provides `OT_EXPECT(cond)`, `OT_EXPECT_EQ_I64(a, b)`, and `ot_test_run()`, which runs a table of cases built with `OT_TEST_CASE(fn)`. A test that is never added to the table fails the build through `-Wunused-function`. Each test file builds one executable that returns non-zero on the first failed expectation and prints the file, line, and expression. The CMake function `ot_add_test()` registers the executable with `ctest`.

The Python lint scripts have `unittest` tests. `tools/lint/py_lint.sh` runs them in the CI `lint` job, not `ctest`. They need Python 3.10 or newer, and the build runners don't all have it (ADR 0005).

A compile-fail test proves that `OT_MUST_USE` works. It is a `ctest` entry that compiles a file which ignores an `ot_err` result. The test passes only when the compiler output matches the unused-result diagnostic (`PASS_REGULAR_EXPRESSION`), so a typo in the file can't make it pass.

## CI jobs

Each job starts from `permissions: contents: read`. Every Action is pinned to a full SHA with its version in a comment. Every check exits non-zero when it finds a problem. `analyze-build` runs with `--status-bugs`, `cppcheck` runs with `--error-exitcode=1`, and UBSan builds with `-fno-sanitize-recover=all`.

| Job | Runs on | Checks | PR |
|---|---|---|---|
| `hygiene` | Ubuntu 24.04 | `editorconfig-checker`, `actionlint`, `shellcheck` | 2 |
| `build (linux-gcc)` | Ubuntu 24.04 | GCC build with the warning set, then a step named `ctest` | 3 |
| `build (linux-clang)` | Ubuntu 24.04 | Clang build with the warning set, then `ctest` | 3 |
| `build (windows-clang-cl)` | Windows 2022 | `clang-cl` build with the warning set, then `ctest` | 3 |
| `build (macos-clang)` | macOS 15 | Apple Clang build with the warning set, then `ctest` | 3 |
| `window-smoke (linux, windows, macos)` | all three | runs the downloaded `old-tale-sandbox --max-frames 120` and expects exit code 0 | 6 |
| `lint` | Ubuntu 24.04, pinned tools | `clang-format` check, `clang-tidy`, `cppcheck`, `analyze-build` | 7 |
| `lint` | same job | `c_rules.py`, `ruff`, `mypy --strict` | 8 |
| `sanitizers` | Ubuntu 24.04 | Clang build with ASan and UBSan, then `ctest` | 9 |
| `fuzz-short` | Ubuntu 24.04 | every fuzz target for 60 s | 10 |
| `guardrails` | Ubuntu 24.04 | `guardrails.py` on the PR, from its own workflow | 11 |

`ci.yml` runs on `pull_request` only; after M0 the owner dropped the run on `push` to `main`. `guardrails.yml` runs on `pull_request` only, for the `opened`, `synchronize`, `reopened`, `labeled`, and `unlabeled` events. A push to `main` carries no labels, so a guardrail run there would fail on every merged exception. The nightly workflow runs each fuzz target for 30 minutes.

`analyze-build`, `clang-tidy`, and `cppcheck` skip the SDL3 sources in `build/_deps`.

**Artifacts.** Each `build` job packs `old-tale-sandbox` into a `.tar` file and uploads it under its own name, such as `sandbox-linux-clang`. The `.tar` keeps the executable bit, which `upload-artifact` drops. Every build type is `RelWithDebInfo`. The shipped binaries are `linux-clang`, `windows-clang-cl`, and `macos-clang`. `window-smoke` downloads those three and never rebuilds them, which starts the "build once, test the artifact" rule from §9.4.

**Window drivers.** `window-smoke` uses the real window system, because the `offscreen` driver never talks to one. The Windows and macOS jobs use the native driver. The Linux job uses the `x11` driver under Xvfb. The E2E suite in M2 switches to `offscreen` with the software renderer for identical screenshots (§9.4).

**Required checks.** After PR 11 merges, the agent adds these jobs to the `protect-main` ruleset as required status checks: `hygiene`, the four `build` jobs, the three `window-smoke` jobs, `lint`, `sanitizers`, `fuzz-short`, and `guardrails`. It also turns on "Require branches to be up to date". See "Decisions from review".

## Guardrail check

`tools/lint/guardrails.py` is a pure function of three inputs: the base version of each changed file, the head version of each changed file, and the PR's label list. It reads no network and no GitHub API, so fixtures can test every rule. Whole files, not diff lines, let the check tell a removed `clang-tidy` check from a moved one.

The workflow runs the base branch's copies of `guardrails.sh`, `guardrails.py`, and `CODEOWNERS`, so a PR's changes to those files don't judge the PR itself. One limit remains: GitHub runs a PR's own copy of `guardrails.yml`, so a PR can edit the workflow file itself. Every change under `.github/` is a protected path that the check flags for your review. The job fetches full history to compare against the base, and reads the PR's labels live, not from the event.

Known limits of the text-based rules, for PR 12 to close where it can:
- **Closed in PR 12b.** A registration wrapped in `if(FALSE)`, or a shortened `foreach` list, used to pass. Two jobs now compare the tests `ctest --preset linux-clang --show-only=json-v1` lists. `test-list-head` configures the head and uploads only its list. `test-list` configures the base and compares, with the base's scripts, so the PR's CMake code never runs there. Findings: a removed test; a newly `DISABLED` or `WILL_FAIL` test; a lower or removed `TIMEOUT`, or `TIMEOUT 0`; and any change to a test's command, environment, working directory, or pass, fail, or skip condition.
- **Limits of the test-list check.**
  - Only the `linux-clang` configuration is listed. A test hidden only on Windows, macOS, GCC, or the `asan` or `fuzz` presets isn't seen. Listing those too would multiply the runner minutes.
  - The head's CMake code can detect the listing job and register tests only there.
  - A renamed test reads as a removal, which the label covers.
  - A test registered only under `if(WIN32)`, `if(APPLE)`, `if(OT_SANITIZE)`, or a `CONFIGURATIONS` filter isn't listed, so removing it isn't seen. No such test exists yet.
  - The scripts always come from the base branch. PR 13 removed the fallbacks that ran a PR's own copy before the check first merged.
- A changed `PASS_REGULAR_EXPRESSION`, and a corpus file emptied rather than deleted, still pass.
- A file moved within `tests/` reads as a deletion, a false positive that the label covers.

The check fails the PR, unless the PR has the `approved-exception` label, when it does any of these:

- **Suppressions.** It adds `NOLINT`, `cppcheck-suppress`, `# noqa`, `# type: ignore`, `# shellcheck disable`, or a `#pragma GCC diagnostic` or `#pragma clang diagnostic` line.
- **Tests.** It deletes a file under `tests/`. The test-list jobs compare what `ctest` registers, which covers removed, disabled, and weakened tests and lowered timeouts. They replaced the text rules for test registrations and timeouts after M0.
- **Check configs.** It changes a check config at all, tightening included: `.clang-tidy`, `.cppcheck`, `.editorconfig`, ruff and mypy configs at any depth, `cmake/warnings.cmake`, `cmake/sanitizers.cmake`, `cmake/fuzz.cmake`, `CMakePresets.json`, `tools/requirements-lint.txt`, `tools/lint/`, `.github/scripts/`, and threshold files.
- **Workflows.** It removes or edits a line of a workflow, keyed by its job, or adds a line that can switch a check off (`if:`, `continue-on-error:`, a path or branch filter, a matrix `exclude:`).
- **Warnings in other CMake files.** It adds `-Wno-`, `-w`, `-fno-sanitize`, or `-fsanitize-recover`, edits `OT_WARNINGS`/`OT_SANITIZE` through `$<...>` or a list operation, or drops an `ot_configure_target()` call.
- **E2E timeouts.** A rule for lowered scenario timeouts arrives with the first `tests/e2e/*.scn` in M2, as BRIEF §14 requires. The M2 design note must include it.

The owner chose "any change" for configs and workflows after a review of PR 12 got eleven kinds of loosening past rules that tried to spot only weakening. Replayed over the first 20 merged PRs, the rules would have asked for the label on 14, all of them CI, lint, or build configuration work, which M0 is mostly made of.

The check never fails on a change to a protected path alone. It writes a warning annotation for each protected path in the PR, using the base branch's `CODEOWNERS`.

The label stays on a PR after later pushes. So the check annotates every weakening it finds, even when the label is present. You then see each one, including any that arrived after you applied the label.

## Decisions recorded as ADRs in this milestone

Each ADR is written in the first PR that relies on it.

- **ADR 0001.** Generated assets are built in CI, not committed, and cached by an input hash. §13 already settles this, and §10 asks for the record in `docs/decisions/`.
- **ADR 0002.** SDL3 is fetched by CMake `FetchContent` from the release tarball of one pinned 3.4.x version, checked against a SHA-256 hash, and built as a static library on all three operating systems. The version and hash go into `third_party/VERSIONS.md`. Ubuntu 24.04 has no SDL3 package, and one source on every OS means one SDL version. The system `sdl3` package on your machine is not used.
- **ADR 0003.** Windows builds use `clang-cl`, not MSVC. MSVC's C17 mode has no `warn_unused_result` attribute, so `OT_MUST_USE` would do nothing there, and §9.2 needs ignored results to fail the build. §4.1 allows `clang-cl`.
- **ADR 0004.** CI pins every lint tool version. LLVM comes from `apt.llvm.org` at one major version. `ruff` and `mypy` come from `tools/requirements-lint.txt` with hashes. `shellcheck`, `actionlint`, and `editorconfig-checker` come from release binaries with checksums. Ubuntu 24.04 ships LLVM 18, and your machine has LLVM 23. Two versions format code differently, so a local format pass could fail in CI. The pins match the versions on your machine today.
- **ADR 0005.** The linters that `clang-tidy` can't express live in `tools/lint/c_rules.py`. The script covers banned functions everywhere. It covers `malloc`, `free`, `float`, and `double` inside `src/sim/`. It covers `NOLINT` without a check name and a reason. It also covers module prefixes. `readability-identifier-naming` checks case style, but it can't pick a prefix by directory. The script maps each directory to its prefix, such as `src/sim/` to `sim_`, and checks every public symbol in that directory's headers.

## Planned stack

Each PR targets the branch below it. Sizes are changed lines, estimated before any code exists. Each PR is green on its own.

| # | Title | Scope | Size | Adds CI |
|---|---|---|---|---|
| 0 | `docs(design): M0 bootstrap design note` | this file | ~250 | none |
| 1 | `chore(repo): add MIT and CC BY 4.0 licenses` | `LICENSE`, `LICENSE-ASSETS`, `THIRD_PARTY_NOTICES.md`, all verbatim license text | ~450, verbatim | none |
| 2 | `chore(repo): editorconfig, PR template, Dependabot, hygiene CI` | `.editorconfig`, `.gitignore`, PR template, `dependabot.yml`, first `ci.yml`, ADR 0001, ADR 0004 for the hygiene tools | ~250 | `hygiene` |
| 3 | `build: CMake skeleton, warning set, and test harness` | `CMakeLists.txt`, `CMakePresets.json`, `cmake/warnings.cmake`, `tests/ot_test.h` with a self-test, build matrix, ADR 0003 | ~350 | four `build` jobs with `ctest` |
| 4 | `feat(core): ot_err module` | `src/core/ot_err.*`, its unit test, the compile-fail test | ~200 | none, tests run in `build` |
| 5 | `feat(platform): SDL3 window and argument parser` | `cmake/sdl3.cmake`, `src/platform/`, `OT_ERR_ARGS`, `OT_ERR_PLATFORM`, parser tests, artifact upload, `third_party/VERSIONS.md`, ADR 0002 | ~350 | artifact upload |
| 6 | `ci: open the window from the CI-built binaries` | `window-smoke` job | ~100 | `window-smoke` on three operating systems |
| 7 | `chore(lint): clang-format, clang-tidy, cppcheck, and the static analyzer` | `.clang-format`, `.clang-tidy` with a reason for each exclusion, `.cppcheck`, `cmake/lint.cmake` (removed after M0), LLVM pin in ADR 0004 | ~250 | `lint` |
| 8 | `chore(lint): C rules script, ruff, and mypy` | `tools/lint/c_rules.py` and its tests, `ruff.toml`, `mypy.ini`, `tools/requirements-lint.txt`, ADR 0005 | ~350 | three steps in `lint` |
| 9 | `test: ASan and UBSan run on Linux` | `asan` preset and its CI job | ~80 | `sanitizers` |
| 10 | `test(fuzz): libFuzzer harness and the argument parser target` | `cmake/fuzz.cmake`, `fuzz` preset, `tests/fuzz/args_fuzz.c`, seed corpus, `weekly.yml` | ~200 | `fuzz-short`, weekly fuzz |
| 11 | `chore(ci): guardrail check, engine and suppression rules` | `guardrails.py` file loading, label handling, annotations, the suppressions and tests rules, `guardrails.yml` | ~350 | `guardrails` |
| 12 | `chore(ci): guardrail rules for timeouts, warnings, configs, and CI` | the other rule groups and their fixtures | ~350 | none, it extends `guardrails` |
| 13 | `docs: ENGINEERING.md and AGENTS.md commands` | `docs/ENGINEERING.md`, the commands section of `AGENTS.md` with `cmake --preset` | ~200 | none |
| 14 | `chore(tools): milestone stats script` | `tools/stats/milestone_stats.py` and its tests | ~300 | none, covered by `lint` and `ctest` |

Branches are named `m0/NN-short-name`, such as `m0/03-cmake-skeleton`.

The stack puts CI in PR 2, so every later PR runs under the checks that already exist. Each PR adds a check and the code that must pass it, and no PR depends on a check from a later PR. PR 7 formats and fixes the C code from PRs 3 to 6 in the same PR, so that it lands green.

PR 1 holds only verbatim license text, which counts as generated for the size limit.

`milestone_stats.sh` fetches the PRs and step-level CI results with `gh`, and `milestone_stats.py` computes the table from the files, without running anything. The `ctest` step has the same name in every job, so the script reports a "tests" failure rate apart from the "build" failure rate (§15). GitHub leaves a run's `pull_requests` field empty for stacked PRs, so a run belongs to the merged PR that was open on its branch when the run started. Runs of PRs closed without merging aren't counted.

After the stack merges, the M0 retro goes in `docs/retros/M00.md` in its own PR.

## Test plan

- `ot_err`: one test checks that every value has a string. A second test checks that `OT_OK` is 0. The compile-fail test proves `OT_MUST_USE`, as described in "Test harness".
- `plat_args_parse()`: unit tests for each flag, for an unknown flag, and for a bad number, each expecting the specific `ot_err`. The fuzz target runs it on random `argv` arrays.
- `c_rules.py` and `guardrails.py`: one passing fixture and one failing fixture for each rule. The guardrail check also has a fixture with the `approved-exception` label, and one that checks the annotation is still written under that label.
- The window: `window-smoke` on all three operating systems, using the artifacts from the `build` jobs.
- The warning set: PR 3 shows in its description that a file with an unused variable fails every matrix entry. The PR does not commit that file.

## Stacking tool

The stack uses plain git branches, the default in §10. A tool such as `git-spice` saves time on rebases after a merge. It also adds a dependency that the rules in `CLAUDE.md` don't cover. Plain git can be replaced later without changing anything else.

## Local tools to install

You run Arch Linux. Your machine already has GCC 16, Clang 23 with `clang-tidy`, `clang-format`, and `analyze-build`, `compiler-rt` for the sanitizers and libFuzzer, CMake 4.5, Ninja, Python 3.14, `ffmpeg`, and `gh`.

1. Install the system tools that are missing:

	```sh
	sudo pacman -S --needed cppcheck shellcheck actionlint editorconfig-checker wayland-protocols xorg-server-xvfb
	```

2. After PR 8 merges, install `ruff` and `mypy` at the versions CI pins, in a virtual environment in the repo:

	```sh
	python -m venv .venv
	.venv/bin/pip install --require-hashes -r tools/requirements-lint.txt
	```

`wayland-protocols` is not on your machine yet, and SDL3 may need it to build its Wayland backend. `xorg-server-xvfb` lets you run the Linux `window-smoke` command locally. PR 5 lists any other package that the first configure step reports missing.

`tools/gate.sh` runs every Linux check that CI runs, so a local run matches CI. `docs/ENGINEERING.md` has the details.

## Decisions from review

The owner answered the open questions on PR #1.

1. **The `--max-frames` flag.** Approved. CI uses it to prove that the window opens, and the M3 benchmark uses it later.
2. **The Windows compiler.** `clang-cl` is approved. The costs are small. MSVC's own warnings don't run, and the build needs LLVM, which the Windows runner already has. The binaries are compatible with ordinary Windows libraries.
3. **Protecting the build files.** `CMakeLists.txt` and `cmake/` are now protected in `.github/CODEOWNERS` and BRIEF §14 (they also had `.claude/settings.json` ask rules until the owner turned local edit prompts off). PR #2 makes that change.
4. **More deny rules for labels.** PR #2 denies `gh pr create` and `gh issue create` with a label flag.
5. **The size limit for verbatim text.** Verbatim license text counts as generated, so PR 1 is within the limit.
6. **The required status checks.** The agent adds them to the `protect-main` ruleset with `gh api` after PR 11 merges, and the owner approves that call. A required check that never runs blocks the merge, so adding the checks earlier would block every PR in the stack.
