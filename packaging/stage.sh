#!/bin/sh
# Puts the same files in every Linux package: packaging/stage.sh <root>
set -eu
make install DESTDIR="$1" PREFIX=/usr
