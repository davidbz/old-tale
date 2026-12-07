#!/usr/bin/env bash
# Runs the guardrail check (docs/BRIEF.md §14) on the changes from the merge
# base of <base-ref> and <head-ref> to <head-ref>, the way CI does.
#
# guardrails.py and CODEOWNERS are taken from the merge base, so a PR can't
# weaken the check that judges it. The workflow takes this script from the
# merge base for the same reason. In the PR that first adds a file, the base
# has no copy, so the PR's own copy is used and a warning says so.
#
# Usage: tools/lint/guardrails.sh <base-ref> <head-ref> [labels,comma,separated]
set -euo pipefail

if [[ $# -lt 2 || $# -gt 3 ]]; then
  echo "usage: $0 <base-ref> <head-ref> [labels]" >&2
  exit 2
fi
base_ref="$1"
head_ref="$2"
labels="${3:-}"

cd "$(git rev-parse --show-toplevel)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
merge_base="$(git merge-base "$base_ref" "$head_ref")"

# Writes <ref>:<path> to <file> and returns 0, or returns 1 if it doesn't exist.
show() {
  local ref="$1" path="$2" file="$3"
  git cat-file -e "$ref:$path" 2>/dev/null || return 1
  mkdir -p "$(dirname "$file")"
  git show "$ref:$path" >"$file"
}

git diff --no-renames --name-only "$merge_base" "$head_ref" >"$work/changes.txt"
while IFS= read -r path; do
  show "$merge_base" "$path" "$work/base/$path" || true
  show "$head_ref" "$path" "$work/head/$path" || true
done <"$work/changes.txt"

for trusted in tools/lint/guardrails.py .github/CODEOWNERS; do
  if ! show "$merge_base" "$trusted" "$work/trusted/$trusted"; then
    echo "::warning::$trusted is new in this PR, so the PR's own copy runs"
    show "$head_ref" "$trusted" "$work/trusted/$trusted"
  fi
done

python3 "$work/trusted/tools/lint/guardrails.py" --labels "$labels" \
  "$work/changes.txt" "$work/base" "$work/head" "$work/trusted/.github/CODEOWNERS"
