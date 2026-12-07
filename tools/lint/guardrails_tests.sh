#!/usr/bin/env bash
# CI lists the head in its own job, so the PR's CMake never runs where lists are compared.
set -euo pipefail

usage() {
  printf 'usage: %s %s\n' \
    "$0" "list <ref> <out.json>" \
    "$0" "compare <base-ref> <head.json> [labels-json]" \
    "$0" "local <base-ref> <head-ref> [labels-json]" >&2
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

list() {
  local ref="$1" out="$2" tree
  tree="$work/tree-$((${#trees[@]} + 1))"
  trees+=("$tree")
  git worktree add --quiet --detach "$tree" "$ref"
  echo "== configure $ref"
  (cd "$tree" && cmake --preset linux-clang >/dev/null && ctest --preset linux-clang --show-only=json-v1) >"$out"
  # The listing holds the worktree path, which differs between the two lists.
  sed -i "s|$tree|<tree>|g" "$out"
}

compare() {
  local base_ref="$1" head_json="$2" labels_json="$3" trusted
  list "$base_ref" "$work/base.json"
  trusted="$work/guardrails.py"
  git show "$base_ref:tools/lint/guardrails.py" >"$trusted"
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
