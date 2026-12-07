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

query="$build/.cmake/api/v1/query"
mkdir -p "$query"
: >"$query/codemodel-v2"
cmake --preset coverage >/dev/null
cmake --build --preset coverage
ctest --preset coverage
SDL_VIDEO_DRIVER=x11 xvfb-run --auto-servernum -s "-screen $XVFB_SCREEN" \
  "$build/src/old-tale-sandbox" --max-frames "$SMOKE_FRAMES" >/dev/null

llvm-profdata merge -sparse -o "$build/coverage.profdata" "$profiles"/*.profraw
# Every executable this configure builds, from CMake's file API, and nothing a
# previous configure left in $build. compile_fail_ignores_result is never built, on purpose.
reply="$build/.cmake/api/v1/reply"
index="$(find "$reply" -name 'index-*.json' | sort | tail -n 1)"
codemodel="$reply/$(jq -r '.reply["codemodel-v2"].jsonFile' "$index")"
binaries=()
while IFS= read -r target; do
  while IFS= read -r artifact; do
    if [[ -f "$build/$artifact" ]]; then
      binaries+=("$build/$artifact")
    fi
  done < <(jq -r 'select(.type == "EXECUTABLE") | .artifacts[].path' "$reply/$target")
done < <(jq -r '.configurations[0].targets[].jsonFile' "$codemodel")
if (( ${#binaries[@]} == 0 )); then
  echo "no executables found to report coverage for" >&2
  exit 1
fi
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
