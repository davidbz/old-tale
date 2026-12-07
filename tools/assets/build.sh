#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 4 ]]; then
  echo "usage: $0 <python> <tracer> <palette.tbl> <out>" >&2
  exit 2
fi
python="$(command -v "$1")"
tracer="$(realpath "$2")"
palette="$(realpath "$3")"
out="$4"
script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

rm -rf "$out/models" "$out/sprites" "$out/gallery"
mkdir -p "$out"
sheets="$("$python" "$script_dir/build_assets.py" "$out")"
cd "$out"
while read -r -a sheet; do
  "$tracer" "$palette" "${sheet[@]}" </dev/null
done <<<"$sheets"
"$python" "$script_dir/gallery.py" "$palette" gallery sprites/*/*.item
