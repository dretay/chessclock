#!/bin/sh
# Build the firmware. APP=clock (default: the LVGL flip clock, in build/), a countdown app: APP=cruise, castle, epcot...
# (build-APP/: the frame's countdown, apps/countdown/c/), or APP=antfarm, aquarium, butterfly, tree, build, marbles,
# voxel, wacky, pinball, origami, sky, chess or cubes (build-APP/: a kids' app in C, apps/APP/c/), or APP=kids (several).
# Extra args go to cmake, e.g. tools/build.sh -DWITH_DISPLAY=ON
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
app=${APP:-clock}
dir=$here/build; [ "$app" = clock ] || dir=$here/build-$app
[ -d "$here/third_party/lvgl" ] || "$here/tools/fetch_deps.sh"
cmake -S "$here" -B "$dir" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$here/cmake/arm-none-eabi.cmake" -DAPP="$app" "$@" >/dev/null
ninja -C "$dir"
