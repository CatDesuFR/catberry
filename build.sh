#!/usr/bin/env bash
# Builds Olive: build.sh <Larp folder of LarpCity 1.4.3 for Linux>
# Takes the source of LarpCity, adds olive.patch, and puts larp.exe, the launcher and the
# SDK into that folder. Your settings, mods and saves there are kept.
#
# Needs git, rustup, cargo-xwin, clang, lld, python3 and dxc (LarpCity's docs/linux.md
# says where to get them). cargo-xwin downloads Microsoft's headers and libraries: read
# its licence, then run this with XWIN_ACCEPT_LICENSE=1.
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
source=${OLIVE_SOURCE:-https://git.larpcity.xyz/larpcity/larp}
commit=64c1b7decf1714ea38e218eb5403bf66fe5b07bf
work=${OLIVE_WORK:-${XDG_CACHE_HOME:-$HOME/.cache}/catberry/olive}

[[ ${OLIVE_ONLY_SOURCE:-0} == 1 || ( $# -eq 1 && -f $1/bin/larp.exe && -d $1/linux ) ]] || { echo "usage: build.sh <Larp folder of LarpCity 1.4.3 for Linux>" >&2; exit 2; }
larp=$(cd "${1:-.}" && pwd)
if [[ ! -d $work/src/.git ]]; then
  mkdir -p "$work"
  git clone --quiet "$source" "$work/src"
fi
cd "$work/src"
git cat-file -e "$commit^{commit}" 2>/dev/null || git fetch --quiet origin "$commit"
git checkout --quiet --detach --force "$commit"
git clean -fdq
git apply "$here/olive.patch"
if [[ ${OLIVE_ONLY_SOURCE:-0} == 1 ]]; then echo "The source is in $work/src"; exit 0; fi

export LARP_BUILD="Olive (v1.4.3)" LARP_COMMIT="${commit:0:12}-olive"
(cd apps/launcher && cargo build --release --locked)
RUSTFLAGS="-C target-cpu=x86-64-v3" cargo xwin build --locked --release -p larp --target x86_64-pc-windows-msvc --xwin-arch x86_64
for f in bin/larp.exe larpcity-launcher; do [[ -e $larp/$f.original ]] || cp -p "$larp/$f" "$larp/$f.original"; done
install -m644 target/x86_64-pc-windows-msvc/release/larp.exe "$larp/bin/larp.exe"
install -m755 apps/launcher/target/release/larpcity-launcher "$larp/larpcity-launcher"
install -m755 linux/*.sh "$larp/linux/"
mkdir -p "$larp/sdk"
cp -r sdk/{README.md,THEMES.md,larp_mod.h,larp_mod.hpp,build-mod.sh,template,examples} "$larp/sdk/"
echo "Done. Now: catberry olive use \"$larp\""
