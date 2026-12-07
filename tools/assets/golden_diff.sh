#!/usr/bin/env bash
# Usage: tools/assets/golden_diff.sh <base-ref> <head-ref> <out.html>
set -euo pipefail

if [[ $# -ne 3 ]]; then
  echo "usage: $0 <base-ref> <head-ref> <out.html>" >&2
  exit 2
fi
base_ref="$1"
head_ref="$2"
out="$3"
golden="tests/golden"

root="$(git rev-parse --show-toplevel)"
script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
merge_base="$(git -C "$root" merge-base "$base_ref" "$head_ref")"

export_golden() {
  local ref="$1" dir="$2"
  mkdir -p "$dir/$golden"
  if ! git -C "$root" cat-file -e "$ref:$golden" 2>/dev/null; then
    git -C "$root" rev-parse --verify --quiet "$ref^{commit}" >/dev/null || {
      echo "not a commit: $ref" >&2
      exit 2
    }
    return 0
  fi
  git -C "$root" archive "$ref" "$golden" | tar -x -C "$dir"
}

export_golden "$merge_base" "$work/base"
export_golden "$head_ref" "$work/head"
python3 "$script_dir/golden_diff.py" "$work/base/$golden" "$work/head/$golden" "$out"
