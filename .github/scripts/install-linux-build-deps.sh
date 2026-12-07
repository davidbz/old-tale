#!/usr/bin/env bash
# Installs Ninja and the X11, Wayland, and audio headers SDL3 builds against,
# on the Ubuntu CI runners. Every Linux job that configures the project uses it.
set -euo pipefail

sudo apt-get update
sudo apt-get install -y --no-install-recommends ninja-build \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev \
  libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols \
  libdecor-0-dev libegl1-mesa-dev libgl1-mesa-dev libgles2-mesa-dev libdrm-dev \
  libgbm-dev libasound2-dev libpulse-dev libpipewire-0.3-dev libudev-dev libdbus-1-dev
