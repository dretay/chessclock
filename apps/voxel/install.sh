#!/bin/sh
# Lays out Voxel builds as an app folder (/apps/voxel; see docs/apps.md): install.sh DEST
# CC: the board's C compiler (arm-linux-gcc from the Buildroot build). The app is C (c/voxel.c, on the kit: kit/),
# one program; voxel.py is the reference it was ported from, and what tools/snap.py draws by default.
# Used by tools/apps/layout.py (the SD card image, deploy, pack).
set -e
[ -n "$1" ] || { echo "usage: $0 DEST" >&2; exit 1; }
SRC=$(cd "$(dirname "$0")" && pwd)
KIT=$SRC/../../kit
DEST=$1
rm -rf "$DEST"
mkdir -p "$DEST"
# (the build plans, from projects.py: c/projects_gen.h is kept in the repository, for a build without Python)
if [ "$SRC/projects.py" -nt "$SRC/c/projects_gen.h" ] && command -v python3 >/dev/null; then python3 "$SRC/c/make_projects.py"; fi
${CC:-arm-linux-gcc} -DVOXEL_ART=\""$SRC/fx/bench.bin"\" -O2 -Wall -Wno-unused-parameter -I"$KIT" -o "$DEST/voxel" \
    "$SRC/c/voxel.c" "$SRC/c/main_posix.c" "$SRC/fx/voxelfx.c" \
    "$KIT/kit.c" "$KIT/draw.c" "$KIT/text.c" "$KIT/json.c" "$KIT/system.c" "$KIT/port_posix.c" "$KIT/fonts/dejavu.c" -lm
cp "$SRC/app.json" "$DEST/"
cp "$SRC/run" "$DEST/" && chmod 755 "$DEST/run"
[ -f "$SRC/icon.rgb.gz" ] && cp "$SRC/icon.rgb.gz" "$DEST/"
true
