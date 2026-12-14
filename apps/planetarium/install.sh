#!/bin/sh
# Lays out Planetarium as an app folder (/apps/planetarium; see docs/apps.md): install.sh DEST
# CC: the board's C compiler (arm-linux-gcc from the Buildroot build). The app is C (c/planetarium.c, on the kit: kit/),
# one program, with zlib (the pictures, art/); planetarium.py is the reference it was ported from, and what tools/snap.py draws by default.
# Used by tools/apps/layout.py (the SD card image, deploy, pack).
set -e
[ -n "$1" ] || { echo "usage: $0 DEST" >&2; exit 1; }
SRC=$(cd "$(dirname "$0")" && pwd)
KIT=$SRC/../../kit
DEST=$1
rm -rf "$DEST"
mkdir -p "$DEST"
# (the tour's words, from bodies.py: c/bodies_gen.h is kept in the repository, for a build without Python)
if [ "$SRC/bodies.py" -nt "$SRC/c/bodies_gen.h" ] && command -v python3 >/dev/null; then python3 "$SRC/c/make_bodies.py"; fi
${CC:-arm-linux-gcc} -O2 -Wall -Wno-unused-parameter -I"$KIT" -o "$DEST/planetarium" \
    "$SRC/c/planetarium.c" "$SRC/c/main_posix.c" "$SRC/fx/kidfx.c" \
    "$KIT/kit.c" "$KIT/draw.c" "$KIT/text.c" "$KIT/json.c" "$KIT/system.c" "$KIT/port_posix.c" "$KIT/fonts/dejavu.c" -lm -lz
cp "$SRC/app.json" "$DEST/"
mkdir -p "$DEST/art" && cp "$SRC"/art/index.json "$SRC"/art/*.rgba.gz "$DEST/art/"
cp "$SRC/run" "$DEST/" && chmod 755 "$DEST/run"
[ -f "$SRC/icon.rgb.gz" ] && cp "$SRC/icon.rgb.gz" "$DEST/"
true
