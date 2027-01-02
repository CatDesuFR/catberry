#!/usr/bin/env bash
# Tests everything but the window: the parts, downloads from a server on this PC, and the
# command with a stand-in engine. WINE=wine tests/test.sh windows tests the Windows build.
set -euo pipefail
cd "$(dirname "$0")/.."
work=$(mktemp -d); server=
trap '[[ -z $server ]] || kill "$server" 2>/dev/null; rm -rf -- "$work"' EXIT
mkdir -p "$work/core/www"
head -c 3000000 /dev/urandom > "$work/core/www/big.bin"
python3 tests/server.py "$work/core/www" > "$work/port" & server=$!
for _ in {1..50}; do [[ -s $work/port ]] && break; sleep 0.1; done
export OLIVE_TEST_URL=http://127.0.0.1:$(cat "$work/port") OLIVE_ASSETS=$PWD/assets
if [[ ${1:-} == windows ]]; then ${WINE:-wine} build/windows/core_test.exe "$work/core"; exit; fi
./build/core_test "$work/core"
unset OLIVE_TEST_URL

export HOME=$work/home XDG_CONFIG_HOME=$work/config XDG_DATA_HOME=$work/data
mkdir -p "$HOME"
n=0
ok() { n=$((n + 1)); }
bad() { echo "FAILED: $1" >&2; cat "$work/out" >&2 || true; exit 1; }
refused() { if ./catberry-olive "$@" > "$work/out" 2>&1; then bad "$* was accepted"; fi; ok; }
[[ $(./catberry-olive -v) == "catberry-olive $(sed -n 's/^pkgver=//p' packaging/arch/PKGBUILD)" ]] || bad version; ok
[[ $(./catberry-olive folder) == "$XDG_DATA_HOME/catberry/olive/engine" ]] || bad folder; ok
refused nonsense
refused play; grep -q 'catberry olive install' "$work/out" || bad "says what to do"; ok
refused use "$work/none"
mkdir "$work/other" && touch "$work/other/x"
refused use "$work/other"
# A folder of Olive 0.3: it is found, and started only when it is up to date.
larp="$work/Ünï Games/Larp"
mkdir -p "$larp/bin" "$larp/linux" "$work/My Game"
echo old > "$larp/bin/larp.exe"; touch "$work/My Game/game_scarlett_master.exe"
./catberry-olive use "$work/Ünï Games" > "$work/out"; grep -q update "$work/out" || bad "asks for the update"; ok
[[ $(./catberry-olive folder) == "$larp" ]] || bad "use"; ok
refused game "$work/other"
(cd "$work" && "$OLDPWD/catberry-olive" game "My Game" > "$work/out"); grep -qF "$work/My Game" "$work/out" || bad game; ok
refused play
printf '{"version":"%s","files":{}}' "$(sed -n 's/^pkgver=//p' packaging/arch/PKGBUILD)" > "$larp/engine.json"
printf '#!/bin/sh\necho "$*" > "$HOME/started"\n' > "$larp/linux/run.sh"
./catberry-olive play > "$work/out" || bad play; ok
[[ $(cat "$HOME/started") == "--no-tail $work/My Game/game_scarlett_master.exe -- --console series-x" ]] || bad "the start line"; ok
printf '#!/bin/sh\necho "Error: no card"; exit 4\n' > "$larp/linux/run.sh"
refused play; grep -q 'no card' "$work/out" || bad "says why it ended"; ok
printf '#!/bin/sh\necho "  umu-run: /usr/bin/umu-run"; echo "  proton: /p"; echo "  prefix init: yes"\n' > "$larp/linux/setup.sh"
./catberry-olive needs > "$work/out" || bad needs; ok
mkdir -p "$work/mod/files" && echo '{"format":1,"id":"a.b","name":"B","version":"1"}' > "$work/mod/mod.json" && touch "$work/mod/files/x"
./catberry-olive pack "$work/mod" "$work/b.larpmod" > "$work/out" && [[ -s $work/b.larpmod ]] || bad pack; ok
refused pack "$work/other" "$work/c.larpmod"
[[ -z $(./catberry-olive slots) ]] || bad slots; ok
echo "$n checks of the command passed"
