#!/usr/bin/env bash
set -euo pipefail

# libFuzzer reads 0 seconds as no limit.
if [[ $# -lt 1 || $# -gt 2 || ! "$1" =~ ^[1-9][0-9]*$ ]]; then
  echo "usage: $0 <seconds> [target]" >&2
  exit 2
fi
seconds="$1"
target="${2:-}"
per_input_timeout_seconds=10
root="$(git rev-parse --show-toplevel)"
cd "$root"
build="build/fuzz"

mapfile -t corpora < <(find tests/fuzz/corpus -mindepth 1 -maxdepth 1 -type d | sort)
if [[ -n "$target" ]]; then
  corpora=("tests/fuzz/corpus/$target")
  if [[ ! -d "${corpora[0]}" ]]; then
    echo "no fuzz target $target in tests/fuzz/corpus/" >&2
    exit 1
  fi
fi
if [[ ${#corpora[@]} -eq 0 ]]; then
  echo "no fuzz targets in tests/fuzz/corpus/" >&2
  exit 1
fi

for corpus in "${corpora[@]}"; do
  name="$(basename "$corpus")"
  exe="$build/tests/fuzz/fuzz_$name"
  if [[ ! -x "$exe" ]]; then
    echo "$exe is missing: build the fuzz preset first" >&2
    exit 1
  fi
  work="$build/corpus/$name"
  artifacts="$build/artifacts/$name"
  rm -rf "$artifacts"
  mkdir -p "$work" "$artifacts"
  cp -R "$corpus"/. "$work"/
  echo "== fuzz_$name for ${seconds}s"
  "$exe" -max_total_time="$seconds" -timeout="$per_input_timeout_seconds" -print_final_stats=1 \
    -artifact_prefix="$artifacts/" "$work"
done
echo "Fuzzing passed"
