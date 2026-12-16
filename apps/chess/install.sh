#!/bin/sh
# Lays out the chess clock as an app folder (see docs/apps.md): install.sh DEST
# CC: the board's C compiler (arm-linux-gcc from the Buildroot build). The clock is C (c/chess.c, on the kit: kit/),
# one program; fbclock.py is the reference it was ported from (and what makes the boot splash: --make-splash).
# Used by tools/apps/layout.py (the SD card image, deploy, pack).
set -e
[ -n "$1" ] || { echo "usage: $0 DEST" >&2; exit 1; }
SRC=$(cd "$(dirname "$0")" && pwd)
KIT=$SRC/../../kit
DEST=$1
rm -rf "$DEST"
mkdir -p "$DEST/splash"
${CC:-arm-linux-gcc} -DCHESS_ART=\""$SRC/c/chess.bin"\" -O2 -Wall -Wno-unused-parameter -I"$KIT" -o "$DEST/chess" \
    "$SRC/c/chess.c" "$SRC/c/games.c" "$SRC/c/main_posix.c" "$SRC/fx/chessfx.c" \
    "$KIT/kit.c" "$KIT/draw.c" "$KIT/text.c" "$KIT/json.c" "$KIT/system.c" "$KIT/port_posix.c" "$KIT/fonts/dejavu.c" -lm
cp "$SRC/games.pgn" "$SRC/fbclock.conf" "$SRC/app.json" "$SRC/icon.rgb.gz" "$DEST/"
cp "$SRC/run" "$SRC/splash.sh" "$DEST/" && chmod 755 "$DEST/run" "$DEST/splash.sh"
cp "$SRC"/splash/*.raw.gz "$DEST/splash/"
