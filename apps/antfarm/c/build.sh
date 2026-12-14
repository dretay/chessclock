#!/bin/sh
# Ant farm in C, for this machine (the Mac's preview and pictures): -> build/native/antfarm
# (the microcontroller's build: stm32/, APP=antfarm tools/build.sh)
set -e
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../.." && pwd)
out=$repo/build/native
mkdir -p "$out"
[ "$here/facts_gen.h" -nt "$here/../facts.py" ] || python3 "$here/make_facts.py"
cc -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers \
    -I"$repo/kit" -o "$out/antfarm" \
    "$here/antfarm.c" "$here/main_posix.c" "$here/../fx/antfx.c" \
    "$repo/kit/kit.c" "$repo/kit/draw.c" "$repo/kit/text.c" "$repo/kit/json.c" "$repo/kit/system.c" "$repo/kit/port_posix.c" "$repo/kit/fonts/dejavu.c" -lm
echo "$out/antfarm"
