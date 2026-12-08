#!/bin/sh
# Load a background made by make_bg.py into the running LVGL clock's SDRAM (BG_ADDR in src/ui.h). Load it
# after boot: the boot-time SDRAM check overwrites everything. The firmware notices it within a second.
# Usage: tools/load_bg.sh [build/bg.bin]
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
"$here/tools/load_sdram.sh" "${1:-$here/build/bg.bin}" 0xD0200000
