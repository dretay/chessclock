#!/bin/sh
# Cube school in C, for this machine (the Mac's preview and pictures): -> build/native/cubes
set -e
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../.." && pwd)
out=$repo/build/native
mkdir -p "$out"
cc -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers \
    -I"$repo/kit" -I"$here" -o "$out/cubes" \
    "$here/cubes.c" "$here/puz.c" "$here/cube.c" "$here/solve3.c" "$here/big.c" "$here/small.c" "$here/more.c" "$here/methods.c" \
    "$here/tables45.c" "$here/tables_small.c" "$here/tables_more.c" "$here/tables_methods.c" "$here/tables_geom.c" \
    "$here/main_posix.c" "$here/../fx/cubefx.c" \
    "$repo/kit/kit.c" "$repo/kit/draw.c" "$repo/kit/text.c" "$repo/kit/json.c" "$repo/kit/system.c" "$repo/kit/port_posix.c" "$repo/kit/fonts/dejavu.c" -lm -lpthread
echo "$out/cubes"
