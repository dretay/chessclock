#!/bin/sh
# Lays out Earth from space as an app folder (/apps/earth; see docs/apps.md): install.sh DEST
# CC: the board's C compiler (arm-linux-gcc from the Buildroot build), for the globe's drawing
# (fx/earthfx.c, with fx/kidfx.c).
# Used by tools/apps/layout.py (the SD card image, deploy, pack).
set -e
[ -n "$1" ] || { echo "usage: $0 DEST" >&2; exit 1; }
SRC=$(cd "$(dirname "$0")" && pwd)
DEST=$1
rm -rf "$DEST"
mkdir -p "$DEST/fx"
${CC:-arm-linux-gcc} -O2 -Wall -shared -fPIC -o "$DEST/fx/libearthfx.so" "$SRC/fx/earthfx.c" -lm
cp "$SRC/earth.py" "$SRC/appkit.py" "$SRC/earthdata.py" "$SRC/earth_day.rgb.gz" "$SRC/earth_night.rgb.gz" "$SRC/countries.idx.gz" "$SRC/app.json" "$DEST/"
cp "$SRC/run" "$DEST/" && chmod 755 "$DEST/run"
[ -f "$SRC/icon.rgb.gz" ] && cp "$SRC/icon.rgb.gz" "$DEST/"
true
