#!/bin/sh
# Compile the shared marble physics into this app so it can be installed on its own.
set -e
[ -n "$1" ] || { echo "usage: $0 DEST" >&2; exit 1; }
SRC=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1/fx"
${CC:-arm-linux-gcc} -O2 -Wall -shared -fPIC -o "$1/fx/libpinballfx.so" "$SRC/fx/pinballfx.c" -lm
cp "$SRC/../marbles/appkit.py" "$SRC/pinball.py" "$SRC/app.json" "$SRC/run" "$SRC/icon.rgb.gz" "$1/"
