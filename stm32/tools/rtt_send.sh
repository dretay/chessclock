#!/bin/sh
# Send a line to the firmware's RTT commands (e.g. APP=antfarm tools/rtt_send.sh "now 2026-12-13 12:14"),
# written straight into its input buffer through the J-Link without halting it (log.sh's GDB-server connection
# doesn't always find the buffer). The answer is in the log: tools/dump_log.sh.
set -eu
[ $# -ge 1 ] || { echo "usage: tools/rtt_send.sh LINE" >&2; exit 1; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
case ${APP:-clock} in clock) elf=build/countdown.elf ;; *) elf=build-$APP/$APP.elf ;; esac
nm=$(command -v arm-none-eabi-nm || ls -d /opt/ST/STM32CubeCLT_*/GNU-tools-for-STM32/bin/arm-none-eabi-nm | tail -1)
cb=$("$nm" "$(dirname "$0")/../$elf" | awk '$3 == "_SEGGER_RTT" {print $1}')
[ -n "$cb" ] || { echo "no RTT control block in $elf" >&2; exit 1; }
jl() { JLinkExe -device STM32F746IG -if SWD -speed 4000 -autoconnect 1 -NoGui 1 -CommandFile "$tmp/cmd"; }
# control block: acID[16], up count (+16), down count (+20), the up buffers (24 bytes each), then down buffer 0:
# name, pBuffer (+4), size (+8), WrOff (+12), RdOff (+16)
printf 'mem32 0x%x 1\nqc\n' $((0x$cb + 16)) > "$tmp/cmd"
ups=$(jl | awk -v a="$(printf '%08X' $((0x$cb + 16)))" 'toupper($1) == a {print $3}')
down=$((0x$cb + 24 + 0x$ups * 24))
printf 'mem32 0x%x 1\nmem32 0x%x 1\nmem32 0x%x 1\nmem32 0x%x 1\nqc\n' $((down + 4)) $((down + 8)) $((down + 12)) $((down + 16)) > "$tmp/cmd"
set -- "$1" $(jl | awk -v a="$(printf '%08X %08X %08X %08X' $((down + 4)) $((down + 8)) $((down + 12)) $((down + 16)))" \
    'BEGIN {split(a, w, " ")} {for (i in w) if (toupper($1) == w[i]) v[i] = $3} END {print v[1], v[2], v[3], v[4]}')
line=$1 buf=$((0x$2)) size=$((0x$3)) wr=$((0x$4)) rd=$((0x$5))
python3 -I -c '
import sys
line, buf, size, wr, rd = sys.argv[1] + "\n", *map(int, sys.argv[2:6])
free = (rd - wr - 1) % size
if len(line) > free: sys.exit("rtt_send: only %d bytes free in the input buffer" % free)
out = []
for ch in line.encode():
    out.append("w1 0x%x 0x%02x" % (buf + wr, ch)); wr = (wr + 1) % size
out.append("w4 0x%x 0x%x" % (int(sys.argv[6]), wr))     # (WrOff last: the firmware sees the whole line at once)
print("\n".join(out + ["qc"]))' "$line" "$buf" "$size" "$wr" "$rd" $((down + 12)) > "$tmp/cmd"
jl >/dev/null
