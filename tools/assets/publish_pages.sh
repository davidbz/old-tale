#!/usr/bin/env bash
set -euo pipefail
shopt -s nullglob

branch=gh-pages
push_attempts=3
pr_number='[1-9][0-9]*'
dest_pattern="^(\\.|pr/$pr_number)$"
export GIT_AUTHOR_NAME="github-actions[bot]"
export GIT_AUTHOR_EMAIL="41898282+github-actions[bot]@users.noreply.github.com"
export GIT_COMMITTER_NAME="$GIT_AUTHOR_NAME" GIT_COMMITTER_EMAIL="$GIT_AUTHOR_EMAIL"

usage() {
  echo "usage: $0 publish <remote> . <src> [<open PR number>...]" >&2
  echo "       $0 publish <remote> pr/<number> <src>" >&2
  echo "       $0 remove <remote> pr/<number>" >&2
  echo "Publishing the root keeps the pr/ folders of the open PRs given and removes the rest." >&2
  exit 2
}

fail() {
  echo "publish_pages: $*" >&2
  exit 1
}

[[ $# -ge 3 ]] || usage
action="$1"
remote="$2"
dest="$3"
[[ "$dest" =~ $dest_pattern ]] || fail "not . or pr/<number>: $dest"
case "$action" in
  publish)
    [[ $# -ge 4 && -d "$4" ]] || usage
    src="$(realpath "$4")"
    open_prs=("${@:5}")
    [[ ${#open_prs[@]} -eq 0 || "$dest" == . ]] || usage
    for pr in "${open_prs[@]}"; do
      [[ "$pr" =~ ^$pr_number$ ]] || fail "not a PR number: $pr"
    done
    odd="$(find "$src" \( \( ! -type f ! -type d \) -o -name '.git*' \) -print -quit)"
    [[ -z "$odd" ]] || fail "only plain files and folders can be published: $odd"
    ;;
  remove)
    [[ $# -eq 3 && "$dest" != . ]] || usage
    ;;
  *) usage ;;
esac

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

for ((attempt = 1; attempt <= push_attempts; attempt++)); do
  site="$work/$attempt"
  git init -q "$site"
  tip="$(git -C "$site" ls-remote "$remote" "refs/heads/$branch" | cut -f1)"
  if [[ -n "$tip" ]]; then
    git -C "$site" fetch -q --depth=1 "$remote" "refs/heads/$branch"
    tip="$(git -C "$site" rev-parse FETCH_HEAD)"
    git -C "$site" checkout -q --detach FETCH_HEAD
  fi

  if [[ "$action" == remove && ! -e "$site/$dest" ]]; then
    echo "$dest isn't published"
    exit 0
  fi
  if [[ "$dest" == . ]]; then
    find "$site" -mindepth 1 -maxdepth 1 ! -name .git ! -name pr -exec rm -rf {} +
    for folder in "$site"/pr/*; do
      [[ " ${open_prs[*]} " == *" ${folder##*/} "* ]] || rm -rf "$folder"
    done
  else
    rm -rf "${site:?}/$dest"
  fi
  if [[ "$action" == publish ]]; then
    mkdir -p "$site/$dest"
    cp -R "$src/." "$site/$dest/"
  fi
  touch "$site/.nojekyll"

  git -C "$site" add -A
  tree="$(git -C "$site" write-tree)"
  if [[ -n "$tip" && "$tree" == "$(git -C "$site" rev-parse "$tip^{tree}")" ]]; then
    echo "$dest is already up to date"
    exit 0
  fi
  commit="$(git -C "$site" commit-tree "$tree" -m "$action $dest")"
  if git -C "$site" push -q --force-with-lease="refs/heads/$branch:$tip" "$remote" "$commit:refs/heads/$branch"; then
    echo "$action $dest: done"
    exit 0
  fi
  [[ "$(git -C "$site" ls-remote "$remote" "refs/heads/$branch" | cut -f1)" != "$tip" ]] ||
    fail "the push to $branch failed"
done
fail "$branch kept moving: gave up after $push_attempts attempts"
