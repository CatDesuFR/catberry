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
[ "$tool" != roofce ] && [ "$tool" != vskm ] && [ "$tool" != chablis ] && [ "$tool" != olive ] && targets+=(windows)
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

for target in "${targets[@]}"; do
    echo "== build $target"
    src="$work/src-$target"
    # Files the Arch build's container user made belong to a sub-UID here.
    rm -rf "$src" 2>/dev/null || podman unshare rm -rf "$src"
    mkdir -p "$src" "$work/out-$target"
    git archive "$sha" | tar -x -C "$src"
    podman run --rm -v "$src:/src:Z" -v "$ci:/ci:ro,Z" -v "$work/out-$target:/out:Z" -w /src \
        -e TOOL="$tool" -e PROGRAM="$program" -e VERSION="$version" -e REL="$rel" "${keyenv[@]}" \
        "$(image_of "$target")" bash "/ci/$build" "$target" /out >"$work/logs/build-$target.log" 2>&1 ||
        { echo "build $target failed; see $work/logs/build-$target.log" >&2; tail -20 "$work/logs/build-$target.log" >&2; exit 1; }
done

for target in "${targets[@]}"; do
    [ "$target" = windows ] && continue
    echo "== smoke $target"
    mounts=(-v "$work/out-$target:/pkg:ro,Z" -v "$ci:/ci:ro,Z")
    [ -n "$launcher" ] && mounts+=(-v "$work/launcher:/launcher:ro,Z")
    podman run --rm "${mounts[@]}" -e PROGRAM="$program" -e VERSION="$version" \
        "$(image_of "$target")" bash /ci/smoke.sh "$target" /pkg $launcher >"$work/logs/smoke-$target.log" 2>&1 ||
        { echo "smoke $target failed; see $work/logs/smoke-$target.log" >&2; tail -20 "$work/logs/smoke-$target.log" >&2; exit 1; }
    tail -1 "$work/logs/smoke-$target.log"
done

for target in "${targets[@]}"; do cp "$work/out-$target"/* "$work/files/"; done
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
