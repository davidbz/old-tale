# 0003: Windows builds use clang-cl, not MSVC

- **Status:** accepted
- **Date (UTC):** 2026-12-06
- **Source:** `docs/design/M00-bootstrap.md`, approved by the owner on PR #1

## Context

§9.2 requires that ignoring an `ot_err` result fails the build. `OT_MUST_USE` does that with `__attribute__((warn_unused_result))`. MSVC's C17 mode has no such attribute. Its `_Check_return_` annotation only works under `/analyze`, so on MSVC an ignored error would compile cleanly. §4.1 allows MSVC or `clang-cl` on Windows.

## Decision

Windows builds use `clang-cl` from the MSVC developer environment. `cmake/warnings.cmake` stops the configure step with an error if the compiler is MSVC.

`clang-cl` reads `-Wall` as `/Wall`, which means `-Weverything`. Its branch in `cmake/warnings.cmake` uses `/W4 /WX` for the `-Wall -Wextra` baseline and errors, plus the other §9.5 flags in their `-W` form. `clang-cl` reads `-Wvla` as the cl option `/Wv` and drops it without a message, so that one flag is passed as `/clang:-Wvla`. A `clang-cl -###` run confirms that every flag in the set reaches the compiler.

## Consequences

- `OT_MUST_USE` and the rest of the warning set work the same on every compiler in the matrix.
- MSVC's own warnings don't run. Its static analysis would add a fourth tool next to `clang-tidy`, `cppcheck`, and the Clang static analyzer, and nothing in the brief needs it.
- The Windows build needs LLVM. The GitHub Windows runner already has it, and a Windows developer installs the Visual Studio "C++ Clang tools" component.
- `clang-cl` produces binaries with the MSVC ABI, so they link with ordinary Windows libraries, SDL3 included.
