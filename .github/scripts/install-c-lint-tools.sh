#!/usr/bin/env bash
# Installs the pinned C lint tools for CI (docs/decisions/0004-pinned-lint-tools.md):
#   LLVM 23 from apt.llvm.org: clang, clang-format, clang-tidy, analyze-build.
#   cppcheck 2.22.0, built from its source archive into $1 unless $1 already
#   holds that build (CI caches it).
# A wrong key fingerprint or checksum stops the script with a non-zero exit code.
set -euo pipefail

if [[ $# -ne 1 ]]; then
  echo "usage: $0 <cppcheck-install-dir>" >&2
  exit 2
fi

cppcheck_dir="$1"
llvm_major=23
llvm_key_fingerprint="6084F3CF814B57C1CF12EFD515CF4D18AF4F7421"
cppcheck_version=2.22.0
cppcheck_sha256="d74945deb2d50393430e07596b766f8a779512c7f60dac2a30ea64e059ece57b"

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

# LLVM: apt trusts only the key with the pinned fingerprint. The downloaded
# file goes into a throwaway keyring, and only that one key is exported, so
# any other key in the file is never trusted.
curl --fail --silent --show-error --location --output "$work/llvm.asc" https://apt.llvm.org/llvm-snapshot.gpg.key
gnupg_home="$work/gnupg"
mkdir -m 0700 "$gnupg_home"
GNUPGHOME="$gnupg_home" gpg --batch --quiet --import "$work/llvm.asc"
GNUPGHOME="$gnupg_home" gpg --batch --export "$llvm_key_fingerprint" >"$work/llvm.gpg"
GNUPGHOME="$gnupg_home" gpgconf --kill all
if [[ ! -s "$work/llvm.gpg" ]]; then
  echo "apt.llvm.org key file has no key with fingerprint $llvm_key_fingerprint" >&2
  exit 1
fi
sudo install -m 0644 "$work/llvm.gpg" /etc/apt/keyrings/llvm.gpg
echo "deb [signed-by=/etc/apt/keyrings/llvm.gpg] https://apt.llvm.org/noble/ llvm-toolchain-noble-${llvm_major} main" |
  sudo tee /etc/apt/sources.list.d/llvm.list >/dev/null
sudo apt-get update
sudo apt-get install -y --no-install-recommends \
  "clang-${llvm_major}" "clang-format-${llvm_major}" "clang-tidy-${llvm_major}" "clang-tools-${llvm_major}"

if [[ -x "$cppcheck_dir/bin/cppcheck" ]] && "$cppcheck_dir/bin/cppcheck" --version | grep -qx "Cppcheck ${cppcheck_version}"; then
  echo "cppcheck ${cppcheck_version} found in $cppcheck_dir"
  exit 0
fi

curl --fail --silent --show-error --location --output "$work/cppcheck.tar.gz" \
  "https://github.com/danmar/cppcheck/archive/refs/tags/${cppcheck_version}.tar.gz"
echo "$cppcheck_sha256  $work/cppcheck.tar.gz" | sha256sum --check --strict --quiet -
tar -xzf "$work/cppcheck.tar.gz" -C "$work"
cmake -S "$work/cppcheck-${cppcheck_version}" -B "$work/cppcheck-build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$cppcheck_dir" -DUSE_MATCHCOMPILER=On
cmake --build "$work/cppcheck-build"
cmake --install "$work/cppcheck-build"
