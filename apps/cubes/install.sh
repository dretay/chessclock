#!/bin/sh
# Lays out Cube school as an app folder (/apps/cubes; see docs/apps.md): install.sh DEST
# CC: the board's C compiler (arm-linux-gcc from the Buildroot build). The app is C (c/cubes.c and the solvers beside
# it, on the kit: kit/), one program; cubes.py and the Python beside it are the reference it was ported from.
# Used by tools/apps/layout.py (the SD card image, deploy, pack).
set -e
[ -n "$1" ] || { echo "usage: $0 DEST" >&2; exit 1; }
SRC=$(cd "$(dirname "$0")" && pwd)
KIT=$SRC/../../kit
C=$SRC/c
DEST=$1
rm -rf "$DEST"
mkdir -p "$DEST"
${CC:-arm-linux-gcc} -O2 -Wall -Wno-unused-parameter -I"$KIT" -I"$C" -o "$DEST/cubes" \
    "$C/cubes.c" "$C/puz.c" "$C/cube.c" "$C/solve3.c" "$C/big.c" "$C/small.c" "$C/more.c" "$C/methods.c" \
    "$C/tables45.c" "$C/tables_small.c" "$C/tables_more.c" "$C/tables_methods.c" "$C/tables_geom.c" \
    "$C/main_posix.c" "$SRC/fx/cubefx.c" \
    "$KIT/kit.c" "$KIT/draw.c" "$KIT/text.c" "$KIT/json.c" "$KIT/system.c" "$KIT/port_posix.c" "$KIT/fonts/dejavu.c" -lm -lpthread
cp "$SRC/app.json" "$DEST/"
cp "$SRC/run" "$DEST/" && chmod 755 "$DEST/run"
[ -f "$SRC/icon.rgb.gz" ] && cp "$SRC/icon.rgb.gz" "$DEST/"
true
