#!/bin/sh
# Load a countdown app's scene packs (make_scene_pack.py): the flash one into internal flash at 0x08040000 (sector 5:
# re-flashing the countdown's firmware leaves it alone, so only once per scene; a kids' firmware writes over it), the
# rest into SDRAM at 0xD02C0000 (after every power-up: the firmware waits for it). See src/kids/kids_mem.h (KIDS_PACK).
# Usage: tools/load_pack.sh [build-cruise/cruise.pack]    (FLASH=0: skip the flash pack)
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
pack=${1:-$here/build-cruise/cruise.pack}
flash=${pack%.pack}-flash.bin
if [ "${FLASH:-1}" = 1 ] && [ -f "$flash" ]; then
    jlink=$(command -v JLinkExe || ls -d /Applications/SEGGER/JLink*/JLinkExe | tail -1)
    printf 'connect\nloadbin %s 0x08040000\nverifybin %s 0x08040000\nr\ng\nexit\n' "$flash" "$flash" > "${TMPDIR:-/tmp}/load_pack.$$.jlink"
    "$jlink" -device STM32F746IG -if SWD -speed 4000 -autoconnect 1 -NoGui 1 -CommandFile "${TMPDIR:-/tmp}/load_pack.$$.jlink" \
        | grep -E "Verify succ|rror|failed" || true
    rm -f "${TMPDIR:-/tmp}/load_pack.$$.jlink"
    sleep 2       # (the firmware restarts: let it set up the SDRAM before writing into it)
fi
"$here/tools/load_sdram.sh" "$pack" 0xD02C0000
# start over with both packs in place (writing the flash resets the chip, and the firmware may have started on
# a pack left in SDRAM from before: a reset keeps the SDRAM, and the firmware reads the pack once, at start)
jlink=$(command -v JLinkExe || ls -d /Applications/SEGGER/JLink*/JLinkExe | tail -1)
printf 'r\ng\nexit\n' > "${TMPDIR:-/tmp}/load_pack.$$.jlink"
"$jlink" -device STM32F746IG -if SWD -speed 4000 -autoconnect 1 -NoGui 1 -CommandFile "${TMPDIR:-/tmp}/load_pack.$$.jlink" >/dev/null
rm -f "${TMPDIR:-/tmp}/load_pack.$$.jlink"
