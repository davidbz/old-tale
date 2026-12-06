#!/usr/bin/env bash
# Runs the C linters from docs/BRIEF.md §9.5, the same way CI does, and stops
# at the first failure: clang-format, clang-tidy, cppcheck, and the Clang
# static analyzer. Each tool must be the version that
# docs/decisions/0004-pinned-lint-tools.md pins.
#
# Usage: tools/lint/c_lint.sh   (from anywhere in the repository)
set -euo pipefail

root="$(git rev-parse --show-toplevel)"
cd "$root"
build="build/lint"

mapfile -t format_files < <(git ls-files '*.c' '*.h')
# tests/compile_fail/ holds files that must not compile, on purpose.
mapfile -t source_files < <(git ls-files 'src/*.c' 'tests/*.c' | grep -v '^tests/compile_fail/')

echo "== clang-format"
clang-format --dry-run --Werror "${format_files[@]}"

echo "== configure (preset lint)"
cmake --preset lint >/dev/null

echo "== clang-tidy"
clang-tidy -p "$build" --quiet "${source_files[@]}"

echo "== cppcheck"
mkdir -p "$build/cppcheck"
cppcheck --project=.cppcheck --enable=all --inconclusive --error-exitcode=1 --quiet \
  --cppcheck-build-dir="$build/cppcheck"

# The analyzer gets a compile database with our files only, so it never
# analyzes SDL3, which takes many minutes and isn't our code to fix.
echo "== clang static analyzer"
mkdir -p "$build/analyze"
python3 tools/lint/filter_compile_db.py "$root" "$build/compile_commands.json" \
  "$build/analyze/compile_commands.json" "${source_files[@]}"
analyze-build --cdb "$build/analyze/compile_commands.json" --status-bugs -o "$build/analyze/report"

echo "C lint passed"
