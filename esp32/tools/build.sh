#!/bin/sh
# Build the firmware and the assets, in Espressif's ESP-IDF container (Apple's `container`; no ESP-IDF on the Mac).
#   tools/build.sh [v3|v1]     the chip's revision: v3.x (the default), or v1.x: a build for one doesn't start on the other
# -> build-v3/ (or build-v1/): flashed with tools/flash.sh, which finds the revision out by itself
set -e
cd "$(dirname "$0")/.."
REV=${1:-v3}
case $REV in v1|v3) ;; *) echo "usage: $0 [v3|v1]" >&2; exit 2 ;; esac
tools/fetch_deps.sh
python3 ../apps/antfarm/c/make_facts.py >/dev/null
APPS=$(sed -nE 's/^set\((KIDS|COUNTDOWN)_APPS (.*)\)$/\2/p' apps.cmake | tr '\n' ' ')
B=build-$REV
mkdir -p "$B"
"$(cd .. && pwd)/.venv/bin/python" tools/make_assets.py "$B/assets.bin" 0x870000 $APPS
# (ESP-IDF reads the defaults only when there's no sdkconfig yet)
for f in sdkconfig.defaults sdkconfig.$REV; do [ "$f" -nt "$B/sdkconfig" ] && rm -f "$B/sdkconfig"; done
container run --rm --memory 4g --cpus 6 -v "$(cd .. && pwd):/repo" -w /repo/esp32 espressif/idf:v6.1 \
    idf.py -B "$B" -D SDKCONFIG="$B/sdkconfig" -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.$REV" build > "$B/build.log" 2>&1 \
    || { grep -nE 'error:|Error |undefined ref|overflow' "$B/build.log" | cut -c1-300 | head -40; echo "the build failed: $B/build.log" >&2; exit 1; }
for k in BOOTLOADER_APP_ROLLBACK_ENABLE ESP_HOSTED_HOST_FEAT_BT; do grep -q "^CONFIG_$k=y" "$B/sdkconfig" || { echo "it was built without $k" >&2; exit 1; }; done
grep -E 'bytes\. |bytes \(|warning: ' "$B/build.log" | sort -u | head -20
