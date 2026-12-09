#!/bin/bash -e
# The Pi's boot partition's files, then the Nano's post-image.sh (the apps partition, base-version, and
# the card, with this board's genimage.cfg):
# - config.txt (board/pi0w/config.txt, put in place by the rpi-firmware package) and the display's: both
#   display-lcd.txt, display-hdmi.txt and display-kippah.txt on the card, display.txt a copy of the one PI_DISPLAY names
#   (tools/build/build.sh --display; lcd by default)
# - boot.scr, from boot.cmd (this folder's: the Pi 3's is the same)
# The Pi 3's (board/rpi3/post-image.sh) runs this too, with PI_BOARD_DIR (its config.txt, display files and
# genimage.cfg) and PI_BOARD_ID.
PI0W_DIR="$(dirname "$0")"
BOARD_DIR="${PI_BOARD_DIR:-$PI0W_DIR}"
BOARD_ID="${PI_BOARD_ID:-pi0w}"
FW="${BINARIES_DIR}/rpi-firmware"
DISPLAY_KIND=${PI_DISPLAY:-lcd}
case "$DISPLAY_KIND" in lcd|hdmi|kippah) ;; *) echo "PI_DISPLAY: lcd, hdmi or kippah, not $DISPLAY_KIND"; exit 1 ;; esac
cp "${BOARD_DIR}/display-lcd.txt" "${BOARD_DIR}/display-hdmi.txt" "${BOARD_DIR}/display-kippah.txt" "${FW}/"
cp "${BOARD_DIR}/display-${DISPLAY_KIND}.txt" "${FW}/display.txt"
echo "${DISPLAY_KIND}" > "${BINARIES_DIR}/display"
# the USB port: a device (the Mac's console, ttyGS0) or, PI_USB=host (build.sh --usb-touch), a host for a USB
# touch controller. The Pi 3 (no dwc2 line in its config.txt): always a host, nothing to change.
USB_MODE=${PI_USB:-device}
if grep -q '^dtoverlay=dwc2,' "${FW}/config.txt"; then
	case "$USB_MODE" in
		device) ;;
		host) sed -i 's/^dtoverlay=dwc2,dr_mode=peripheral$/dtoverlay=dwc2,dr_mode=host/' "${FW}/config.txt"
		      grep -q '^dtoverlay=dwc2,dr_mode=host$' "${FW}/config.txt" || { echo "PI_USB=host: config.txt's dwc2 line not found"; exit 1; } ;;
		*) echo "PI_USB: device or host, not $USB_MODE"; exit 1 ;;
	esac
else
	USB_MODE=host
fi
echo "$USB_MODE" > "${BINARIES_DIR}/usb"
"${HOST_DIR}/bin/mkimage" -A arm -O linux -T script -C none -n boot.cmd -d "${PI0W_DIR}/boot.cmd" "${BINARIES_DIR}/boot.scr" >/dev/null

BOARD_ID="$BOARD_ID" GENIMAGE_CFG="${BOARD_DIR}/genimage.cfg" \
	exec "${BR2_EXTERNAL_LICHEEPI_NANO_PATH}/board/licheepi_nano/post-image.sh" "$@"
