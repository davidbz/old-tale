---
paths:
  - ".github/**"
  - ".editorconfig"
  - ".clang-tidy"
  - ".clang-format"
  - ".cppcheck"
  - "ruff.toml"
  - "mypy.ini"
  - "tools/lint/**"
  - "tools/requirements-lint.txt"
  - "data/*.tbl"
  - "**/CMakeLists.txt"
  - "CMakePresets.json"
  - "cmake/**"
---

# CI and guardrails

These paths (plus `.claude/`, `CLAUDE.md`, `AGENTS.md`, golden images, and fuzz corpora) are **protected**. They are listed in `CODEOWNERS`, and every change needs the owner's review before merge. Any change that weakens a check also needs the `approved-exception` label.

## Never, without an approved exception
The guardrail check (`tools/lint/guardrails.py`) fails a PR without the label for any change to a check config (lint configs, `cmake/c_settings.cmake`, `cmake/warnings.cmake`, `cmake/sanitizers.cmake`, `cmake/fuzz.cmake`, `cmake/coverage.cmake`, `CMakePresets.json`, `tools/lint/`, `.github/scripts/`, `.github/actions/`, thresholds), and for any edited or removed workflow line. Tightening needs the label too. In practice, that means:
- Disable or loosen a compiler warning, a `clang-tidy` check, `cppcheck`, a sanitizer, or a linter.
- Remove a CI job, mark one `continue-on-error`, or narrow its operating-system matrix.
- Lower a performance threshold, a fuzz duration, or an E2E timeout.
- Change an existing line of an E2E scenario (`tests/e2e/**/*.scn`): a timeout raised or lowered, a check reworded, or a line removed or moved. Adding lines is fine, but `quit` only as the last line. The guardrail's `scenarios` rule flags each one.
- Change balance values in `data/*.tbl` without bot-vs-bot numbers in the PR.

## Workflow security
- Pin every action to a full commit SHA, with the version in a comment.
- Default to `permissions: contents: read`; each job asks only for what it needs.
- No secrets in PR workflows, and never use `pull_request_target`.
- CI builds artifacts once. Later jobs (E2E, bot-vs-bot, release smoke tests) download them and never rebuild.

## Required jobs (grow with milestones)
- Build on Linux (GCC and Clang), Windows, and macOS, with warnings as errors.
- `clang-tidy`, `cppcheck`, the Clang static analyzer (`analyze-build`), format check, banned-function check, guardrail check.
- Unit, scenario, and determinism tests; ASan and UBSan; line coverage of `src/` at or above `tools/lint/coverage-threshold.txt`.
- Assets, golden images, and gallery; performance benchmark.
- E2E smoke tests; fuzzing (60 s on every PR, 30 min nightly).
- Bot-vs-bot, from M8.
- Loopback multiplayer, from M10.
