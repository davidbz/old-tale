#!/usr/bin/env bash
set -euo pipefail

tracer_failure=3
first_sheet="calibration.default.scene.idle"

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
palette="$script_dir/../../data/palette.tbl"
stand_in="$script_dir/stand_in_tracer.py"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

fail() {
  echo "build_test: $*" >&2
  exit 1
}

build() {
  "$script_dir/build.sh" python3 "$1" "$palette" "$2" >/dev/null
}

build "$stand_in" "$work/first"
for item in calibration light_tank terrain; do
  grep -q "<a href=\"$item.html\">" "$work/first/gallery/index.html" || fail "index lacks $item"
  [[ -f "$work/first/gallery/$item.html" ]] || fail "no page for $item"
done

build "$stand_in" "$work/second"
diff -r "$work/first" "$work/second" || fail "two builds differ"

touch "$work/second/sprites/light_tank/stale.png" "$work/second/gallery/stale.html"
build "$stand_in" "$work/second"
diff -r "$work/first" "$work/second" || fail "a rebuild keeps files from the last build"

failing="$work/failing-tracer"
cat >"$failing" <<EOF
#!/usr/bin/env bash
echo "\$3" >>"$work/calls"
echo "cannot trace \$3" >&2
exit $tracer_failure
EOF
chmod +x "$failing"
status=0
build "$failing" "$work/failed" 2>"$work/stderr" || status=$?
[[ $status -eq $tracer_failure ]] || fail "the build exited $status, not the tracer's $tracer_failure"
[[ "$(cat "$work/calls")" == "$first_sheet" ]] || fail "the build went on after the tracer failed"
grep -qx "cannot trace $first_sheet" "$work/stderr" || fail "the tracer's error is missing"
[[ ! -e "$work/failed/gallery" ]] || fail "a failed build wrote the gallery"

echo "build tests passed"
