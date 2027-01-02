#!/usr/bin/env bash
# Builds catberry-olive-engine.zip: packaging/engine.sh <out dir>
# The source of the engine is LarpCity at a fixed commit with olive.patch. Everything in
# the zip is built from it; the libraries of NVIDIA, AMD, Intel and Microsoft are not in it
# (Olive downloads them from their makers).
#
# Needs git, rustup, cargo-xwin, clang, lld, python3 and dxc ($DXC). cargo-xwin downloads
# Microsoft's headers and libraries: read its licence, then run this with
# XWIN_ACCEPT_LICENSE=1. OLIVE_ONLY_SOURCE=1 stops after the source.
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
source=${OLIVE_SOURCE:-https://git.larpcity.xyz/larpcity/larp}
commit=64c1b7decf1714ea38e218eb5403bf66fe5b07bf
work=${OLIVE_WORK:-${XDG_CACHE_HOME:-$HOME/.cache}/catberry/olive}
version=$(sed -n 's/.*kVersion = "\(.*\)".*/\1/p' "$here/src/version.h")
[[ ${OLIVE_ONLY_SOURCE:-0} == 1 || $# -eq 1 ]] || { echo "usage: packaging/engine.sh <out dir>" >&2; exit 2; }

if [[ ! -d $work/src/.git ]]; then
  mkdir -p "$work"
  git clone --quiet "$source" "$work/src"
fi
cd "$work/src"
git cat-file -e "$commit^{commit}" 2>/dev/null || git fetch --quiet origin "$commit"
git checkout --quiet --detach --force "$commit"
git clean -fdq
git apply "$here/olive.patch"
[[ ${OLIVE_ONLY_SOURCE:-0} == 1 ]] && { echo "The source is in $work/src"; exit 0; }

mkdir -p "$1"; out=$(cd "$1" && pwd)
src=$work/src
cargo_home=${CARGO_HOME:-$HOME/.cargo}; rustup_home=${RUSTUP_HOME:-$HOME/.rustup}
export CARGO_HOME=$cargo_home RUSTUP_HOME=$rustup_home LARP_BUILD="Olive $version" LARP_COMMIT="${commit:0:12}-olive"
# No folder names of this PC in the program, and no Visual C++ runtime beside it.
remap="--remap-path-prefix=$src=olive --remap-path-prefix=$cargo_home=cargo --remap-path-prefix=$rustup_home=rustup"
RUSTFLAGS="-C target-cpu=x86-64-v3 -C target-feature=+crt-static $remap" \
  cargo xwin build --locked --release -p larp --target x86_64-pc-windows-msvc --xwin-arch x86_64

stage=$work/engine
rm -rf "$stage"
mkdir -p "$stage/bin" "$stage/linux" "$stage/sdk" "$stage/docs"
install -m644 target/x86_64-pc-windows-msvc/release/larp.exe "$stage/bin/"
cp -r target/shader-replace "$stage/bin/"
install -m755 linux/{build,common,run,setup}.sh linux/screensaver-inhibit.py "$stage/linux/"
install -m644 linux/config.example.env "$stage/linux/"
install -m644 linux/launch.ini "$stage/linux/launch.example.ini"
cp -r sdk/{README.md,larp_mod.h,larp_mod.hpp,build-mod.sh,template,examples} "$stage/sdk/"
cp docs/environment-variables.md docs/controls.example.ini "$stage/docs/"
cp LICENSE "$stage/LICENSE.txt"
printf '%s\n' "The engine of Olive $version" "" \
  "It is a changed LarpCity 1.4.3, free software under the GNU GPL 3.0 or later (LICENSE.txt)." \
  "Its source is LarpCity commit $commit" "from $source with the changes in olive.patch" \
  "of https://github.com/CatDesuFR/catberry, tag olive-v$version." "" \
  "This is not an official LarpCity release. Report its problems to Olive." > "$stage/SOURCE.txt"
[[ $(find "$stage/bin/shader-replace" -name '*.dxil' | wc -l) -ge 99 ]] || { echo "shaders are missing" >&2; exit 1; }
if grep -rlaF "$HOME" "$stage"; then echo "a file names this PC's home folder" >&2; exit 1; fi

python3 -I - "$stage" "$out/catberry-olive-engine.zip" "$version" <<'PY'
import hashlib, json, os, sys, zipfile
stage, out, version = sys.argv[1:]
files = sorted(os.path.relpath(os.path.join(d, f), stage) for d, _, fs in os.walk(stage) for f in fs)
info = {"format": 1, "version": version, "files": {}}
for f in files:
    data = open(os.path.join(stage, f), "rb").read()
    info["files"][f] = {"size": len(data), "sha256": hashlib.sha256(data).hexdigest()}
with zipfile.ZipFile(out + ".new", "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    def put(name, data, mode):
        i = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
        i.compress_type, i.external_attr = zipfile.ZIP_DEFLATED, (0o100000 | mode) << 16
        i.create_system = 3
        z.writestr(i, data)
    put("engine.json", json.dumps(info, indent=1), 0o644)
    for f in files:
        put(f, open(os.path.join(stage, f), "rb").read(), 0o755 if f.endswith((".sh", ".py")) else 0o644)
os.replace(out + ".new", out)
PY
size=$(stat -c %s "$out/catberry-olive-engine.zip"); sum=$(sha256sum "$out/catberry-olive-engine.zip" | cut -d' ' -f1)
# The launcher only takes this very file.
printf '// Written by packaging/engine.sh.\ninline constexpr const char *kEngineSha256 = "%s";\ninline constexpr unsigned long long kEngineSize = %s;\n' "$sum" "$size" > "$here/src/engine_file.h"
echo "Ready: $out/catberry-olive-engine.zip, $size bytes, $sum"
