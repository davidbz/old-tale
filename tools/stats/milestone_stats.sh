#!/usr/bin/env bash
# Prints one milestone's numbers for its retro (docs/BRIEF.md §15): the PRs
# merged from <since> up to, not including, <until> (UTC dates), and the
# pull_request CI runs on their branches. It fetches with `gh` into a
# throwaway folder, and tools/stats/milestone_stats.py computes the table.
#
# Usage: tools/stats/milestone_stats.sh <since> <until>
#   e.g. tools/stats/milestone_stats.sh 2026-12-06 2026-12-08
set -euo pipefail

date_pattern='^[0-9]{4}-[0-9]{2}-[0-9]{2}$'
if [[ $# -ne 2 || ! "$1" =~ $date_pattern || ! "$2" =~ $date_pattern || ! "$1" < "$2" ]]; then
  echo "usage: $0 <since> <until>   (UTC dates, YYYY-MM-DD, since before until)" >&2
  exit 2
fi
since="$1"
until="$2"

cd "$(git rev-parse --show-toplevel)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir "$work/pulls" "$work/jobs"

# ISO timestamps compare as strings, and a bare date sorts before every time
# on that day.
# The list asks for few fields: commits and files for every PR at once
# exceed GitHub's GraphQL node limit, so each PR's details come one by one.
limit=1000
gh pr list --state merged --limit "$limit" --json number,mergedAt >"$work/merged.json"
if [[ "$(jq length "$work/merged.json")" -ge "$limit" ]]; then
  echo "$limit merged PRs or more: raise the limit, or the oldest are missed" >&2
  exit 1
fi
mapfile -t numbers < <(jq -r --arg since "$since" --arg until "$until" \
  '.[] | select(.mergedAt >= $since and .mergedAt < $until) | .number' "$work/merged.json")
if [[ ${#numbers[@]} -eq 0 ]]; then
  echo "no PRs merged from $since to $until" >&2
  exit 1
fi

echo "fetching ${#numbers[@]} PRs and their CI runs" >&2
fields=number,title,headRefName,headRefOid,createdAt,mergedAt,labels,comments,reviews,files
for number in "${numbers[@]}"; do
  gh pr view "$number" --json "$fields" >"$work/pr-$number.json"
  gh api "repos/{owner}/{repo}/pulls/$number" >"$work/pulls/$number.json"
done
jq -s . "$work"/pr-*.json >"$work/prs.json"
start="$(jq -r 'map(.createdAt) | min' "$work/prs.json")"
gh api --paginate --slurp \
  "repos/{owner}/{repo}/actions/runs?event=pull_request&per_page=100&created=$start..$until" \
  >"$work/runs.json"
for id in $(jq -r '.[].workflow_runs[].id' "$work/runs.json"); do
  gh api --paginate --slurp "repos/{owner}/{repo}/actions/runs/$id/jobs?filter=all&per_page=100" \
    >"$work/jobs/$id.json"
done

python3 tools/stats/milestone_stats.py "$work"
