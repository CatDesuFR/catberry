#!/bin/bash
# Add Chablis's build dependencies before running the shared packager.
set -euo pipefail
case "$1" in
    arch) pacman -Syu --noconfirm --needed pkgconf glfw libglvnd libxrandr wayland ;;
    debian13|ubuntu26.04)
        apt-get update
        DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends             -o Acquire::Retries=3 pkg-config libglfw3-dev libgl-dev libx11-dev libxrandr-dev libwayland-dev
        ;;
    fedora) ;; # The spec supplies the build dependencies.
    *) echo "Chablis has no package target for $1." >&2; exit 2 ;;
esac
exec bash "$(dirname "$0")/build.sh" "$@"
