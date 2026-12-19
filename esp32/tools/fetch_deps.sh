#!/bin/sh
# What the firmware needs that isn't in this repository: the GSL3680 touch controller's own firmware. The chip has no
# flash: the ESP32 loads 18 KB into it at every start. It's the panel maker's (Guition's), with no licence given, so it's
# fetched here, not committed: from a pinned copy of the board's support package, its bytes checked.
# -> third_party/gsl3680.bin (pages: u32 page number, u32 x 32 words; little-endian)
set -e
cd "$(dirname "$0")/.."
OUT=third_party/gsl3680.bin
[ -f "$OUT" ] && exit 0
mkdir -p third_party
REV=864d486942f45dc5c4858dcdb4acd5d36cdb49b1
URL="https://raw.githubusercontent.com/profi-max/JC8012P4A1_BSP_ESP32P4/$REV/Demos_and_Docs/1-Demo/arduino-examples/esp32p4_lvgl%20_v9/src/touch/esp_lcd_gsl3680.h"
curl -fsSL "$URL" -o third_party/esp_lcd_gsl3680.h
python3 -I tools/gsl_image.py third_party/esp_lcd_gsl3680.h "$OUT"
