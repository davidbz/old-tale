#!/usr/bin/env bash
set -euo pipefail

root="$(git rev-parse --show-toplevel)"
cd "$root"
build="build/lint"

llvm_major=23
cppcheck_version=2.22.0

# Another version formats and warns differently, so a mismatch stops before any check runs.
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
require_version clang "$llvm_major"
require_version cppcheck "$cppcheck_version"

mapfile -t format_files < <(git ls-files --cached --others --exclude-standard '*.c' '*.h')
# tests/compile_fail/ must not compile, on purpose.
mapfile -t source_files < <(git ls-files --cached --others --exclude-standard '*.c' | grep -v '^tests/compile_fail/')

echo "== clang-format"
clang-format --dry-run --Werror "${format_files[@]}"

echo "== C rules"
mapfile -t rule_files < <(printf '%s\n' "${format_files[@]}" | grep -v '^tests/compile_fail/')
python3 tools/lint/c_rules.py "${rule_files[@]}"

echo "== configure (preset lint)"
cmake --preset lint >/dev/null

# A compile database of our files only: the analyzer never sees SDL3.
mkdir -p "$build/analyze"
python3 tools/lint/filter_compile_db.py "$root" "$build/compile_commands.json" \
  "$build/analyze/compile_commands.json" "${source_files[@]}"

echo "== module prefixes"
dumps="$build/prefixes"
rm -rf "$dumps"
mkdir -p "$dumps"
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
mapfile -t headers < <(git ls-files --cached --others --exclude-standard '*.h' | grep -v "^$fixtures/")
dump_headers "${headers[@]}"
python3 tools/lint/prefixes.py check "$dumps" "${headers[@]}"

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
# A reused build dir kept results from older code, so a local run passed where CI failed.
rm -rf "$build/cppcheck"
mkdir -p "$build/cppcheck"
# --force checks every preprocessor branch, #ifdef _WIN32 included.
cppcheck --project=.cppcheck --enable=all --inconclusive --force --error-exitcode=1 --quiet \
  --cppcheck-build-dir="$build/cppcheck"

echo "== clang static analyzer"
analyze-build --cdb "$build/analyze/compile_commands.json" --status-bugs -o "$build/analyze/report"

echo "C lint passed"
