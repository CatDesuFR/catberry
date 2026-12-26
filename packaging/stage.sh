#!/bin/sh
# Build and stage the same files for each Linux package.
set -eu
root=$1
make PREFIX=/usr catberry-chablis
install -Dm755 catberry-chablis "$root/usr/bin/catberry-chablis"
install -Dm644 packaging/chablis.desktop "$root/usr/share/applications/chablis.desktop"
install -Dm644 packaging/chablis.svg "$root/usr/share/icons/hicolor/scalable/apps/chablis.svg"
install -Dm644 README.md "$root/usr/share/doc/catberry-chablis/README.md"
install -d "$root/usr/share/catberry-chablis"
cp -R assets/. "$root/usr/share/catberry-chablis/"
