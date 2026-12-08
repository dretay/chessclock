#!/bin/sh
# Write a file into the running board's memory at an address, through the J-Link GDB server with no reset
# (JLinkExe's loadbin resets the chip first). Usage: tools/load_sdram.sh FILE ADDRESS
set -eu
bin=$1 addr=$2
[ -f "$bin" ] || { echo "no $bin" >&2; exit 1; }
server=$(command -v JLinkGDBServerCLExe || ls -d /Applications/SEGGER/JLink*/JLinkGDBServerCLExe | tail -1)
gdb=$(command -v arm-none-eabi-gdb || ls -d /opt/ST/STM32CubeCLT_*/GNU-tools-for-STM32/bin/arm-none-eabi-gdb | tail -1)
"$server" -device STM32F746IG -if SWD -speed 4000 -nohalt -noreset -silent -port 2331 >/dev/null 2>&1 &
pid=$!
trap 'kill $pid 2>/dev/null' EXIT INT TERM
sleep 3
"$gdb" -q -batch -ex "target remote :2331" -ex "monitor halt" \
    -ex "restore $bin binary $addr" -ex "monitor go" -ex "detach" 2>&1 | grep -E "Restoring|error|Error" || true
