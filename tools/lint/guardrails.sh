#!/usr/bin/env bash
# Runs the guardrail check (docs/BRIEF.md §14) on a PR: the changes from the
# merge base of <base-ref> and <head-ref> to <head-ref>, the way CI does.
#
# guardrails.py and CODEOWNERS are taken from <base-ref>, the branch the PR
# merges into, not from the PR, so the PR's changes to them can't judge the PR
# itself. The workflow takes this script from <base-ref> the same way. Only
# while <base-ref> has no guardrail workflow at all, before the check first
# merges, does the PR's own copy run, with a warning.
#
# Usage: tools/lint/guardrails.sh <base-ref> <head-ref> [labels-json]
#   labels-json is the PR's label names as a JSON list, such as '["bug"]'.
set -euo pipefail

if [[ $# -lt 2 || $# -gt 3 ]]; then
  echo "usage: $0 <base-ref> <head-ref> [labels-json]" >&2
  exit 2
fi
base_ref="$1"
head_ref="$2"
labels_json="${3:-[]}"

cd "$(git rev-parse --show-toplevel)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
merge_base="$(git merge-base "$base_ref" "$head_ref")"

# True when <ref>:<path> exists. Any git failure other than "not there" stops
# the run instead of reading as "absent".
exists() {
  local ref="$1" path="$2" type
  if ! type="$(git cat-file -t "$ref:$path" 2>/dev/null)"; then
    git rev-parse --verify --quiet "$ref^{commit}" >/dev/null || {
      echo "not a commit: $ref" >&2
      exit 2
    }
    return 1
  fi
  [[ "$type" == "blob" ]]
}

# Writes <ref>:<path> to <file>. Fails the run on any error.
show() {
  local ref="$1" path="$2" file="$3"
  mkdir -p "$(dirname "$file")"
  git show "$ref:$path" >"$file"
}

# NUL-separated, so a path git would quote (such as a non-ASCII name) survives.
git diff -z --no-renames --name-only "$merge_base" "$head_ref" >"$work/changes"
while IFS= read -r -d '' path; do
  if exists "$merge_base" "$path"; then show "$merge_base" "$path" "$work/base/$path"; fi
  if exists "$head_ref" "$path"; then show "$head_ref" "$path" "$work/head/$path"; fi
done <"$work/changes"

trusted_ref="$base_ref"
if ! exists "$base_ref" .github/workflows/guardrails.yml; then
  echo "::warning::$base_ref has no guardrail check yet, so this PR's own copy runs"
  trusted_ref="$head_ref"
fi
for trusted in tools/lint/guardrails.py .github/CODEOWNERS; do
  if ! exists "$trusted_ref" "$trusted"; then
    echo "::error::$trusted_ref has no $trusted; the guardrail check can't run" >&2
    exit 1
  fi
  show "$trusted_ref" "$trusted" "$work/trusted/$trusted"
done

python3 "$work/trusted/tools/lint/guardrails.py" --labels-json="$labels_json" \
  "$work/changes" "$work/base" "$work/head" "$work/trusted/.github/CODEOWNERS"
