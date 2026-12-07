#!/usr/bin/env bash
set -euo pipefail

cd "$(git rev-parse --show-toplevel)"
build=build/coverage
profiles="$PWD/$build/profiles"
: "${SMOKE_FRAMES:?run it from tools/gate.sh, or set it as ci.yml does}"
: "${XVFB_SCREEN:?run it from tools/gate.sh, or set it as ci.yml does}"
threshold="$(<tools/lint/coverage-threshold.txt)"

rm -rf "$profiles"
mkdir -p "$profiles"
export LLVM_PROFILE_FILE="$profiles/%p-%m.profraw"

cmake --preset coverage >/dev/null
cmake --build --preset coverage
ctest --preset coverage
SDL_VIDEO_DRIVER=x11 xvfb-run --auto-servernum -s "-screen $XVFB_SCREEN" \
  "$build/src/old-tale-sandbox" --max-frames "$SMOKE_FRAMES" >/dev/null

llvm-profdata merge -sparse -o "$build/coverage.profdata" "$profiles"/*.profraw
# Only what this build runs: a binary left in $build by another branch would add code no test ran.
mapfile -t binaries < <(
  {
    ctest --preset coverage --show-only=json-v1 | jq -r '.tests[].command[]' | sed 's/^-D[A-Z_]*=//'
    echo "$PWD/$build/src/old-tale-sandbox"
  } | grep "^$PWD/$build/" | sort -u | while read -r path; do
    if [[ -f "$path" && -x "$path" ]]; then echo "$path"; fi
  done
)
objects=("${binaries[0]}")
for binary in "${binaries[@]:1}"; do
  objects+=(-object "$binary")
done
report=(-instr-profile="$build/coverage.profdata" -ignore-filename-regex="^$PWD/(tests|build)/")

llvm-cov report "${objects[@]}" "${report[@]}"
lines="$(llvm-cov export -summary-only "${objects[@]}" "${report[@]}" | jq '.data[0].totals.lines.percent')"
if ! awk -v lines="$lines" -v floor="$threshold" 'BEGIN { exit !(lines >= floor) }'; then
  printf -v lines "%.1f" "$lines"
  echo "line coverage is ${lines}%, below the ${threshold}% floor in tools/lint/coverage-threshold.txt" >&2
  exit 1
fi
printf "line coverage %.1f%% (floor %s%%)\n" "$lines" "$threshold"
