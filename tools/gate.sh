#!/usr/bin/env bash
set -euo pipefail

cd "$(git rev-parse --show-toplevel)"

step() {
  echo
  echo "== $*"
}

step hygiene
editorconfig-checker
git ls-files -z '*.sh' | xargs -0 --no-run-if-empty shellcheck
actionlint

step lint
tools/lint/c_lint.sh
tools/lint/py_lint.sh

for preset in linux-gcc linux-clang; do
  step "build $preset"
  cmake --preset "$preset" >/dev/null
  cmake --build --preset "$preset"
  ctest --preset "$preset"
done

step window-smoke
smoke="$(mktemp)"
trap 'rm -f "$smoke"' EXIT
SDL_VIDEO_DRIVER=x11 xvfb-run --auto-servernum -s "-screen 0 1280x720x24" \
  build/linux-clang/src/old-tale-sandbox --max-frames 120 | tee "$smoke"
grep -q "video=x11 " "$smoke"

step sanitizers
cmake --preset asan >/dev/null
cmake --build --preset asan
ctest --preset asan
SDL_VIDEO_DRIVER=x11 xvfb-run --auto-servernum -s "-screen 0 1280x720x24" \
  build/asan/src/old-tale-sandbox --max-frames 120

step fuzz
cmake --preset fuzz >/dev/null
cmake --build --preset fuzz
.github/scripts/run-fuzzers.sh 60

echo
echo "Gate passed"
