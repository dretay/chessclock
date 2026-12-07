#!/bin/sh
set -eu
[ "$#" -eq 1 ] || { echo "usage: $0 DEST" >&2; exit 1; }
src=$(cd "$(dirname "$0")" && pwd)
dest=$1
mkdir -p "$dest/fx"
"${CC:-arm-linux-gcc}" -O2 -Wall -shared -fPIC -o "$dest/fx/libvoxelfx.so" "$src/fx/kidfx.c" -lm
cp "$src/voxel.py" "$src/projects.py" "$src/appkit.py" "$src/app.json" "$src/run" "$src/icon.rgb.gz" "$dest/"
chmod 755 "$dest/run"
