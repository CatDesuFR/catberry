#!/bin/sh
# Builds catberry-spotifyao and installs its files under the root given, the same files
# the Arch package has. Used by the Fedora and Debian packages:
#   packaging/stage.sh <root>      (run from the top of this branch)
set -eu
root=$1
make catberry-spotifyao
install -Dm755 catberry-spotifyao "$root/usr/bin/catberry-spotifyao"
install -Dm644 README.md "$root/usr/share/doc/catberry-spotifyao/README.md"
