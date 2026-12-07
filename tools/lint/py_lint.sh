#!/usr/bin/env bash
# Runs the Python linters from docs/BRIEF.md §9.5 on every tracked Python file,
# the same way CI does, and stops at the first failure: ruff check, ruff
# format, and mypy --strict. The versions are pinned in
# tools/requirements-lint.txt. Install them into a venv once, from wheels only:
#
#   python3 -m venv .venv
#   .venv/bin/pip install --require-hashes --only-binary :all: -r tools/requirements-lint.txt
#
# Usage: tools/lint/py_lint.sh   (from anywhere in the repository; uses
# .venv/bin when it exists, PATH otherwise). It lints tracked files and new
# ones that aren't ignored.
set -euo pipefail

root="$(git rev-parse --show-toplevel)"
cd "$root"
if [[ -d .venv/bin ]]; then
  PATH="$root/.venv/bin:$PATH"
fi

# The expected versions come from the lock, so a Dependabot bump of the lock
# moves the check with it.
pinned() {
  sed -n "s/^$1==\([^ ]*\).*/\1/p" tools/requirements-lint.txt
}
ruff_version="$(pinned ruff)"
mypy_version="$(pinned mypy)"
if [[ -z "$ruff_version" || -z "$mypy_version" ]]; then
  echo "tools/requirements-lint.txt must pin ruff and mypy" >&2
  exit 1
fi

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

mapfile -t py_files < <(git ls-files --cached --others --exclude-standard '*.py')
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

# The lint and stats tools' own tests. They run here, with the pinned Python
# tools, not in ctest: the build runners don't all have Python 3.12.
echo "== lint tool tests"
python3 -m unittest discover --start-directory tools/lint --pattern 'test_*.py'

echo "== stats tool tests"
python3 -m unittest discover --start-directory tools/stats --pattern 'test_*.py'

echo "Python lint passed"
