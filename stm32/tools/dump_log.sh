#!/bin/sh
# Print what's new in the RTT log, straight from RAM, and mark it read (a fallback when log.sh's GDB-server
# connection shows nothing). RTT drops new text once its buffer (16 KB) is full and nobody reads it, so run this
# now and then (or keep log.sh running). Halts the CPU for a moment: the next timing line is marked unreliable.
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
case ${APP:-clock} in clock) elf=build/countdown.elf ;; *) elf=build-$APP/$APP.elf ;; esac
nm=$(command -v arm-none-eabi-nm || ls -d /opt/ST/STM32CubeCLT_*/GNU-tools-for-STM32/bin/arm-none-eabi-nm | tail -1)
sym() { "$nm" "$(dirname "$0")/../$elf" | awk -v s="$1" '$3 == s {print $1}'; }
cb=$(sym _SEGGER_RTT) buf=$(sym _acUpBuffer)
[ -n "$cb" ] && [ -n "$buf" ] || { echo "no RTT symbols in $elf" >&2; exit 1; }
jl() { JLinkExe -device STM32F746IG -if SWD -speed 4000 -autoconnect 1 -NoGui 1 -CommandFile "$tmp/cmd"; }
# control block: acID[16], two counts, then up buffer 0: name, pBuffer, size (+32), WrOff (+36), RdOff (+40)
printf 'h\nsavebin %s/rtt.bin 0x%s 16384\nmem32 0x%x 3\ng\nqc\n' "$tmp" "$buf" $((0x$cb + 32)) > "$tmp/cmd"
offs=$(jl | awk -v a="$(printf '%08X' $((0x$cb + 32)))" 'toupper($1) == a {print $3, $4, $5}')
set -- $offs
size=$((0x$1)) wr=$((0x$2)) rd=$((0x$3))
python3 -I -c '
import sys
rd, wr, size = int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4]); b = open(sys.argv[1], "rb").read()[:size]
sys.stdout.write((b[rd:wr] if rd <= wr else b[rd:] + b[:wr]).decode("ascii", "replace"))' "$tmp/rtt.bin" "$rd" "$wr" "$size"
printf 'w4 0x%x 0x%x\nqc\n' $((0x$cb + 40)) "$wr" > "$tmp/cmd"
jl >/dev/null
