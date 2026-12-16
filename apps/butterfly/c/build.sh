#!/bin/sh
# Butterfly garden in C, for this machine (the Mac's preview and pictures): -> build/native/butterfly
set -e
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../.." && pwd)
out=$repo/build/native
mkdir -p "$out"
cc -DBF_ART=\""$here/../fx/garden.bin"\" -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers \
    -I"$repo/kit" -o "$out/butterfly" \
    "$here/butterfly.c" "$here/main_posix.c" "$here/../fx/butterflyfx.c" \
    "$repo/kit/kit.c" "$repo/kit/draw.c" "$repo/kit/text.c" "$repo/kit/json.c" "$repo/kit/system.c" "$repo/kit/port_posix.c" "$repo/kit/fonts/dejavu.c" -lm
echo "$out/butterfly"
