#!/usr/bin/env bash
# Installs the pinned hygiene tools for CI into the directory given as $1.
# Each version matches Arch Linux, as docs/decisions/0004-pinned-lint-tools.md says.
# The checksums live here only. A mismatch stops the script with a non-zero exit code.
set -euo pipefail

if [[ $# -ne 1 ]]; then
  echo "usage: $0 <install-dir>" >&2
  exit 2
fi

dest="$1"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
mkdir -p "$dest"

fetch() {
  local url="$1" sha="$2" out="$3"
  curl --fail --silent --show-error --location --output "$work/$out" "$url"
  echo "$sha  $work/$out" | sha256sum --check --strict --quiet -
}

fetch "https://github.com/koalaman/shellcheck/releases/download/v0.11.0/shellcheck-v0.11.0.linux.x86_64.tar.gz" \
  "b7af85e41cc99489dcc21d66c6d5f3685138f06d34651e6d34b42ec6d54fe6f6" shellcheck.tar.gz
tar -xzf "$work/shellcheck.tar.gz" -C "$work"
install -m 0755 "$work/shellcheck-v0.11.0/shellcheck" "$dest/shellcheck"

fetch "https://github.com/rhysd/actionlint/releases/download/v1.7.12/actionlint_1.7.12_linux_amd64.tar.gz" \
  "8aca8db96f1b94770f1b0d72b6dddcb1ebb8123cb3712530b08cc387b349a3d8" actionlint.tar.gz
tar -xzf "$work/actionlint.tar.gz" -C "$work" actionlint
install -m 0755 "$work/actionlint" "$dest/actionlint"

fetch "https://github.com/editorconfig-checker/editorconfig-checker/releases/download/v4.0.2/editorconfig-checker-linux-amd64.tar.gz" \
  "44efaef3ed14c6ab52eb87481d78e5e5c204796dccf26e2f4598a61ba17f8003" editorconfig-checker.tar.gz
tar -xzf "$work/editorconfig-checker.tar.gz" -C "$work" editorconfig-checker
install -m 0755 "$work/editorconfig-checker" "$dest/editorconfig-checker"
