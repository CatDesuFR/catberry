#!/bin/bash
# Builds, tests and publishes one version of one catberry tool as a GitHub
# Release, using podman containers on this PC. Same steps as
# .github/workflows/release.yml (which needs GitHub Actions):
#   ci/release-local.sh <catberry|ac|mtools|roofce|chablis|olive|cbmm|vskm|scan|spotifyao|android|ac-android|mtools-android> [--no-publish]
# REF=<git ref> builds that ref instead of origin/<branch> (trial builds of
# unpushed work; use with --no-publish).
# scan signs its reports with a key kept out of the source code, in
# ~/.config/catberry/scan-key (64 hex digits; made on the first release).
# The version comes from the tool branch's packaging/arch/PKGBUILD (as on
# GitHub). A version that is already released is never rebuilt or overwritten.
# android (the Android app, branch android) takes its version from VERSION and
# ships catberry-android.apk, signed with ~/.config/catberry/android-key.jks.
set -euo pipefail
tool=${1:?usage: ci/release-local.sh <catberry|ac|mtools|roofce|chablis|olive|cbmm|vskm|scan|spotifyao|android|ac-android|mtools-android> [--no-publish]}
publish=yes
[ "${2:-}" = --no-publish ] && publish=no

case "$tool" in
catberry) branch=main program=catberry ;;
ac) branch=ac program=catberry-ac ;;
mtools) branch=mtools program=catberry-mtools ;;
roofce) branch=roof-carton-engine program=catberry-roofce ;;
chablis) branch=chablis program=catberry-chablis ;;
olive) branch=olive program=catberry-olive ;;
cbmm) branch=cbmm program=catberry-cbmm ;;
vskm) branch=vskm program=catberry-vskm ;;
scan) branch=scan program=catberry-scan ;;
spotifyao) branch=spotifyao program=catberry-spotifyao ;;
android) branch=android program=catberry-android ;;
ac-android|mtools-android) branch=android program=catberry-${tool%-android} ;;
*) echo "unknown tool $tool" >&2; exit 2 ;;
esac

repo=CatDesuFR/catberry
ci=$(cd "$(dirname "$0")" && pwd)
source "$ci/lib.sh"
if [ -n "${REF:-}" ]; then
    [ "$publish" = no ] || { echo "REF= is for trial builds: add --no-publish" >&2; exit 2; }
    sha=$(git rev-parse "$REF^{commit}")
else
    git fetch -q origin "$branch"
    sha=$(git rev-parse "origin/$branch")
fi
# The Android apps (branch android): one signed APK each, no distro packages.
# android = the catberry app (VERSION); ac-android / mtools-android = the ac and
# mtools apps (ac/VERSION, mtools/VERSION), installed and updated by the app.
case "$tool" in android|ac-android|mtools-android)
    case "$tool" in
        android) module=app vfile=VERSION apk=catberry-android.apk title="catberry for Android" ;;
        *) module=${tool%-android} vfile=$module/VERSION apk=catberry-$module.apk title="$module for Android" ;;
    esac
    version=$(git show "$sha:$vfile" | tr -d '[:space:]')
    tag="$tool-v$version"
    [ -n "$version" ] || { echo "no $vfile on branch android" >&2; exit 1; }
    if gh release view "$tag" -R "$repo" >/dev/null 2>&1; then echo "$tag is already released" >&2; exit 1; fi
    echo "== $tool $version from $branch ($sha)"
    work=${WORK:-$(mktemp -d "${TMPDIR:-/tmp}/catberry-release.XXXXXX")}
    mkdir -p "$work/files" "$work/src"
    git archive "$sha" | tar -x -C "$work/src"
    (cd "$work/src" && ci/build-apk.sh release "$module")
    cp "$work/src/out/$apk" "$work/files/"
    podman run --rm -v "$work/files:/f:ro" localhost/catberry-apk apksigner verify "/f/$apk"
    (cd "$work/files" && sha256sum -- * >SHA256SUMS && cat SHA256SUMS)
    if [ "$publish" = no ]; then echo "== not published (--no-publish); files in $work/files"; exit 0; fi
    echo "== publish $tag"
    (cd "$work/files" && gh release create "$tag" -R "$repo" --target "$sha" \
        --title "$title $version" --notes "$title $version" --latest=false -- *)
    exit 0
esac
pkgbuild=$(git show "$sha:packaging/arch/PKGBUILD")
version=$(sed -n 's/^pkgver=//p' <<<"$pkgbuild")
rel=$(sed -n 's/^pkgrel=//p' <<<"$pkgbuild")
tag="$tool-v$version"
[ -n "$version" ] && [ -n "$rel" ] || { echo "no pkgver/pkgrel in the PKGBUILD" >&2; exit 1; }
if gh release view "$tag" -R "$repo" >/dev/null 2>&1; then
    echo "$tag is already released" >&2
    exit 1
fi
# A tag without a release (versions tagged before releases existed): the
# release goes on that tag, built from the branch as it is now (only it has
# the packaging files), as long as the program itself has not changed.
existing_tag=no
if [ -n "$(git ls-remote --tags origin "refs/tags/$tag")" ]; then
    git fetch -q origin "refs/tags/$tag:refs/tags/$tag"
    if program_changed "$tag" "$sha"; then
        echo "$tag exists and the program changed since then: raise pkgver in packaging/arch/PKGBUILD" >&2
        exit 1
    fi
    existing_tag=yes
fi
echo "== $tool $version-$rel from $branch ($sha)"

work=${WORK:-$(mktemp -d "${TMPDIR:-/tmp}/catberry-release.XXXXXX")}
mkdir -p "$work/files" "$work/logs"
echo "== working in $work"

# The tools are tested with the launcher installed: its newest release.
launcher=""
if [ "$tool" = ac ] || [ "$tool" = mtools ] || [ "$tool" = cbmm ] || [ "$tool" = vskm ] || [ "$tool" = spotifyao ] || [ "$tool" = olive ]; then
    ltag=$(gh release list -R "$repo" --limit 200 --json tagName -q '.[].tagName' | grep '^catberry-v' | sort -V | tail -1 || true)
    [ -n "$ltag" ] || { echo "no catberry-v* release yet: publish catberry first" >&2; exit 1; }
    mkdir -p "$work/launcher"
    gh release download "$ltag" -R "$repo" -D "$work/launcher" --clobber -p '*.pkg.tar.zst' -p '*.rpm' -p '*.deb'
    launcher=/launcher
fi

image_of() {
    case "$1" in
    arch) echo docker.io/library/archlinux:latest ;;
    fedora) echo registry.fedoraproject.org/fedora:latest ;;
    debian13) echo docker.io/library/debian:13 ;;
    ubuntu26.04) echo docker.io/library/ubuntu:26.04 ;;
    # localhost/cb-mingw: Ubuntu 26.04 with MinGW already installed, used when
    # present (the Ubuntu archive has served a broken mingw package).
    windows) if podman image exists localhost/cb-mingw; then echo localhost/cb-mingw; else echo docker.io/library/ubuntu:26.04; fi ;;
    esac
}

targets=(arch fedora debian13 ubuntu26.04)
[ "$tool" != roofce ] && [ "$tool" != vskm ] && [ "$tool" != chablis ] && targets+=(windows)
build=build.sh
[ "$tool" = chablis ] && build=build-chablis.sh
[ "$tool" = scan ] && targets=(windows) # Windows only

# The scan signing key: given to the Windows build only, never printed.
keyenv=()
if [ "$tool" = scan ]; then
    keyfile=${XDG_CONFIG_HOME:-$HOME/.config}/catberry/scan-key
    if [ ! -s "$keyfile" ]; then
        mkdir -p "$(dirname "$keyfile")"
        (umask 077 && od -An -tx1 -N32 /dev/urandom | tr -d ' \n' >"$keyfile")
        echo "== made a new scan signing key in $keyfile (back it up: reports signed with it need it to verify)"
    fi
    export SCAN_KEY=$(cat "$keyfile")
    keyenv=(-e SCAN_KEY)
fi

# Olive's engine is an asset of its own: packaging/engine.sh of its branch makes it,
# and the launcher installs only the one whose checksum is in src/engine_file.h.
olive_engine=${OLIVE_ENGINE:-${XDG_CACHE_HOME:-$HOME/.cache}/catberry/olive/catberry-olive-engine.zip}
if [ "$tool" = olive ]; then
    sum=$(sha256sum "$olive_engine" 2>/dev/null | cut -d' ' -f1 || true)
    header=$(git show "$sha:src/engine_file.h")
    launcher_version=$(git show "$sha:src/version.h")
    if [ -z "$sum" ] || ! grep -q "$sum" <<<"$header" || ! grep -qF "\"$version\"" <<<"$launcher_version"; then
        echo "$olive_engine is not the engine in src/engine_file.h for olive $version: run packaging/engine.sh on branch olive" >&2
        exit 1
    fi
fi

# Arch: this PC's mirrors, the fastest first. One slow mirror can hold up a release for half an hour.
mirrors=()
mirrorlist=${ARCH_MIRRORLIST:-/etc/pacman.d/mirrorlist}
if [ -r "$mirrorlist" ]; then
    sed -n 's/^Server *= *//p' "$mirrorlist" | head -8 | xargs -P 8 -I{} sh -c '
        url=$(printf %s "$1" | sed "s/\$repo/extra/; s/\$arch/x86_64/")
        echo "$(curl -sf -m 6 -o /dev/null -w "%{speed_download}" "$url/extra.db" || echo 0) $1"' _ {} |
        sort -rn | sed -n 's/^[1-9][0-9.]* /Server = /p' >"$work/mirrorlist"
    [ -s "$work/mirrorlist" ] && mirrors=(-v "$work/mirrorlist:/etc/pacman.d/mirrorlist:ro,z")
fi

build_target() {
    local target=$1 src="$work/src-$1" extra=()
    [ "$target" = arch ] && extra=("${mirrors[@]}")
    # Files the Arch build's container user made belong to a sub-UID here.
    rm -rf "$src" 2>/dev/null || podman unshare rm -rf "$src"
    mkdir -p "$src" "$work/out-$target"
    git archive "$sha" | tar -x -C "$src"
    podman run --rm "${extra[@]}" -v "$src:/src:Z" -v "$ci:/ci:ro,z" -v "$work/out-$target:/out:Z" -w /src \
        -e TOOL="$tool" -e PROGRAM="$program" -e VERSION="$version" -e REL="$rel" "${keyenv[@]}" \
        "$(image_of "$target")" bash "/ci/$build" "$target" /out >"$work/logs/build-$target.log" 2>&1
}

smoke_target() {
    local target=$1 mounts=(-v "$work/out-$1:/pkg:ro,z" -v "$ci:/ci:ro,z")
    [ "$target" = arch ] && mounts+=("${mirrors[@]}")
    [ -n "$launcher" ] && mounts+=(-v "$work/launcher:/launcher:ro,z")
    podman run --rm "${mounts[@]}" -e PROGRAM="$program" -e VERSION="$version" \
        "$(image_of "$target")" bash /ci/smoke.sh "$target" /pkg $launcher >"$work/logs/smoke-$target.log" 2>&1
}

# Runs one step for the given targets at the same time; stops here if any fails.
together() {
    local step=$1 target failed=no
    shift
    local -A pids=()
    for target in "$@"; do
        echo "== $step $target"
        "${step}_target" "$target" &
        pids[$target]=$!
    done
    for target in "$@"; do
        wait "${pids[$target]}" && { echo "$step $target: OK"; continue; }
        echo "$step $target failed; see $work/logs/$step-$target.log" >&2
        tail -20 "$work/logs/$step-$target.log" >&2
        failed=yes
    done
    [ "$failed" = no ] || exit 1
}

together build "${targets[@]}"
linux_targets=()
for target in "${targets[@]}"; do [ "$target" = windows ] || linux_targets+=("$target"); done
[ ${#linux_targets[@]} -eq 0 ] || together smoke "${linux_targets[@]}"

for target in "${targets[@]}"; do cp "$work/out-$target"/* "$work/files/"; done
if [ "$tool" = olive ]; then cp "$olive_engine" "$work/files/catberry-olive-engine.zip"; fi
# cbmm: the Android mod (GD 2.2074) as its own asset, for the Android app.
if [ "$tool" = cbmm ] && git cat-file -e "$sha:geode/android/catdesu.cats-mod-menu.geode" 2>/dev/null; then
    git show "$sha:geode/android/catdesu.cats-mod-menu.geode" >"$work/files/catdesu.cats-mod-menu-android.geode"
fi
(cd "$work/files" && sha256sum -- * >SHA256SUMS && cat SHA256SUMS)

if [ "$publish" = no ]; then
    echo "== not published (--no-publish); files in $work/files"
    exit 0
fi
echo "== publish $tag"
if [ "$existing_tag" = yes ]; then target=(--verify-tag); else target=(--target "$sha"); fi
(cd "$work/files" && gh release create "$tag" -R "$repo" "${target[@]}" \
    --title "$tool $version" --notes "$program $version" --latest=false -- *)
