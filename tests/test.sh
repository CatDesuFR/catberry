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
echo "$n checks passed"
