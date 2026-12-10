#!/bin/sh
# Lays out Origami as an app folder (/apps/origami; see docs/apps.md): install.sh DEST
# CC: the board's C compiler (arm-linux-gcc from the Buildroot build), for the paper's drawing.
# Used by tools/apps/layout.py (the SD card image, deploy, pack).
set -e
[ -n "$1" ] || { echo "usage: $0 DEST" >&2; exit 1; }
SRC=$(cd "$(dirname "$0")" && pwd)
DEST=$1
rm -rf "$DEST"
mkdir -p "$DEST/fx"
${CC:-arm-linux-gcc} -O2 -Wall -shared -fPIC -o "$DEST/fx/liborigamifx.so" "$SRC/fx/origamifx.c" -lm
cp "$SRC/origami.py" "$SRC/appkit.py" "$SRC/paper.py" "$SRC/models.py" "$SRC/catalog.py" "$SRC/app.json" "$DEST/"
cp "$SRC/run" "$DEST/" && chmod 755 "$DEST/run"
[ -f "$SRC/icon.rgb.gz" ] && cp "$SRC/icon.rgb.gz" "$DEST/"
true
