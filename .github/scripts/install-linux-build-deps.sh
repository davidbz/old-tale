#!/usr/bin/env bash
set -euo pipefail

sdl3_build_deps=(
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev
  libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols
  libdecor-0-dev libegl1-mesa-dev libgl1-mesa-dev libgles2-mesa-dev libdrm-dev
  libgbm-dev libasound2-dev libpulse-dev libpipewire-0.3-dev libudev-dev libdbus-1-dev
)
archive_dir="${APT_ARCHIVE_DIR:-}"
sdl3_prefix="${OT_SDL3_PREFIX:-}"

# SDL3 already built in the prefix (ADR 0016) needs only Ninja. The apt cache is read if it was
# restored, but never created here, so a saved one always holds the packages that build SDL3.
if [[ -n "$sdl3_prefix" && -f "$sdl3_prefix/lib/cmake/SDL3/SDL3Config.cmake" ]]; then
  sdl3_build_deps=()
  if [[ ! -d "$archive_dir" ]]; then
    archive_dir=""
  fi
fi

archive_options=()
if [[ -n "$archive_dir" ]]; then
  mkdir -p "$archive_dir/partial"
  archive_dir="$(realpath "$archive_dir")"
  archive_options=(-o "Dir::Cache::Archives=$archive_dir")
fi

sudo apt-get update
sudo apt-get install -y --no-install-recommends "${archive_options[@]}" ninja-build "${sdl3_build_deps[@]}"

if [[ -z "$archive_dir" ]]; then
  exit 0
fi
sudo chown -R "$(id -u):$(id -g)" "$archive_dir"
