#!/bin/sh
# The board's log, live; type commands into it (main/port.c: stats, app NAME, now YYYY-MM-DD HH:MM, hold, flip, panel old|new).
# Ctrl-] ends it. PORT=/dev/cu.... picks the port.
[ -n "$PORT" ] || PORT=$(ls /dev/cu.wchusbserial* /dev/cu.usbserial* /dev/cu.usbmodem* 2>/dev/null | head -1)
[ -n "$PORT" ] || { echo "no board on USB (PORT=/dev/cu....)" >&2; exit 1; }
exec uv tool run --from pyserial==3.5 pyserial-miniterm --echo --eol LF "$PORT" 115200
