#!/bin/sh
# Planetarium in C, for this machine (the Mac's preview and pictures): -> build/native/planetarium
set -e
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../.." && pwd)
out=$repo/build/native
mkdir -p "$out"
[ "$here/bodies_gen.h" -nt "$here/../bodies.py" ] || python3 "$here/make_bodies.py"
cc -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers \
    -I"$repo/kit" -o "$out/planetarium" \
    "$here/planetarium.c" "$here/main_posix.c" "$here/../fx/kidfx.c" \
    "$repo/kit/kit.c" "$repo/kit/draw.c" "$repo/kit/text.c" "$repo/kit/json.c" "$repo/kit/system.c" "$repo/kit/port_posix.c" "$repo/kit/fonts/dejavu.c" -lm -lz
echo "$out/planetarium"
