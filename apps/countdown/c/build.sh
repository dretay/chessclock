#!/bin/sh
# The C countdown for this Mac (or any Unix): build/native/countdown, run from a countdown app's folder (or
# VACATION_APP=apps/cruise) with VACATION_FB=a file of 800x480x4 bytes (the previewer's). The frame's: ../install.sh.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../.." && pwd)
out=$repo/build/native
mkdir -p "$out"
${CC:-cc} -O2 -g -Wall -Wno-unused-function -I"$repo/kit" -I"$repo/apps/system/fx" -o "$out/countdown" \
    "$here/countdown.c" "$here/settings.c" "$here/screens.c" "$here/ui.c" "$here/cd_posix.c" "$here/main_posix.c" "$repo/apps/system/fx/vacfx.c" \
    "$repo/kit/kit.c" "$repo/kit/draw.c" "$repo/kit/text.c" "$repo/kit/json.c" "$repo/kit/system.c" "$repo/kit/port_posix.c" \
    "$repo/kit/fonts/dejavu.c" -lm -lz
echo "$out/countdown"
