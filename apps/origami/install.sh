#!/bin/sh
# Lays out Origami as an app folder (/apps/origami; see docs/apps.md): install.sh DEST
# CC: the board's C compiler (arm-linux-gcc from the Buildroot build). The app is C (c/origami.c, on the kit: kit/),
# one program; origami.py is the reference it was ported from, and what tools/snap.py draws by default.
# Used by tools/apps/layout.py (the SD card image, deploy, pack).
set -e
[ -n "$1" ] || { echo "usage: $0 DEST" >&2; exit 1; }
SRC=$(cd "$(dirname "$0")" && pwd)
KIT=$SRC/../../kit
DEST=$1
rm -rf "$DEST"
mkdir -p "$DEST"
${CC:-arm-linux-gcc} -DORIGAMI_ART=\""$SRC/fx/desk.bin"\" -O2 -Wall -Wno-unused-parameter -I"$KIT" -o "$DEST/origami" \
    "$SRC/c/origami.c" "$SRC/c/models.c" "$SRC/c/main_posix.c" "$SRC/fx/origamifx.c" \
    "$KIT/kit.c" "$KIT/draw.c" "$KIT/text.c" "$KIT/json.c" "$KIT/system.c" "$KIT/port_posix.c" "$KIT/fonts/dejavu.c" -lm
cp "$SRC/app.json" "$DEST/"
cp "$SRC/run" "$DEST/" && chmod 755 "$DEST/run"
[ -f "$SRC/icon.rgb.gz" ] && cp "$SRC/icon.rgb.gz" "$DEST/"
true
