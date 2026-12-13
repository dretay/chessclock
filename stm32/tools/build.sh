#!/bin/sh
# Build the firmware. APP=clock (default: the LVGL flip clock, in build/), APP=cruise (build-cruise/) or
# APP=antfarm (build-antfarm/: a kids' app in C, apps/antfarm/c/).
# Extra args go to cmake, e.g. tools/build.sh -DWITH_DISPLAY=ON
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
app=${APP:-clock}
dir=$here/build; [ "$app" = clock ] || dir=$here/build-$app
[ -d "$here/third_party/lvgl" ] || "$here/tools/fetch_deps.sh"
cmake -S "$here" -B "$dir" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$here/cmake/arm-none-eabi.cmake" -DAPP="$app" "$@" >/dev/null
ninja -C "$dir"
