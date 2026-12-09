#!/bin/sh -e
# After board/licheepi_nano/post-build.sh and board/pi0w/post-build.sh (the Pi Zero W's: the header UART's
# shell, SSH's keys), the Pi 3's own:
# - no USB serial console: the Pi 3's USB sockets are a host's (the header UART's shell, ttyS0, and SSH)
INITTAB="${TARGET_DIR}/etc/inittab"
sed -i '/^ttyGS0::.*console shell/d' "${INITTAB}"
# - which board this is: modinstall, the app catalog and tools/board/deploy.py ask
echo rpi3 > "${TARGET_DIR}/etc/board"
