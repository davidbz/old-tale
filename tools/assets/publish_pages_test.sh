#!/usr/bin/env bash
set -euo pipefail

usage_status=2
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
publish="$script_dir/publish_pages.sh"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
remote="$work/remote.git"
git init -q --bare "$remote"

fail() {
  echo "publish_pages_test: $*" >&2
  exit 1
}

site() {
  git -C "$remote" ls-tree -r --name-only gh-pages | tr '\n' ' '
}

expect_site() {
  [[ "$(site)" == "$1" ]] || fail "after $2, the site holds '$(site)', not '$1'"
}

page() {
  mkdir -p "$work/$1"
  echo "$2" >"$work/$1/$3"
}

run() {
  "$publish" "$@" >/dev/null
}

refused() {
  local status=0
  "$publish" "$@" >/dev/null 2>"$work/stderr" || status=$?
  [[ $status -ne 0 ]] || fail "accepted: $*"
}

page main-1 main index.html
page main-1 main gallery.js
page pr-1 pr index.html
page pr-1 pr old.html
page pr-2 pr2 index.html

run remove "$remote" pr/7
[[ -z "$(git -C "$remote" branch --list gh-pages)" ]] || fail "removing from no site made gh-pages"

run publish "$remote" . "$work/main-1"
expect_site ".nojekyll gallery.js index.html " "the first publish"

run publish "$remote" pr/7 "$work/pr-1"
expect_site ".nojekyll gallery.js index.html pr/7/index.html pr/7/old.html " "publishing pr/7"

run publish "$remote" pr/7 "$work/pr-2"
expect_site ".nojekyll gallery.js index.html pr/7/index.html " "updating pr/7"
[[ "$(git -C "$remote" show gh-pages:pr/7/index.html)" == pr2 ]] || fail "pr/7 kept its old page"

rm "$work/main-1/gallery.js"
run publish "$remote" . "$work/main-1" 7
expect_site ".nojekyll index.html pr/7/index.html " "publishing the root again"

before="$(git -C "$remote" rev-parse gh-pages)"
run publish "$remote" . "$work/main-1" 7
[[ "$(git -C "$remote" rev-parse gh-pages)" == "$before" ]] || fail "an unchanged publish made a commit"

run remove "$remote" pr/7
expect_site ".nojekyll index.html " "removing pr/7"
[[ "$(git -C "$remote" rev-list --count gh-pages)" -eq 1 ]] || fail "gh-pages keeps history"
before="$(git -C "$remote" rev-parse gh-pages)"
run remove "$remote" pr/7
[[ "$(git -C "$remote" rev-parse gh-pages)" == "$before" ]] || fail "removing a missing folder made a commit"

racer="$work/racer.git"
git clone -q --bare "$remote" "$racer"
run publish "$racer" pr/5 "$work/pr-1"
git -C "$remote" fetch -q "$racer" gh-pages:racer
mover="$work/move-during-fetch"
cat >"$mover" <<EOF
#!/usr/bin/env bash
if [[ -e "$work/always-race" ]]; then
  git --git-dir="$remote" update-ref refs/heads/gh-pages \
    "\$(git --git-dir="$remote" commit-tree -p gh-pages -m moved "gh-pages^{tree}")"
elif [[ ! -e "$work/raced" ]]; then
  touch "$work/raced"
  git --git-dir="$remote" update-ref refs/heads/gh-pages refs/heads/racer
fi
exec "\$@"
EOF
chmod +x "$mover"
racing_config="$work/gitconfig"
git config --file "$racing_config" uploadpack.packObjectsHook "$mover"
git config --file "$racing_config" user.name racer
git config --file "$racing_config" user.email racer@example.com
GIT_CONFIG_GLOBAL="$racing_config" run publish "$remote" pr/9 "$work/pr-2" 2>/dev/null ||
  fail "a publish that lost a race failed"
[[ -e "$work/raced" ]] || fail "the race never happened"
expect_site ".nojekyll index.html pr/5/index.html pr/5/old.html pr/9/index.html " "a publish that lost a race"

run publish "$remote" . "$work/main-1" 9 12
expect_site ".nojekyll index.html pr/9/index.html " "publishing the root with PR 5 closed"

for dest in "" .. pr pr/0 pr/7/x pr/x ../pr/7 /pr/7; do
  refused publish "$remote" "$dest" "$work/pr-1"
done
refused publish "$remote" . "$work/main-1" x
refused publish "$remote" pr/9 "$work/pr-1" 9
status=0
"$publish" remove "$remote" . 2>/dev/null || status=$?
[[ $status -eq $usage_status ]] || fail "removing the root exited $status"

for odd in link .gitattributes nested/.git; do
  rm -rf "$work/odd"
  page odd odd index.html
  mkdir -p "$work/odd/nested"
  if [[ "$odd" == link ]]; then
    ln -s /etc/passwd "$work/odd/link"
  else
    touch "$work/odd/$odd"
  fi
  refused publish "$remote" pr/8 "$work/odd"
done
expect_site ".nojekyll index.html pr/9/index.html " "the refused publishes"

cat >"$remote/hooks/pre-receive" <<EOF
#!/usr/bin/env bash
exit 1
EOF
chmod +x "$remote/hooks/pre-receive"
refused publish "$remote" pr/8 "$work/pr-1"
grep -q "the push to gh-pages failed" "$work/stderr" || fail "a refused push was retried"
rm "$remote/hooks/pre-receive"

touch "$work/always-race"
GIT_CONFIG_GLOBAL="$racing_config" refused publish "$remote" pr/8 "$work/pr-1"
grep -q "gh-pages kept moving" "$work/stderr" || fail "a publish that never wins a race didn't give up"

echo "publish tests passed"
