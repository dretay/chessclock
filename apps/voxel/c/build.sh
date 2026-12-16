#!/bin/sh
# Voxel builds in C, for this machine (the Mac's preview and pictures): -> build/native/voxel
set -e
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../.." && pwd)
out=$repo/build/native
mkdir -p "$out"
[ "$here/projects_gen.h" -nt "$here/../projects.py" ] || python3 "$here/make_projects.py"
cc -DVOXEL_ART=\""$here/../fx/bench.bin"\" -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers \
    -I"$repo/kit" -o "$out/voxel" \
    "$here/voxel.c" "$here/main_posix.c" "$here/../fx/voxelfx.c" \
    "$repo/kit/kit.c" "$repo/kit/draw.c" "$repo/kit/text.c" "$repo/kit/json.c" "$repo/kit/system.c" "$repo/kit/port_posix.c" "$repo/kit/fonts/dejavu.c" -lm
echo "$out/voxel"
