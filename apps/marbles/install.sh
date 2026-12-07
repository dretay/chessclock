#!/bin/sh
# Lays out Marble run as an app folder (/apps/marbles; see docs/apps.md): install.sh DEST
# CC: the board's C compiler (arm-linux-gcc from the Buildroot build), for the marbles' physics and drawing
# (fx/marblefx.c, with fx/kidfx.c).
# Used by tools/apps/layout.py (the SD card image, deploy, pack).
set -e
[ -n "$1" ] || { echo "usage: $0 DEST" >&2; exit 1; }
SRC=$(cd "$(dirname "$0")" && pwd)
DEST=$1
rm -rf "$DEST"
mkdir -p "$DEST/fx"
${CC:-arm-linux-gcc} -O2 -Wall -shared -fPIC -o "$DEST/fx/libmarblefx.so" "$SRC/fx/marblefx.c" -lm
cp "$SRC/marbles.py" "$SRC/appkit.py" "$SRC/app.json" "$DEST/"
cp "$SRC/run" "$DEST/" && chmod 755 "$DEST/run"
[ -f "$SRC/icon.rgb.gz" ] && cp "$SRC/icon.rgb.gz" "$DEST/"
true
