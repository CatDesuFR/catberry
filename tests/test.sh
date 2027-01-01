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
refused folder
grep -q 'catberry olive setup' "$work/out" || bad "says what to do"; ok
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
# setup: the ready-made programs go into a LarpCity 1.4.3 folder
larp="$work/Ünï Games/Larp"; files=$work/share/files
mkdir -p "$larp/bin" "$larp/linux" "$files/bin" "$files/sdk" "$files/linux"
echo old > "$larp/bin/larp.exe"; echo old > "$larp/larpcity-launcher"; echo mine > "$larp/options.ini"
echo new > "$files/bin/larp.exe"; touch "$files/sdk/larp_mod.h" "$files/linux/run.sh"
printf '#!/bin/sh\necho opened\n' > "$files/larpcity-launcher"; chmod +x "$files/larpcity-launcher"
OLIVE_SHARE=$work/nothing refused run
OLIVE_SHARE=$work/nothing refused setup "$larp"
grep -q 'install it again' "$work/out" || bad "says the files are missing"; ok
export OLIVE_SHARE=$work/share
# Without a folder, and for a zip, the launcher of the package does the work.
printf '#!/bin/sh\necho "$OLIVE_ASK_LARP|${OLIVE_COMMAND##*/}|$*"\n' > "$files/larpcity-launcher"
touch "$work/a b.zip"
XDG_CONFIG_HOME=$work/new bash -c '[[ $(./catberry-olive run --x) == "1|catberry-olive|--x" ]]' || bad "run asks for LarpCity"; ok
[[ $(./catberry-olive setup) == "|catberry-olive|--add-larp" ]] || bad "setup looks for LarpCity"; ok
[[ $(./catberry-olive setup "$work/a b.zip" /to) == "|catberry-olive|--add-larp $work/a b.zip /to" ]] || bad "setup with a zip"; ok
[[ $(./catberry-olive needs install) == "|catberry-olive|--needs install" ]] || bad needs; ok
refused setup "$work/none.zip"
printf '#!/bin/sh\necho opened\n' > "$files/larpcity-launcher"
refused setup "$larp"
grep -q '1.4.3' "$work/out" && [[ $(cat "$larp/bin/larp.exe") == old ]] || bad "another LarpCity was changed"; ok
echo 'LarpCity v1.4.3' > "$larp/BUILD.txt"
for again in 1 2; do ./catberry-olive setup "$work/Ünï Games" > /dev/null || bad "setup $again"; done; ok
[[ $(cat "$larp/bin/larp.exe") == new && $(cat "$larp/bin/larp.exe.original") == old && $(cat "$larp/larpcity-launcher.original") == old ]] || bad "programs and their originals"; ok
[[ $(cat "$larp/options.ini") == mine && -f $larp/linux/run.sh && -z $(find "$larp" -name '*.new') ]] || bad "other files"; ok
[[ $(./catberry-olive run) == opened && $(./catberry-olive folder) == "$larp" ]] || bad "opens after setup"; ok
unset OLIVE_SHARE; touch "$work/My Games/Larp/bin/larp.exe"
refused build "$work/none"
OLIVE_SHARE=$work/nothing refused build "$work/My Games"
grep -q 'install olive again' "$work/out" || bad "says the build files are missing"; ok
mkdir -p "$work/share" "$work/tools" && printf 'touch "$1/built"; touch "$1/bin/larp.exe"\n' > "$work/share/build.sh"
for t in git cargo cargo-xwin clang lld python3 dxc; do printf '#!/bin/sh\n' > "$work/tools/$t"; chmod +x "$work/tools/$t"; done
export OLIVE_SHARE=$work/share PATH=$work/tools:$PATH
if ./catberry-olive build "$work/My Games/Larp" <<< n > "$work/out" 2>&1; then bad "built without the licence"; fi
[[ ! -e "$work/My Games/Larp/built" ]] || bad "built after No"; ok
./catberry-olive build "$work/My Games/Larp" <<< y > /dev/null; [[ -e "$work/My Games/Larp/built" ]] || bad build; ok
echo "$n checks passed"
