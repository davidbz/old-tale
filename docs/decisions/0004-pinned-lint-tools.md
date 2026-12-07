# 0004: CI pins every lint tool version

- **Status:** accepted
- **Date (UTC):** 2026-12-06
- **Source:** `docs/design/M00-bootstrap.md`

## Context

The owner develops on Arch Linux, which ships current tool versions, such as LLVM 23. The CI runner is Ubuntu 24.04, which ships older ones, such as LLVM 18. Two versions of a formatter or linter can disagree about the same file. Code that passes locally could then fail in CI, or the reverse.

## Decision

CI installs one pinned version of every lint tool, the same versions the owner's machine has when each pin is set. A PR moves each pin.

- `shellcheck`, `actionlint`, `editorconfig-checker`, LLVM, and `cppcheck` match the versions that Arch Linux ships when the pin is set, so the owner gets them from `pacman`.
- `ruff` and `mypy` come from one hashed requirements file, installed from wheels into `.venv` both locally and in CI, so the two can't differ. `uv pip compile` regenerates the file (see its header), and `tools/lint/py_lint.sh` reads the expected versions from it, so a Dependabot bump passes the version check.

| Tool | Version | Installed by |
|---|---|---|
| `shellcheck` | 0.11.0 | `.github/scripts/install-hygiene-tools.sh`, SHA-256 checked |
| `actionlint` | 1.7.12 | the same script |
| `editorconfig-checker` | 4.0.2 | the same script |
| LLVM: `clang-format`, `clang-tidy`, `analyze-build` | 23 | `apt.llvm.org`, through `.github/scripts/install-c-lint-tools.sh`, with the signing key's fingerprint checked |
| `cppcheck` | 2.22.0 | built from its source archive by the same script, SHA-256 checked, and cached in CI |
| `ruff` | 0.17.6 | `tools/requirements-lint.txt`, installed with `pip --require-hashes` into `.venv`, locally and in CI |
| `mypy` | 2.4.1 | the same file |

`apt.llvm.org` pins the LLVM major version only, and its patch release moves forward on its own. Formatting and lint output change between major versions, not between patch releases.

The static analyzer runs as `analyze-build`, on a compile database that `tools/lint/filter_compile_db.py` reduces to our own files. `scan-build` would wrap the whole build and analyze all of SDL3, which breaks the rule that third-party code is a black box (`AGENTS.md`). Both run the same Clang static analyzer. BRIEF §9.5 and `.claude/rules/ci-guardrails.md` name `analyze-build`.

## Consequences

- A local run and a CI run of the same tool give the same result.
- Moving a pin is a small PR. That PR also fixes any new findings from the new version.
- The install script downloads release binaries from GitHub. A checksum mismatch fails the job.
