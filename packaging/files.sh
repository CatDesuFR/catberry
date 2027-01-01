#!/usr/bin/env bash
# Builds the ready-made programs for the packages: packaging/files.sh <out dir>
#   <out>/linux and <out>/windows: larp.exe, the launcher and the SDK, from olive.patch.
# Needs what build.sh needs, and podman: the Linux launcher is built in Debian 13, so that
# it starts on every distro there is a package for. Set XWIN_ACCEPT_LICENSE=1 as for build.sh.
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
[[ $# -eq 1 ]] || { echo "usage: packaging/files.sh <out dir>" >&2; exit 2; }
mkdir -p "$1"; out=$(cd "$1" && pwd)
work=${OLIVE_WORK:-${XDG_CACHE_HOME:-$HOME/.cache}/catberry/olive}
OLIVE_ONLY_SOURCE=1 "$here/build.sh"
src=$work/src
cargo_home=${CARGO_HOME:-$HOME/.cargo}; rustup_home=${RUSTUP_HOME:-$HOME/.rustup}
commit=$(git -C "$src" rev-parse HEAD)
export CARGO_HOME=$cargo_home RUSTUP_HOME=$rustup_home LARP_BUILD="Olive (v1.4.3)" LARP_COMMIT="${commit:0:12}-olive"
# No folder names of this PC in the programs.
remap="--remap-path-prefix=$src=olive --remap-path-prefix=$cargo_home=cargo --remap-path-prefix=$rustup_home=rustup"
export CFLAGS_x86_64_pc_windows_msvc="${CFLAGS_x86_64_pc_windows_msvc:-}"
toolchain=$(cd "$src" && dirname "$(rustup which cargo)")

cd "$src"
echo "== larp.exe"
RUSTFLAGS="-C target-cpu=x86-64-v3 $remap" cargo xwin build --locked --release -p larp --target x86_64-pc-windows-msvc --xwin-arch x86_64
echo "== launcher for Windows"
(cd apps/launcher && RUSTFLAGS="-C target-feature=+crt-static --remap-path-prefix=$work=olive-build $remap" CARGO_TARGET_DIR=$work/launcher-windows \
  cargo xwin build --locked --release --target x86_64-pc-windows-msvc --xwin-arch x86_64)
echo "== launcher for Linux"
mkdir -p "$work/launcher-linux"
podman run --rm -v "$src:$src:ro" -v "$rustup_home:$rustup_home:ro" -v "$cargo_home:$cargo_home" -v "$work/launcher-linux:/target" \
  -w "$src/apps/launcher" -e CARGO_HOME -e RUSTUP_HOME -e LARP_BUILD -e LARP_COMMIT -e RUSTFLAGS="$remap" -e CARGO_TARGET_DIR=/target \
  docker.io/library/debian:13 bash -c "for try in 1 2 3; do apt-get update -qq && apt-get install -y -qq gcc libc6-dev pkg-config > /dev/null && break; sleep 5; done; PATH=$toolchain:\$PATH cargo build --locked --release"

for system in linux windows; do
  rm -rf "${out:?}/$system"
  mkdir -p "$out/$system/bin" "$out/$system/sdk"
  install -m644 target/x86_64-pc-windows-msvc/release/larp.exe "$out/$system/bin/larp.exe"
  cp -r sdk/{README.md,THEMES.md,larp_mod.h,larp_mod.hpp,build-mod.sh,template,examples} "$out/$system/sdk/"
  printf '%s\r\n' "LarpCity 1.4.3 with Olive (a modified build, not an official release)" \
    "Source, GPL-3.0-or-later: LarpCity commit $commit from https://git.larpcity.xyz/larpcity/larp" \
    "with olive.patch from https://github.com/CatDesuFR/catberry/tree/olive" > "$out/$system/OLIVE.txt"
done
install -m755 "$work/launcher-linux/release/larpcity-launcher" "$out/linux/larpcity-launcher"
mkdir -p "$out/linux/linux" && install -m755 linux/*.sh "$out/linux/linux/"
install -m755 "$work/launcher-windows/x86_64-pc-windows-msvc/release/larpcity-launcher.exe" "$out/windows/larpcity-launcher.exe"
if grep -rlaF "$HOME" "$out"; then echo "a program names this PC's home folder" >&2; exit 1; fi
sha256sum < "$here/olive.patch" | cut -d" " -f1 > "$out/patch.sha256"  # which source these are
echo "Ready in $out"
