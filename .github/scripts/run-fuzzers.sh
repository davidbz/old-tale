#!/usr/bin/env bash
# Runs every fuzz target for the given number of seconds (docs/BRIEF.md §9.5):
# 60 on every PR, longer every night. Each target fuzzes in
# build/fuzz/corpus/<name>/, which starts with the seeds of
# tests/fuzz/corpus/<name>/ and keeps what earlier runs found there (the
# nightly job restores it from the Actions cache). New inputs never land in
# the repository. The time must be at least 1 second: libFuzzer reads 0 as
# no limit. A
# crash, leak, or sanitizer finding fails the run, and its input is saved in
# build/fuzz/artifacts/<name>/ for the CI artifact.
#
# Usage: .github/scripts/run-fuzzers.sh <seconds>   (after building the fuzz preset)
set -euo pipefail

if [[ $# -ne 1 || ! "$1" =~ ^[1-9][0-9]*$ ]]; then
  echo "usage: $0 <seconds>" >&2
  exit 2
fi
seconds="$1"
root="$(git rev-parse --show-toplevel)"
cd "$root"
build="build/fuzz"

mapfile -t corpora < <(find tests/fuzz/corpus -mindepth 1 -maxdepth 1 -type d | sort)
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
  "$exe" -max_total_time="$seconds" -timeout=10 -print_final_stats=1 \
    -artifact_prefix="$artifacts/" "$work"
done
echo "Fuzzing passed"
