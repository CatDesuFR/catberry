#!/bin/bash
# Installs a built package in a fresh container of its distro, with only
# what the package manager pulls in, and checks `<program> -v`.
#   PROGRAM=catberry-ac VERSION=1.1.2 ci/smoke.sh <target> <package dir> [launcher dir]
# The launcher dir holds the launcher's packages, for tools that need it.
set -euo pipefail
target=$1
pkgdir=$(realpath "$2")
launcherdir=${3:+$(realpath "$3")}
: "${PROGRAM:?}" "${VERSION:?}"

case "$target" in
arch) pattern='*.pkg.tar.zst' ;;
fedora) pattern='*.rpm' ;;
debian13 | ubuntu26.04) pattern="*+${target}_amd64.deb" ;;
*) echo "unknown target $target" >&2; exit 2 ;;
esac

# apt with retries: Ubuntu's mirrors sometimes serve a file mid-update
# ("Hash Sum mismatch"); a fresh try usually gets the right one.
apt_install() {
    for try in 1 2 3; do
        apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y -o Acquire::Retries=3 "$@" && return 0
        echo "apt failed (try $try), retrying" >&2
        rm -rf /var/lib/apt/lists/partial/* /var/cache/apt/archives/partial/*
        sleep 10
    done
    return 1
}

# pacman with retries: a mirror sometimes stalls in the middle of a download.
pacman_try() {
    for try in 1 2 3; do
        pacman "$@" && return 0
        echo "pacman failed (try $try), retrying" >&2
        sleep 5
    done
    return 1
}

shopt -s nullglob
files=("$pkgdir"/$pattern)
[ -n "$launcherdir" ] && files+=("$launcherdir"/$pattern)
[ ${#files[@]} -gt 0 ] || { echo "no $pattern in $pkgdir" >&2; exit 1; }

# Only hard dependencies (no recommended/weak packages), so a missing
# Depends shows up here instead of on someone's desktop.
case "$target" in
arch) pacman_try -Syu --noconfirm && pacman_try -U --noconfirm "${files[@]}" ;;
fedora) dnf install -y --setopt=install_weak_deps=False "${files[@]}" ;;
*) apt_install --no-install-recommends "${files[@]}" ;;
esac

# roofce loads these Qt plugins at runtime; no library link pulls them in.
if [ "$PROGRAM" = catberry-roofce ]; then
    plugin() { find /usr/lib /usr/lib64 -path '*qt6/plugins/*' -name "$1" 2>/dev/null | grep -q .; }
    missing=()
    plugin liblayer-shell.so || missing+=("layer-shell (wayland-shell-integration)")
    plugin libqwayland.so || plugin libqwayland-generic.so || missing+=("Wayland platform")
    plugin libffmpegmediaplugin.so || missing+=("FFmpeg media backend")
    if [ ${#missing[@]} -gt 0 ]; then
        echo "Qt plugins missing after install: ${missing[*]}" >&2
        exit 1
    fi
fi

# ac and mtools: their Qt windows need the Wayland plugin, and must open
# and close cleanly (offscreen, in a throwaway config folder).
if [ "$PROGRAM" = catberry-ac ] || [ "$PROGRAM" = catberry-mtools ]; then
    find /usr/lib /usr/lib64 -path '*qt6/plugins/platforms/*' \( -name libqwayland.so -o -name libqwayland-generic.so \) \
        2>/dev/null | grep -q . || { echo "Qt Wayland platform plugin missing after install" >&2; exit 1; }
    XDG_CONFIG_HOME=$(mktemp -d) QT_QPA_PLATFORM=offscreen "$PROGRAM" gui --quit-after 1000 ||
        { echo "$PROGRAM gui did not open and close cleanly" >&2; exit 1; }
fi

# spotifyao: there is no Spotify in the container, so setup must say so and fail.
if [ "$PROGRAM" = catberry-spotifyao ]; then
    for dep in yt-dlp ffmpeg ffprobe catberry; do
        command -v "$dep" >/dev/null || { echo "$dep missing after install" >&2; exit 1; }
    done
    setup=$(HOME=$(mktemp -d) "$PROGRAM" setup 2>&1) && { echo "setup succeeded without Spotify" >&2; exit 1; }
    grep -q "Spotify isn't installed" <<<"$setup" || { echo "setup without Spotify said: $setup" >&2; exit 1; }
fi

if [ "$PROGRAM" = catberry-chablis ]; then
    test -s /usr/share/catberry-chablis/logo.png
    test -s /usr/share/icons/hicolor/scalable/apps/chablis.svg
    test -s /usr/share/applications/chablis.desktop
    sky_list=$(HOME=$(mktemp -d) "$PROGRAM" sky)
    grep -q "vineyard-sunset" <<<"$sky_list"
fi

# olive: its launcher must find its libraries here, and setup must work.
if [ "$PROGRAM" = catberry-olive ]; then
    files=/usr/share/catberry-olive/files
    if ldd "$files/larpcity-launcher" 2>&1 | grep -E 'not found'; then exit 1; fi
    export HOME=$(mktemp -d)
    mkdir -p "$HOME/Larp/bin" && echo old >"$HOME/Larp/bin/larp.exe" && echo "LarpCity v1.4.3" >"$HOME/Larp/BUILD.txt"
    "$PROGRAM" setup "$HOME/Larp"
    [ "$(sha256sum <"$files/bin/larp.exe")" = "$(sha256sum <"$HOME/Larp/bin/larp.exe")" ] ||
        { echo "setup did not put larp.exe in place" >&2; exit 1; }
    test -s "$HOME/Larp/bin/larp.exe.original"
fi

out=$(QT_QPA_PLATFORM=offscreen "$PROGRAM" -v 2>&1)
echo "$out"
grep -q "$VERSION" <<<"$out" || { echo "$PROGRAM -v does not print $VERSION" >&2; exit 1; }
echo "smoke $target: OK"
