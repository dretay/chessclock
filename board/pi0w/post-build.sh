#!/bin/sh -e
# After board/licheepi_nano/post-build.sh (the system the two boards share), the Pi's own:
# - its consoles: the USB serial port only (ttyGS0). The Nano's UART0 shell is ttyS0, which here is the
#   mini UART on GPIO 14/15: the display's pins.
INITTAB="${TARGET_DIR}/etc/inittab"
sed -i '/^ttyS0::.*console shell/d' "${INITTAB}"
# - a shell on the header UART (ttyS0: GPIO 14/15, pins 8 and 10) when Linux has it: with an HDMI display
#   (with the LCD those pins are the display's: no ttyS0, and the line just waits). The console when the USB
#   port is a host (--usb-touch); tools/board/boardlib.py falls back to it by itself (a USB-serial adapter).
sed -i '/serial-shell ttyS0/d' "${INITTAB}"
sed -i '/^# Put a getty on the serial port/a ::respawn:/usr/sbin/serial-shell ttyS0 # console shell (header UART)' "${INITTAB}"
# - which board this is: modinstall, the app catalog and tools/board/deploy.py ask
echo pi0w > "${TARGET_DIR}/etc/board"
# - the Nano's WiFi (an ESP32 on SPI, package/esp-hosted-nano) isn't in this build: this board's own WiFi is
#   S35wifi from board/pi0w/rootfs-overlay
# - root's ~/.ssh on the apps partition (the root filesystem is read-only): SSH's authorized keys
#   (S50dropbear, tools/board/ssh_setup.py)
rm -rf "${TARGET_DIR}/root/.ssh"
ln -sfn /apps/data/system/ssh "${TARGET_DIR}/root/.ssh"
# - SSH keys in the image (tools/build/build.sh --ssh-key, by default the Mac's own): /etc/ssh/authorized_keys,
#   which S50dropbear adds to the apps partition's at boot, so SSH is keys only from the first boot. Taken out
#   again when a build has none (the target folder stays between builds)
KEYS="${BR2_EXTERNAL_LICHEEPI_NANO_PATH}/build/ssh/authorized_keys"
rm -f "${TARGET_DIR}/etc/ssh/authorized_keys"
if [ -s "${KEYS}" ]; then
	install -D -m 0644 "${KEYS}" "${TARGET_DIR}/etc/ssh/authorized_keys"
fi
