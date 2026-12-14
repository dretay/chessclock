#!/bin/sh
# Wacky machine in C, for this machine (the Mac's preview and pictures): -> build/native/wacky
set -e
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../.." && pwd)
out=$repo/build/native
mkdir -p "$out"
cc -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers \
    -I"$repo/kit" -I"$here" -o "$out/wacky" \
    "$here/wacky.c" "$here/parts.c" "$here/main_posix.c" "$here/../fx/kidfx.c" \
    "$repo/kit/kit.c" "$repo/kit/draw.c" "$repo/kit/text.c" "$repo/kit/json.c" "$repo/kit/system.c" "$repo/kit/port_posix.c" "$repo/kit/fonts/dejavu.c" -lm
echo "$out/wacky"
