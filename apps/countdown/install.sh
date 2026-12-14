#!/bin/sh
# Lays out the countdown runtime as an app folder (/apps/countdown; see docs/apps.md): install.sh DEST
# (It runs on the system package, /apps/system: the drawing library, Settings, the picker.)
# CC: the board's C compiler: the countdown is C (c/: on the kit and the drawing engine, vacfx.c; vacation.py and
# the Python screens stay here as the reference, not installed). The fetchers its screens need stay Python.
# Used by tools/apps/layout.py (the SD card image, deploy, pack).
set -e
[ -n "$1" ] || { echo "usage: $0 DEST" >&2; exit 1; }
SRC=$(cd "$(dirname "$0")" && pwd)
DEST=$1
rm -rf "$DEST"
mkdir -p "$DEST"
cp "$SRC/magicband.py" "$SRC/fetchlib.py" "$SRC/countdown.conf" "$SRC/app.json" "$SRC/API" "$DEST/"
cp "$SRC/launch" "$DEST/" && chmod 755 "$DEST/launch"
KIT=$SRC/../../kit; FX=$SRC/../system/fx
${CC:-arm-linux-gcc} -O2 -Wall -Wno-unused-function -I"$KIT" -I"$FX" -o "$DEST/countdown" "$SRC/c/countdown.c" "$SRC/c/settings.c" "$SRC/c/screens.c" "$SRC/c/ui.c" "$SRC/c/cd_posix.c" "$SRC/c/main_posix.c" \
    "$FX/vacfx.c" "$KIT/kit.c" "$KIT/draw.c" "$KIT/text.c" "$KIT/json.c" "$KIT/system.c" "$KIT/port_posix.c" "$KIT/fonts/dejavu.c" -lm -lz
mkdir "$DEST/parks"                                       # (the park apps' wait times: fetcher, service)
cp "$SRC/parks/waits.py" "$DEST/parks/"
cp "$SRC/parks/service" "$DEST/parks/" && chmod 755 "$DEST/parks/service"
cp "$SRC/screens.py" "$DEST/" && cp "$SRC/screens.sh" "$DEST/" && chmod 755 "$DEST/screens.sh"   # (the fetcher plan's fallback; the shared fetcher loop)
mkdir "$DEST/weather" "$DEST/ships"
cp "$SRC/ships/fetch.py" "$DEST/ships/"
cp "$SRC/weather/fetch.py" "$DEST/weather/"
