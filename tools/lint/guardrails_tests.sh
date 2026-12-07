#!/usr/bin/env bash
# The test-list part of the guardrail check (docs/BRIEF.md §14). It lists the
# tests CMake really registers, with `ctest --preset linux-clang
# --show-only=json-v1` (exactly what CI runs), and compares the base's list
# with the head's using `guardrails.py test-lists`. That sees what reading
# text can't: a registration inside if(FALSE), a shorter foreach list, or a
# test made DISABLED.
#
# Usage:
#   tools/lint/guardrails_tests.sh list <ref> <out.json>
#       Configures <ref> in a throwaway worktree and writes its test list.
#   tools/lint/guardrails_tests.sh compare <base-ref> <head.json> [labels-json]
#       Lists <base-ref> and compares it with <head.json>, using <base-ref>'s
#       guardrails.py. CI lists the head in a separate job, so the PR's CMake
#       code never runs where the comparison happens.
#   tools/lint/guardrails_tests.sh local <base-ref> <head-ref> [labels-json]
#       Both, for a local run.
set -euo pipefail

usage() {
  sed -n '12,20p' "$0" >&2
  exit 2
}

cd "$(git rev-parse --show-toplevel)"
work="$(mktemp -d)"
trees=()
cleanup() {
  local tree
  for tree in "${trees[@]}"; do git worktree remove --force "$tree" 2>/dev/null || true; done
  rm -rf "$work"
}
trap cleanup EXIT

# list <ref> <out.json>
list() {
  local ref="$1" out="$2" tree
  tree="$work/tree-$((${#trees[@]} + 1))"
  trees+=("$tree")
  git worktree add --quiet --detach "$tree" "$ref"
  echo "== configure $ref"
  (cd "$tree" && cmake --preset linux-clang >/dev/null && ctest --preset linux-clang --show-only=json-v1) >"$out"
  # The listing holds the worktree's path; a fixed placeholder keeps two
  # listings comparable.
  sed -i "s|$tree|<tree>|g" "$out"
}

# compare <base-ref> <head.json> <labels-json>
compare() {
  local base_ref="$1" head_json="$2" labels_json="$3" trusted
  list "$base_ref" "$work/base.json"
  trusted="$work/guardrails.py"
  git show "$base_ref:tools/lint/guardrails.py" >"$trusted"
  if ! grep -q "def test_lists_main" "$trusted"; then
    # Bootstrap only: removed in the PR after the one that adds this script.
    echo "::warning::$base_ref's guardrails.py has no test-lists mode yet, so this branch's copy runs"
    cp tools/lint/guardrails.py "$trusted"
  fi
  python3 "$trusted" test-lists --labels-json="$labels_json" "$work/base.json" "$head_json"
}

case "${1:-}" in
  list)
    [[ $# -eq 3 ]] || usage
    list "$2" "$3"
    ;;
  compare)
    [[ $# -eq 3 || $# -eq 4 ]] || usage
    compare "$2" "$(realpath "$3")" "${4:-[]}"
    ;;
  local)
    [[ $# -eq 3 || $# -eq 4 ]] || usage
    list "$3" "$work/head.json"
    compare "$2" "$work/head.json" "${4:-[]}"
    ;;
  *) usage ;;
esac
