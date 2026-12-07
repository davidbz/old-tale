#!/usr/bin/env bash
# Runs the C linters from docs/BRIEF.md §9.5, the same way CI does, and stops
# at the first failure: clang-format, the C rules, module prefixes,
# clang-tidy, cppcheck, and the Clang static analyzer. Each tool must be the version that
# docs/decisions/0004-pinned-lint-tools.md pins.
#
# Usage: tools/lint/c_lint.sh   (from anywhere in the repository)
set -euo pipefail

root="$(git rev-parse --show-toplevel)"
cd "$root"
build="build/lint"

llvm_major=23
cppcheck_version=2.22.0

# A different tool version formats and warns differently, so a mismatch would
# show up as confusing findings. Stop before running anything.
require_version() {
  local tool="$1" expected="$2" actual
  actual="$("$tool" --version | grep -oE '[0-9]+\.[0-9]+(\.[0-9]+)?' | head -1 || true)"
  if [[ -z "$actual" ]]; then
    echo "could not read the version of $tool" >&2
    exit 1
  fi
  if [[ "$actual" != "$expected" && "$actual" != "$expected".* ]]; then
    echo "$tool is $actual; this repo pins $expected (docs/decisions/0004-pinned-lint-tools.md)" >&2
    exit 1
  fi
}
require_version clang-format "$llvm_major"
require_version clang-tidy "$llvm_major"
# analyze-build runs the analyzer through the clang on PATH.
require_version clang "$llvm_major"
require_version cppcheck "$cppcheck_version"

# Tracked files and new ones that aren't ignored, so a local run before
# `git add` checks exactly what will be committed.
mapfile -t format_files < <(git ls-files --cached --others --exclude-standard '*.c' '*.h')
# Every C file in the repo is linted. tests/compile_fail/ holds files that
# must not compile, on purpose.
mapfile -t source_files < <(git ls-files --cached --others --exclude-standard '*.c' | grep -v '^tests/compile_fail/')

echo "== clang-format"
clang-format --dry-run --Werror "${format_files[@]}"

# Banned functions, simulation rules, NOLINT reasons, and discarded
# OT_MUST_USE results (docs/decisions/0005-c-rules-lint.md).
echo "== C rules"
mapfile -t rule_files < <(printf '%s\n' "${format_files[@]}" | grep -v '^tests/compile_fail/')
python3 tools/lint/c_rules.py "${rule_files[@]}"

echo "== configure (preset lint)"
cmake --preset lint >/dev/null

# The analyzer gets a compile database with our files only, so it never
# analyzes SDL3, which takes many minutes and isn't our code to fix. Building
# it first also fails the run early when a C file has no compile entry, before
# clang-tidy would guess its flags and cppcheck would skip it.
mkdir -p "$build/analyze"
python3 tools/lint/filter_compile_db.py "$root" "$build/compile_commands.json" \
  "$build/analyze/compile_commands.json" "${source_files[@]}"

# Clang dumps each header's declarations and macros the way the build sees
# them, and prefixes.py checks every file-scope name against its module
# prefix (docs/decisions/0006-module-prefixes.md).
echo "== module prefixes"
dumps="$build/prefixes"
rm -rf "$dumps"
mkdir -p "$dumps"
# The include flags of our own files only, so none of SDL3's private paths or
# defines leak in. Written to a file first, so a failure stops the run.
python3 tools/lint/prefixes.py flags "$build/analyze/compile_commands.json" >"$dumps/flags.txt"
mapfile -t clang_flags <"$dumps/flags.txt"
dump_headers() {
  local header
  for header in "$@"; do
    mkdir -p "$dumps/$(dirname "$header")"
    clang -x c -std=c17 "${clang_flags[@]}" -fsyntax-only -Xclang -ast-dump=json "$header" >"$dumps/$header.ast.json"
    clang -x c -std=c17 "${clang_flags[@]}" -E -dD "$header" >"$dumps/$header.defs"
  done
}
fixtures="tools/lint/fixtures/prefixes"
# The fixtures hold bad names on purpose; they are checked separately below.
mapfile -t headers < <(git ls-files --cached --others --exclude-standard '*.h' | grep -v "^$fixtures/")
dump_headers "${headers[@]}"
python3 tools/lint/prefixes.py check "$dumps" "${headers[@]}"

# The check itself, on clang's real output: the fixtures must give exactly the
# findings in expected.txt.
mapfile -t fixture_headers < <(git ls-files --cached --others --exclude-standard "$fixtures/*.h")
dump_headers "${fixture_headers[@]}"
if python3 tools/lint/prefixes.py check --root "$fixtures" "$dumps" "${fixture_headers[@]}" \
  >"$dumps/fixtures.out"; then
  echo "prefixes.py found nothing in the fixtures" >&2
  exit 1
fi
diff -u "$fixtures/expected.txt" "$dumps/fixtures.out"

echo "== clang-tidy"
clang-tidy -p "$build" --quiet "${source_files[@]}"

echo "== cppcheck"
mkdir -p "$build/cppcheck"
# --force checks every preprocessor configuration, so code inside
# #ifdef _WIN32 is checked on Linux too.
cppcheck --project=.cppcheck --enable=all --inconclusive --force --error-exitcode=1 --quiet \
  --cppcheck-build-dir="$build/cppcheck"

echo "== clang static analyzer"
analyze-build --cdb "$build/analyze/compile_commands.json" --status-bugs -o "$build/analyze/report"

echo "C lint passed"
