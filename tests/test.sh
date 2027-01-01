#!/usr/bin/env bash
# Tests of the catberry-olive command, with a stand-in Larp folder.
set -euo pipefail
cd "$(dirname "$0")/.."
work=$(mktemp -d); trap 'rm -rf -- "$work"' EXIT
export XDG_CONFIG_HOME=$work/config
n=0
ok() { n=$((n + 1)); }
bad() { echo "FAILED: $1" >&2; exit 1; }
refused() { if ./catberry-olive "$@" > "$work/out" 2>&1; then bad "$* was accepted"; fi; ok; }

[[ $(./catberry-olive -v) == "catberry-olive "* ]] || bad version; ok
refused run
grep -q 'catberry olive use' "$work/out" || bad "says what to do"; ok
refused use "$work/none"
mkdir -p "$work/My Games/Larp/bin" "$work/My Games/Larp/sdk"
refused use "$work/My Games"
touch "$work/My Games/Larp/bin/larp.exe" "$work/My Games/Larp/sdk/larp_mod.h"
printf '#!/bin/sh\necho "$PWD|$*"\n' > "$work/My Games/Larp/larpcity-launcher"
chmod +x "$work/My Games/Larp/larpcity-launcher"
./catberry-olive use "$work/My Games" > /dev/null; ok
[[ $(./catberry-olive folder) == "$work/My Games/Larp" ]] || bad folder; ok
[[ $(./catberry-olive run --x "a b") == "$work/My Games/Larp|--x a b" ]] || bad run; ok
rm "$work/My Games/Larp/bin/larp.exe"
refused run
refused nonsense
refused build "$work/none"
OLIVE_SHARE=$work/nothing refused build "$work"
grep -q 'install olive again' "$work/out" || bad "says the build files are missing"; ok
mkdir -p "$work/share" "$work/tools" && printf 'touch "$1/built"; touch "$1/bin/larp.exe"\n' > "$work/share/build.sh"
for t in git cargo cargo-xwin clang lld python3 dxc; do printf '#!/bin/sh\n' > "$work/tools/$t"; chmod +x "$work/tools/$t"; done
export OLIVE_SHARE=$work/share PATH=$work/tools:$PATH
if ./catberry-olive build "$work/My Games/Larp" <<< n > "$work/out" 2>&1; then bad "built without the licence"; fi
[[ ! -e "$work/My Games/Larp/built" ]] || bad "built after No"; ok
./catberry-olive build "$work/My Games/Larp" <<< y > /dev/null; [[ -e "$work/My Games/Larp/built" ]] || bad build; ok
echo "$n checks passed"
