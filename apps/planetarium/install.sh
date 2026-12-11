#!/bin/sh
# Lays out Planetarium as an app folder (/apps/planetarium; see docs/apps.md): install.sh DEST
# CC: the board's C compiler (arm-linux-gcc from the Buildroot build), for the drawing (fx/kidfx.c).
# Used by tools/apps/layout.py (the SD card image, deploy, pack).
set -e
[ -n "$1" ] || { echo "usage: $0 DEST" >&2; exit 1; }
SRC=$(cd "$(dirname "$0")" && pwd)
DEST=$1
rm -rf "$DEST"
mkdir -p "$DEST/fx" "$DEST/art"
${CC:-arm-linux-gcc} -O2 -Wall -shared -fPIC -o "$DEST/fx/libplanetfx.so" "$SRC/fx/kidfx.c" -lm
cp "$SRC/planetarium.py" "$SRC/appkit.py" "$SRC/orbits.py" "$SRC/bodies.py" "$SRC/app.json" "$DEST/"
cp "$SRC"/art/index.json "$SRC"/art/*.rgba.gz "$DEST/art/"
cp "$SRC/run" "$DEST/" && chmod 755 "$DEST/run"
[ -f "$SRC/icon.rgb.gz" ] && cp "$SRC/icon.rgb.gz" "$DEST/"
true
