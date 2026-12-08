#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 0 ]]; then
  echo "usage: $0" >&2
  exit 2
fi
cd "$(git rev-parse --show-toplevel)"

mapfile -t targets < <(find tests/fuzz/corpus -mindepth 1 -maxdepth 1 -type d -printf '%f\n' | sort)
if [[ ${#targets[@]} -eq 0 ]]; then
  echo "no fuzz targets in tests/fuzz/corpus/" >&2
  exit 1
fi
printf '%s\n' "${targets[@]}" | jq --raw-input --null-input --compact-output '[inputs]'
