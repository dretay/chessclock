#!/bin/sh
# Fetch the third-party code the firmware builds against, at pinned versions, into stm32/third_party/
# (git-ignored). Re-run safely: a folder already at the right tag is left alone.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
dest="$here/third_party"
mkdir -p "$dest"

fetch() { # name url tag [sparse paths...]
    name=$1 url=$2 tag=$3; shift 3
    dir="$dest/$name"
    if [ -f "$dir/.fetched-tag" ] && [ "$(cat "$dir/.fetched-tag")" = "$tag" ]; then
        echo "$name $tag: present"; return
    fi
    rm -rf "$dir"
    if [ $# -gt 0 ]; then
        git -c advice.detachedHead=false clone -q --depth 1 --branch "$tag" --filter=blob:none --sparse "$url" "$dir"
        git -C "$dir" sparse-checkout set "$@"
    else
        git -c advice.detachedHead=false clone -q --depth 1 --branch "$tag" "$url" "$dir"
    fi
    echo "$tag" > "$dir/.fetched-tag"
    echo "$name $tag: fetched"
}

fetch cmsis-core   https://github.com/STMicroelectronics/cmsis-core.git          v5.9.0     Include
fetch cmsis-f7     https://github.com/STMicroelectronics/cmsis-device-f7.git     v1.2.10
fetch hal-f7       https://github.com/STMicroelectronics/stm32f7xx-hal-driver.git v1.3.4
fetch rtt          https://github.com/SEGGERMicro/RTT.git                        V8.58.0
fetch lvgl         https://github.com/lvgl/lvgl.git                              v9.6.0
