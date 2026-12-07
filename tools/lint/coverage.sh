#!/usr/bin/env bash
set -euo pipefail

cd "$(git rev-parse --show-toplevel)"
build=build/coverage
profiles="$PWD/$build/profiles"
smoke_frames=120
xvfb_screen="0 1280x720x24"
threshold="$(<tools/lint/coverage-threshold.txt)"

rm -rf "$profiles"
mkdir -p "$profiles"
export LLVM_PROFILE_FILE="$profiles/%p-%m.profraw"

cmake --preset coverage >/dev/null
cmake --build --preset coverage
ctest --preset coverage
SDL_VIDEO_DRIVER=x11 xvfb-run --auto-servernum -s "-screen $xvfb_screen" \
  "$build/src/old-tale-sandbox" --max-frames "$smoke_frames" >/dev/null

llvm-profdata merge -sparse -o "$build/coverage.profdata" "$profiles"/*.profraw
mapfile -t binaries < <(find "$build/src" "$build/tests" -name CMakeFiles -prune -o -type f -perm -u+x -print | sort)
objects=("${binaries[0]}")
for binary in "${binaries[@]:1}"; do
  objects+=(-object "$binary")
done
report=(-instr-profile="$build/coverage.profdata" -ignore-filename-regex='(_deps|tests)/')

llvm-cov report "${objects[@]}" "${report[@]}"
lines="$(llvm-cov export -summary-only "${objects[@]}" "${report[@]}" | jq '.data[0].totals.lines.percent * 10 | round / 10')"
if ! awk -v lines="$lines" -v floor="$threshold" 'BEGIN { exit !(lines >= floor) }'; then
  echo "line coverage is ${lines}%, below the ${threshold}% floor in tools/lint/coverage-threshold.txt" >&2
  exit 1
fi
echo "line coverage ${lines}% (floor ${threshold}%)"
