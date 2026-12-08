#!/bin/sh
# Flash build/countdown.bin over SWD with a J-Link, reset, and run.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
bin="$here/build/countdown.bin"
[ -f "$bin" ] || { echo "no $bin: run tools/build.sh first" >&2; exit 1; }
cmd=$(mktemp)
trap 'rm -f "$cmd"' EXIT
printf 'r\nh\nloadbin %s,0x08000000\nverifybin %s,0x08000000\nr\ng\nqc\n' "$bin" "$bin" > "$cmd"
JLinkExe -device STM32F746IG -if SWD -speed 4000 -autoconnect 1 -NoGui 1 -CommandFile "$cmd"
