#!/bin/sh
# Write the firmware and the assets to the board, over its USB_UART port (the CH340's: it resets the chip by itself).
#   tools/flash.sh             everything
#   tools/flash.sh --app       the firmware only (the scenes and pictures haven't changed)
# Only one app's pictures are on the board (another's are fetched when it's chosen): PICTURES=castle picks whose, the
# cruise's if not; PICTURES=all, every app's, if they fit (they don't now).
#   tools/flash.sh --c6        everything, and the C6's firmware (tools/build_c6.sh) where the command `c6 update` finds it
# PORT=/dev/cu.... picks the port. The chip's revision says which build: made with tools/build.sh if it isn't there yet.
# The settings (nvs) are left alone.
set -e
cd "$(dirname "$0")/.."
[ -n "$PORT" ] || PORT=$(ls /dev/cu.wchusbserial* /dev/cu.usbserial* /dev/cu.usbmodem* 2>/dev/null | head -1)
[ -n "$PORT" ] || { echo "no board on USB (PORT=/dev/cu....)" >&2; exit 1; }
ESPTOOL="uv tool run --from esptool==5.7.0 esptool --chip esp32p4 --port $PORT --baud ${BAUD:-921600}"
INFO=$($ESPTOOL flash-id) || { echo "$INFO"; echo "no answer on $PORT: hold BOOT while plugging it in, then try again" >&2; exit 1; }
# (only this chip: another ESP32 may be on USB too)
MAJOR=$(echo "$INFO" | sed -nE 's/.*ESP32-P4.*revision v([0-9]+)\..*/\1/p' | head -1)
case $MAJOR in 0|1) REV=v1 ;; 3) REV=v3 ;; *) echo "$INFO"; echo "which revision is this?" >&2; exit 1 ;; esac
echo "$PORT: ESP32-P4 v$MAJOR.x: build-$REV"
B=build-$REV
[ -f "$B/clock.bin" ] && [ -f "$B/assets.bin" ] || tools/build.sh $REV
set -- "${1:-}"
case ${PICTURES:-cruise} in all) P=$B/assets.bin ;; *) P=$B/packs/${PICTURES:-cruise}.bin ;; esac
[ -f "$P" ] || { echo "no $P: which app?" >&2; exit 1; }
[ "$(wc -c < "$P")" -le $((0x870000)) ] || { echo "$P is bigger than the pictures' partition: one app's (PICTURES=cruise)" >&2; exit 1; }
[ "$1" = --app ] && ASSETS= || ASSETS="0x790000 $P"
[ "$1" = --c6 ] && ASSETS="$ASSETS 0x410000 build-c6/c6.bin"
tools/fetch_deps.sh
# (the second firmware slot is left as it is: the first is the one that starts, as otadata says)
$ESPTOOL write-flash --flash-size 16MB 0x2000 $B/bootloader/bootloader.bin 0xF000 $B/partition_table/partition-table.bin 0x80000 third_party/gsl3680.bin 0x8E000 $B/ota_data_initial.bin 0x90000 $B/clock.bin $ASSETS
echo "the log: tools/log.sh"
