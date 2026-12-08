# Engineering

How to build, test, and check Old Tale, and how a change gets to `main`. The rules behind it are in `AGENTS.md` and `docs/BRIEF.md` §9 and §14. This page is the how-to.

## Set up

You need:
- Clang 23 (with `clang-format`, `clang-tidy`, `analyze-build`, and `compiler-rt` for the sanitizers and libFuzzer),
- GCC,
- CMake 3.28 or later,
- Ninja,
- Python 3.12 or later,
- `gh` with the `gh stack` extension.

The lint tools are pinned, and `docs/decisions/0004-pinned-lint-tools.md` says why. A different version fails `c_lint.sh`'s version check before it runs.

On Arch Linux:

```sh
sudo pacman -S --needed clang llvm compiler-rt gcc cmake ninja python github-cli \
  cppcheck shellcheck actionlint editorconfig-checker wayland-protocols xorg-server-xvfb
gh extension install github/gh-stack
```

On Ubuntu, CI's scripts install everything: `.github/scripts/install-linux-build-deps.sh` (Ninja and SDL3's X11, Wayland, and audio headers), `install-c-lint-tools.sh`, and `install-hygiene-tools.sh`.

Then install `ruff` and `mypy` at the pinned versions, into `.venv` in the repo, from wheels only:

```sh
python3 -m venv .venv
.venv/bin/pip install --require-hashes --only-binary :all: -r tools/requirements-lint.txt
```

The first configure downloads SDL3 (pinned by SHA-256, `docs/decisions/0002-sdl3-fetched-and-pinned.md`) and builds it, which takes a few minutes. SDL3 and every other third-party library are a black box: they are built and linked, never linted or analyzed.

CI builds SDL3 once per preset into an install prefix and caches it (`docs/decisions/0016-sdl3-prefix-cache.md`). To do the same, build the prefix, then pass it to the configure. Both commands work with any preset:

```sh
cmake -DPRESET=dev -DPREFIX=build/sdl3-prefix/dev -P cmake/sdl3/install.cmake
cmake --preset dev -DOT_SDL3_PREFIX=build/sdl3-prefix/dev
```

The configure fails if the prefix holds an SDL3 version other than the one `cmake/sdl3/pin.cmake` pins. With `OT_SDL3_PREFIX` set to a complete prefix, `install-linux-build-deps.sh` installs only Ninja.

## Build and run

Every build configuration is a preset in `CMakePresets.json`. CI calls the same presets, so a CI failure reproduces locally with the same name. Every preset treats warnings as errors.

```sh
cmake --preset dev && cmake --build --preset dev     # build into build/dev
ctest --preset dev                                   # run the tests
build/dev/src/old-tale-sandbox                       # open the sandbox window
```

| Preset | What it is for |
|---|---|
| `dev` | Local development: Debug, the default compiler. |
| `linux-gcc`, `linux-clang` | CI's Linux builds. |
| `windows-clang-cl`, `macos-clang` | CI's Windows and macOS builds. |
| `asan` | Linux Clang with ASan and UBSan on our targets. |
| `fuzz` | Linux Clang with libFuzzer, ASan, and UBSan on the fuzz targets. |
| `lint` | The compile database that `c_lint.sh` reads. You don't build it yourself. |

The sandbox takes `--max-frames <n>` to exit on its own after `n` frames, which CI uses to prove a window opens.

## Build the assets

The `assets` target writes the models of every item registered in `tools/assets/build_assets.py`, traces each sprite sheet with `old-tale-spritetracer`, and writes the gallery (`docs/design/M01-asset-pipeline.md`). It needs Python 3.12, so it exists only when you configure with `OT_ASSETS` on:

```sh
cmake --preset linux-clang -B build/linux-clang-assets -DOT_ASSETS=ON
cmake --build build/linux-clang-assets --target assets
```

Open `build/linux-clang-assets/assets/gallery/index.html` in a browser. Each PR's CI run uploads the same folder as the `assets` artifact, then fails if a second build differs by any byte.

## Gallery on GitHub Pages

The site is served from the `gh-pages` branch: `main`'s gallery at the root, and each open PR's gallery at `pr/<number>/`.
- **`pages.yml`** builds the assets on every push to `main` and publishes the gallery at the root. It replaces everything outside `pr/`, so a later report that shares the site needs a kept folder of its own. It also removes the folder of every PR that isn't open, in case a removal never ran.
- **`gallery-preview.yml`** runs after each successful `ci` run of a PR from a branch in this repository. It copies the gallery from that run's `assets` artifact to `pr/<number>/` and keeps one PR comment that links to it. It never checks out or runs the PR's code. When the PR closes, it removes the folder.

Both call `tools/assets/publish_pages.sh`, which commits the whole site again as one commit with no parent, so `gh-pages` keeps no history. If another publish moved the branch first, the push fails its lease and the script starts again from the new tip. `tools/assets/publish_pages_test.sh` checks this against a scratch repository, and the gate runs it.

## The local gate

Run this before you open or update a PR:

```sh
tools/gate.sh
```

It runs every Linux check from CI's `ci.yml`, one after the other, and stops at the first failure:
1. **hygiene:** `editorconfig-checker`, `shellcheck`, `actionlint`.
2. **lint:** `tools/lint/c_lint.sh` and `tools/lint/py_lint.sh`.
3. **build:** the `linux-gcc` and `linux-clang` presets, built and tested.
4. **window-smoke:** the `linux-clang` sandbox opens an X11 window under Xvfb.
5. **sanitizers:** the `asan` preset, tested, plus the sandbox on an Xvfb window.
6. **coverage:** line coverage of `src/` must stay at or above the floor in `tools/lint/coverage-threshold.txt`. Lowering the floor needs the owner's label.
7. **fuzz:** each fuzz target for 60 seconds.
8. **assets:** the `assets` target, built twice, with a byte comparison of the two builds.

A first run builds SDL3 for each preset it uses, which takes a few minutes.

Each part also runs on its own:

```sh
tools/lint/c_lint.sh       # clang-format, C rules, module prefixes, clang-tidy, cppcheck, analyze-build
tools/lint/py_lint.sh      # ruff, ruff format, mypy --strict, the tools' own tests
```

To fix formatting, run `clang-format -i` on the file, or `.venv/bin/ruff format` for Python.

The gate can't run the Windows and macOS builds, and it doesn't run the guardrail check, which needs the PR's labels.

## The guardrail check

The guardrail check (`docs/BRIEF.md` §14, `.claude/rules/ci-guardrails.md`) fails a PR that might weaken a check, unless the owner adds the `approved-exception` label. For example:
- a suppression comment,
- a deleted or disabled test,
- any change to a lint config or a workflow line.

To preview it against `main`:

```sh
tools/lint/guardrails.sh main HEAD                 # what the diff changes
tools/lint/guardrails_tests.sh local main HEAD     # the tests ctest registers, base against head
```

Both take `guardrails.py` and `CODEOWNERS` from `main`, so a change to the rules is judged by the old rules. The two shell scripts run from your working tree; CI takes those from the base branch too.

## Tests

- **Unit tests** use `tests/ot_test.h` and register in `tests/CMakeLists.txt` with `ot_add_test`.
- **Expected failures** use `ot_add_failing_test`, which checks the exit code and the output pattern, and fails on any sanitizer report.
- **Fuzz targets** live in `tests/fuzz/`. Their README covers adding one and turning a crash into a regression test. `ctest` replays every corpus on every OS.
- The rules for tests are in `.claude/rules/testing.md`.
- **Golden images** live in `tests/golden/`. The tracer's goldens are compared index for index, with no tolerance, on every build (`docs/decisions/0008-tracer-float-rules-and-exact-goldens.md`). To render them, run `build/dev/tests/test_tracer_golden --write DIR`, then copy them from `DIR` into `tests/golden/tracer/`, in a golden-image PR only. Every PR's CI uploads `golden-diff`, a page that shows each added, changed, or removed golden image, old and new side by side at 4× zoom, with the changed pixels marked. To build it locally, run `tools/assets/golden_diff.sh <base-branch> HEAD golden-diff.html`, where `<base-branch>` is the branch your PR targets. Golden images change only in their own PR (`AGENTS.md`).

## Milestone stats

Each retro's Numbers table (`docs/retros/TEMPLATE.md`) comes from one command, given the milestone's first day and the day after its last, in UTC:

```sh
tools/stats/milestone_stats.sh 2026-12-06 2026-12-08
```

What each row counts:
- **CI runs** belong to the merged PR that was open on their branch when they started, since GitHub leaves `pull_requests` empty for stacked PRs. A cancelled or skipped job isn't counted; a timeout is a failure.
- **Tests** count each job's `ctest` step that ran. The job's other steps count toward its own category.
- **CI runs per PR** are attempts of the `ci` workflow with at least one counted job.
- **Review comments** are shown for owner and agent apart. Owner: chat reviews (PR comments headed `## Owner review (from chat)`), GitHub reviews with a body, and inline review comments. Agent: independent reviews posted as plain PR comments whose first line is `## Agent review`; the agent never uses GitHub reviews or inline comments, which would count as the owner's. Other comments aren't counted.
- **Pushes after the first review** are first-attempt `ci` runs that started after the first review of either kind, which a rebase can't rewrite.
- **Reverted PRs** are merged PRs titled `revert:`, `revert(…):`, or `Revert "`.
- **Labels requested** are PRs whose final commit failed a guardrails or test-list job, or that carry `approved-exception`. **Granted** are PRs merged with it.

## Getting a change to `main`

1. **Each milestone starts with a design note**, `docs/design/MNN-title.md`. Its PR merges before any code.
2. **Work in stacked PRs with `gh stack`.** Run `gh stack sync` first. Start a stack from `main` with `gh stack init <branch>`, and add a PR on top with `gh stack add <branch>`. `gh stack submit` opens the PRs, and `gh stack push` updates them.
3. **Keep each PR to one thing** and under about 400 changed lines. Use Conventional Commits, such as `feat(sim): …` or `chore(ci): …`.
4. **Run `tools/gate.sh`.** Don't open a PR you know is red.
5. **Fill in every section of the PR template**, including the protected paths the PR changes and why.
6. **The owner reviews and merges.** GitHub doesn't let the owner review their own PRs, so the owner reviews in the agent's chat, and the agent posts each review verbatim on the PR under `## Owner review (from chat)` before acting on it. After a merge, run `gh stack sync` to rebase the rest of the stack. Never delete a merged branch with `--delete-branch`: it closes the PRs stacked above it.

Nobody pushes to `main`. The `protect-main` ruleset requires a PR, passing status checks, and a linear history, and blocks force pushes and deleting the branch.
