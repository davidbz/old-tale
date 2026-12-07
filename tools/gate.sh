#!/usr/bin/env bash
# The full local gate: every check CI's ci.yml runs on Linux, one after the
# other, stopping at the first failure. Run it before opening or updating a PR.
#
#   hygiene      editorconfig-checker, shellcheck, actionlint
#   lint         tools/lint/c_lint.sh, tools/lint/py_lint.sh
#   build        the linux-gcc and linux-clang presets, built and tested
#   window-smoke the linux-clang sandbox opens an X11 window under Xvfb
#   sanitizers   the asan preset, tested, and the sandbox under Xvfb
#   fuzz         the fuzz preset, each target for 60 s
#
# It doesn't run the Windows and macOS builds or the guardrail check, which
# needs the PR's labels; run tools/lint/guardrails.sh and
# tools/lint/guardrails_tests.sh local for a preview of that.
#
# Usage: tools/gate.sh   (from anywhere in the repository)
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
