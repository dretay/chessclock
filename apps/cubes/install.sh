#!/bin/sh
# Lays out Cube school as an app folder (/apps/cubes; see docs/apps.md): install.sh DEST
# CC: the board's C compiler (arm-linux-gcc from the Buildroot build), for the puzzle's drawing.
# Used by tools/apps/layout.py (the SD card image, deploy, pack).
set -e
[ -n "$1" ] || { echo "usage: $0 DEST" >&2; exit 1; }
SRC=$(cd "$(dirname "$0")" && pwd)
DEST=$1
rm -rf "$DEST"
mkdir -p "$DEST/fx"
${CC:-arm-linux-gcc} -O2 -Wall -shared -fPIC -o "$DEST/fx/libcubefx.so" "$SRC/fx/cubefx.c" -lm
cp "$SRC/cubes.py" "$SRC/puzzle.py" "$SRC/solve2.py" "$SRC/solve3.py" "$SRC/solve4.py" "$SRC/tables4.py" "$SRC/solve5.py" "$SRC/tables5.py" "$SRC/pyraminx.py" "$SRC/tablesp.py" "$SRC/skewb.py" "$SRC/tabless.py" "$SRC/megaminx.py" "$SRC/megaminx_data.py" "$SRC/fto.py" "$SRC/fto_data.py" "$SRC/square1.py" "$SRC/square1_tables.py" "$SRC/cfop.py" "$SRC/cfop_tables.py" "$SRC/cfop_cross.bin" "$SRC/roux.py" "$SRC/roux_tables.py" "$SRC/roux.bin" "$SRC/ortega.py" "$SRC/ortega_tables.py" "$SRC/yau.py" "$SRC/yau_cross.bin" "$SRC/app.json" "$DEST/"
cp "$SRC/run" "$DEST/" && chmod 755 "$DEST/run"
[ -f "$SRC/icon.rgb.gz" ] && cp "$SRC/icon.rgb.gz" "$DEST/"
true
