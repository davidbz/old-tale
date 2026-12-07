#!/usr/bin/env bash
set -euo pipefail

export SMOKE_FRAMES=120 FUZZ_SECONDS=60 XVFB_SCREEN="0 1280x720x24"
ASSETS_BUILD=build/linux-clang-assets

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

step golden-diff
python3 -m unittest discover --start-directory tools/assets --pattern 'test_*.py'
tools/assets/build_test.sh
tools/assets/publish_pages_test.sh
golden_page="$(mktemp)"
tools/assets/golden_diff.sh main HEAD "$golden_page"
rm -f "$golden_page"

for preset in linux-gcc linux-clang; do
  step "build $preset"
  cmake --preset "$preset" >/dev/null
  cmake --build --preset "$preset"
  ctest --preset "$preset"
done

step window-smoke
smoke="$(mktemp)"
trap 'rm -f "$smoke"' EXIT
SDL_VIDEO_DRIVER=x11 xvfb-run --auto-servernum -s "-screen $XVFB_SCREEN" \
  build/linux-clang/src/old-tale-sandbox --max-frames "$SMOKE_FRAMES" | tee "$smoke"
grep -q "video=x11 " "$smoke"

step sanitizers
cmake --preset asan >/dev/null
cmake --build --preset asan
ctest --preset asan
SDL_VIDEO_DRIVER=x11 xvfb-run --auto-servernum -s "-screen $XVFB_SCREEN" \
  build/asan/src/old-tale-sandbox --max-frames "$SMOKE_FRAMES"

step coverage
tools/lint/coverage.sh

step fuzz
cmake --preset fuzz >/dev/null
cmake --build --preset fuzz
.github/scripts/run-fuzzers.sh "$FUZZ_SECONDS"

step assets
cmake --preset linux-clang -B "$ASSETS_BUILD" -DOT_ASSETS=ON >/dev/null
cmake --build "$ASSETS_BUILD" --target assets
rm -rf "$ASSETS_BUILD/first-assets"
mv "$ASSETS_BUILD/assets" "$ASSETS_BUILD/first-assets"
cmake --build "$ASSETS_BUILD" --target assets
diff --recursive "$ASSETS_BUILD/first-assets" "$ASSETS_BUILD/assets"

echo
echo "Gate passed"
