#!/usr/bin/env bash
# Runs the Python linters from docs/BRIEF.md §9.5 on every tracked Python file,
# the same way CI does, and stops at the first failure: ruff check, ruff
# format, and mypy --strict. The versions are pinned in
# tools/requirements-lint.txt. Install them into a venv once:
#
#   python3 -m venv .venv
#   .venv/bin/pip install --require-hashes -r tools/requirements-lint.txt
#
# Usage: tools/lint/py_lint.sh   (from anywhere in the repository; uses
# .venv/bin when it exists, PATH otherwise)
set -euo pipefail

root="$(git rev-parse --show-toplevel)"
cd "$root"
if [[ -d .venv/bin ]]; then
  PATH="$root/.venv/bin:$PATH"
fi

ruff_version=0.17.6
mypy_version=2.4.1

require_version() {
  local tool="$1" expected="$2" actual
  actual="$("$tool" --version | grep -oE '[0-9]+\.[0-9]+\.[0-9]+' | head -1 || true)"
  if [[ "$actual" != "$expected" ]]; then
    echo "$tool is ${actual:-unknown}; this repo pins $expected (tools/requirements-lint.txt)" >&2
    exit 1
  fi
}
require_version ruff "$ruff_version"
require_version mypy "$mypy_version"

mapfile -t py_files < <(git ls-files '*.py')
if [[ ${#py_files[@]} -eq 0 ]]; then
  echo "no Python files to lint" >&2
  exit 1
fi

echo "== ruff check"
ruff check --no-cache "${py_files[@]}"

echo "== ruff format"
ruff format --no-cache --check "${py_files[@]}"

echo "== mypy --strict"
mypy --config-file mypy.ini --no-incremental "${py_files[@]}"

echo "Python lint passed"
