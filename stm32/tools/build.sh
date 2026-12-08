#!/bin/sh
# Build the firmware. Extra args go to cmake, e.g. tools/build.sh -DWITH_DISPLAY=ON -DUSE_DMA2D=OFF
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
[ -d "$here/third_party/lvgl" ] || "$here/tools/fetch_deps.sh"
cmake -S "$here" -B "$here/build" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$here/cmake/arm-none-eabi.cmake" "$@" >/dev/null
ninja -C "$here/build"
