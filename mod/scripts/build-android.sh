#!/bin/sh
# Builds the mod for Android GD 2.2074 (Geode 4.10.2, arm64) next to the main
# build: ../cats-mod-menu-android shares this source and has its own mod.json.
# Needs the SDK at $GEODE_SDK-4 (git worktree of geode-sdk at v4.10.2) with
# its binaries: GEODE_SDK=$GEODE_SDK-4 geode sdk install-binaries -p android64 -v 4.10.2
# Builds in podman (image localhost/cbmm-android from android.Containerfile).
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
out="$here/../cats-mod-menu-android"
sdk="${GEODE_SDK:-$HOME/.local/share/geode-sdk}-4"
cli="$HOME/.local/opt/geode-cli"
cache="$HOME/.cache/cbmm-android"
mkdir -p "$out" "$cache/cpm"
out=$(cd "$out" && pwd)

# Geode 4 fetches the bindings' main branch, which now targets Geode 6: use the
# last commit before Geode 4.10.2 was tagged, and build its codegen here.
bindings_commit=26272233
if [ ! -d "$cache/bindings-4" ]; then
    [ -d "$cache/bindings" ] || git clone -q https://github.com/geode-sdk/bindings "$cache/bindings"
    git -C "$cache/bindings" worktree add -f "$cache/bindings-4" "$bindings_commit"
fi

if ! podman image exists localhost/cbmm-android; then
    [ -f "$cache/ndk.zip" ] || curl -fL -C - --retry 5 -o "$cache/ndk.zip" \
        https://dl.google.com/android/repository/android-ndk-r28c-linux.zip
    cp "$here/scripts/android.Containerfile" "$cache/Containerfile"
    podman build -t localhost/cbmm-android -f "$cache/Containerfile" "$cache"
fi

for f in src resources CMakeLists.txt about.md changelog.md README.md; do ln -sfn "../cats-mod-menu/$f" "$out/$f"; done
sed 's/"geode": "[^"]*"/"geode": "4.10.2"/; s/"win": "2.2091"/"android": "2.2074"/' "$here/mod.json" > "$out/mod.json"

# The geode CLI only runs when mounted outside the home folder in podman.
podman run --rm -v "$here:$here" -v "$out:$out" -v "$sdk:$sdk" -v "$cache/bindings-4:/bindings" \
    -v "$cli:/geodecli:ro" -v "$cache/cpm:/cpm" \
    -e GEODE_SDK="$sdk" -e GEODE_BINDINGS_REPO_PATH=/bindings -e CPM_SOURCE_CACHE=/cpm \
    -e CMAKE_GENERATOR=Ninja -e CC=clang -e CXX=clang++ -w "$out" localhost/cbmm-android sh -eu -c "
    if [ ! -f build-android/CMakeCache.txt ]; then
        cmake -S . -B build-android -DCMAKE_BUILD_TYPE=Release -DSKIP_BUILDING_CODEGEN=OFF \\
            -DCMAKE_SHARED_LINKER_FLAGS=-Wl,--strip-debug \
            -DCMAKE_TOOLCHAIN_FILE=/opt/ndk/build/cmake/android.toolchain.cmake \
            -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-23 -DANDROID_STL=c++_shared \
            -DGEODE_DONT_INSTALL_MODS=ON -DCMM_NO_DEBUG=ON -DGEODE_CLI=/geodecli/geode
    fi
    cmake --build build-android -j\$(nproc)"
echo "Built $out/build-android/catdesu.cats-mod-menu.geode (Android GD 2.2074)"
