#!/bin/sh
# Show the firmware's RTT log (frame rate, CPU use) through the J-Link without halting the board.
# JLinkRTTLogger doesn't find the control block on this part, so this goes via the GDB server's
# RTT telnet port. Ctrl-C to stop.
set -eu
server=$(command -v JLinkGDBServerCLExe || ls -d /Applications/SEGGER/JLink*/JLinkGDBServerCLExe | tail -1)
"$server" -device STM32F746IG -if SWD -speed 4000 -nohalt -noreset -silent -rtttelnetport 19021 >/dev/null 2>&1 &
pid=$!
trap 'kill $pid 2>/dev/null' EXIT INT TERM
sleep 4
nc localhost 19021
