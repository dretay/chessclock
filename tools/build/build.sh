#!/bin/bash
# Build the SD card image incrementally (Apple's `container` on macOS, or Docker: CONTAINER=docker to
# choose when both are there), in a build tree that stays
# between builds instead of in image layers: ~7 GB of disk per kind of build rather than the
# builder's 100+.
#
#   tools/build/build.sh [--wifi [--ssh-key PATH | --no-ssh-key]] [--app castle|cruise|...] [--fresh]
#   tools/build/build.sh --board pi0w [--display lcd|hdmi|kippah] [--usb-touch] [--ssh-key PATH | --no-ssh-key] [--app ...] [--fresh]
#   tools/build/build.sh --board rpi3 [--display lcd|hdmi|kippah] [--ssh-key PATH | --no-ssh-key] [--app ...] [--fresh]
#     --wifi    the WiFi build (ESP32 over SPI, TLS for Python); its own build tree
#     --board   licheepi-nano (default), pi0w: the Raspberry Pi Zero W (docs/pi-zero-w.md; WiFi always), or
#               rpi3: the Raspberry Pi 3 B, B+ or A+ (docs/pi-3.md; WiFi always, its USB always a host)
#     --display the Pi's display: lcd (default: the 40-pin panel on the GPIO header), hdmi, or kippah
#               (Adafruit's DPI Kippah and its 7" panel; on the Pi Zero W it sets --usb-touch, for its touch)
#     --usb-touch the Pi Zero W's USB port a host, for a USB touch controller (the TFP401 HDMI board's); its
#               console is then the header UART (a USB-serial adapter on pins 8 and 10)
#     --ssh-key the SSH key for the image (a Pi's, or the Nano's with --wifi; default: this Mac's
#               ~/.ssh/id_ed25519.pub, else id_rsa.pub, if there's one): SSH takes it from the first boot,
#               keys only, never a password (S50dropbear; tools/board/ssh_setup.py not needed). --no-ssh-key:
#               none: on a Pi the initial password until ssh_setup.py adds one; on the Nano no SSH until
#               then (ssh_setup.py over USB). (publish.py --base refuses an image with a key in it: it'd let you
#               into anyone's board)
#     --app     the app that starts at first boot (default castle; `app NAME` switches later)
#     --fresh   start this kind of build over from the base image (e.g. after Buildroot misbehaves)
#
# -> build/images[-wifi]/, build/images-pi0w/, build/images-rpi3/ (sdcard.img, boot.vfat, rootfs.ext4, ...): flash with
# tools/board/flash_sd.sh.
#
# Needs the base image, licheepi-nano-mybase:2025.02 (docs/building.md). The whole Buildroot tree (its
# sources, .config, downloads and build output) lives in a container volume (licheepi-out-2025,
# licheepi-out-wifi-2025), not in a folder on the Mac: macOS folders are case-insensitive, and the
# kernel's source has files whose names differ only in case. It's mounted where the base image
# built it (/root/buildroot): Buildroot records its own path everywhere, and moves files between
# its config and its output, so they must be on one filesystem. The first build of each kind
# seeds it from the base image.
#
# Buildroot rebuilds what changed by itself, except a few things whose changes it can't see (a
# kernel patch, a config fragment): tools/build/buildroot-make.sh rebuilds those when their files change.
# `container volume rm licheepi-out-2025 licheepi-out-wifi-2025` (or `docker volume rm ...`) takes it all away.
set -e
cd "$(dirname "$0")/../.."
REPO=$(pwd)
WIFI=0 APP=castle FRESH= BOARD=licheepi-nano DISPLAY_KIND=lcd USB_MODE=device SSH_KEY=auto
while [ $# -gt 0 ]; do
	case "$1" in
		--wifi) WIFI=1 ;;
		--board) BOARD=$2; shift ;;
		--display) DISPLAY_KIND=$2; shift ;;
		--app) APP=$2; shift ;;
		--fresh) FRESH=1 ;;
		--usb-touch) USB_MODE=host ;;
		--ssh-key) SSH_KEY=$2; shift ;;
		--no-ssh-key) SSH_KEY= ;;
		-h|--help) sed -n '2,32p' "$0"; exit 0 ;;
		*) echo "unknown option $1 (see --help)"; exit 1 ;;
	esac
	shift
done
[ -x "apps/$APP/run" ] || { echo "--app must be an app in apps/ (castle, cruise, epcot, ...)"; exit 1; }
case "$BOARD" in licheepi-nano|pi0w|rpi3) ;; *) echo "--board: licheepi-nano, pi0w or rpi3"; exit 1 ;; esac
case "$DISPLAY_KIND" in lcd|hdmi|kippah) ;; *) echo "--display: lcd, hdmi or kippah"; exit 1 ;; esac
# (the Kippah's touch is an AR1100 on USB: the Pi Zero W's port a host for it)
[ "$DISPLAY_KIND" = kippah ] && USB_MODE=host
BASE=${BASE_IMAGE:-licheepi-nano-mybase:2025.02}       # (its Buildroot's version, not latest: that tag can be ambiguous)
# (the build trees are named for the Buildroot they hold: a new Buildroot starts a new tree, the old one
# kept until it's removed: `container volume rm licheepi-out licheepi-out-wifi`, the 2023.02 ones)
VOL=licheepi-out-2025; IMAGES=build/images
[ "$WIFI" = 1 ] && VOL=licheepi-out-wifi-2025 && IMAGES=build/images-wifi
# (a Pi: its own tree, seeded with the base image's Buildroot and downloads but not its build, which is
# the Nano's: another CPU, another toolchain)
[ "$BOARD" != licheepi-nano ] && VOL=licheepi-out-$BOARD-2025 && IMAGES=build/images-$BOARD
VOL=${BUILD_VOLUME:-$VOL}                         # (another build tree: e.g. beside the current one, a new Buildroot's)
# the container tool: Apple's (macOS), else Docker
RT=${CONTAINER:-$(command -v container >/dev/null && echo container || echo docker)}
command -v "$RT" >/dev/null || { echo "needs Apple's container tool or Docker"; exit 1; }
VOLSIZE=""; [ "$RT" = container ] && VOLSIZE="-s 40G"                        # (Docker's volumes have no size)
$RT image inspect "$BASE" >/dev/null 2>&1 || { echo "no $BASE image: build it first (README, Building)"; exit 1; }

have_vol() { $RT volume inspect "$1" >/dev/null 2>&1; }
[ -n "$FRESH" ] && have_vol "$VOL" && $RT volume rm "$VOL" >/dev/null && echo "removed $VOL"
have_vol "$VOL" || { $RT volume create $VOLSIZE "$VOL" >/dev/null && echo "created volume $VOL"; }

# seed a new volume from the base image's own Buildroot tree (the volume would hide it where it is,
# so it's mounted elsewhere for this)
$RT run --rm -v "$VOL:/seed" -e BOARD="$BOARD" "$BASE" /bin/sh -c '
	if [ "$BOARD" != licheepi-nano ]; then
		[ -f /seed/Makefile ] || { echo "seeding the build tree from the base image: Buildroot and its downloads (once)"; rsync -a --exclude /output /root/buildroot/ /seed/; }
	else
		[ -d /seed/output/build ] || { echo "seeding the build tree from the base image (once, a minute or two)"; rsync -a /root/buildroot/ /seed/; }
	fi'

mkdir -p "$IMAGES"
# the SSH key for the image (board/licheepi_nano/post-build.sh takes build/ssh/authorized_keys, if it's
# there: the comment left off, it's often an email address). The Pis and the Nano's WiFi build have an SSH
# server (none without WiFi: the key's left out).
KEYS_FILE=build/ssh/authorized_keys
rm -f "$KEYS_FILE"
if { [ "$BOARD" != licheepi-nano ] || [ "$WIFI" = 1 ]; } && [ -n "$SSH_KEY" ]; then
	if [ "$SSH_KEY" = auto ]; then
		SSH_KEY=
		for k in ~/.ssh/id_ed25519.pub ~/.ssh/id_rsa.pub; do [ -f "$k" ] && { SSH_KEY=$k; break; }; done
	fi
	if [ -n "$SSH_KEY" ]; then
		[ -f "$SSH_KEY" ] || { echo "--ssh-key: no $SSH_KEY"; exit 1; }
		[ "$(grep -c . "$SSH_KEY")" = 1 ] && grep -qE '^(ssh-ed25519|ssh-rsa|ecdsa-sha2-[a-z0-9]+) [A-Za-z0-9+/=]+( |$)' "$SSH_KEY" ||
			{ echo "--ssh-key: $SSH_KEY isn't one SSH public key"; exit 1; }
		mkdir -p build/ssh
		awk '{print $1, $2, "baked"}' "$SSH_KEY" > "$KEYS_FILE"
		echo "SSH key in the image: $SSH_KEY (keys only from the first boot; --no-ssh-key for none)"
	fi
fi
# (the container's own files are the base image's: the toolchain is in the volume, seeded from it)
$RT run --rm --cpus "${BUILD_CPUS:-8}" --memory "${BUILD_MEMORY:-4g}" \
	-v "$VOL:/root/buildroot" \
	-v "$REPO:/root/licheepi-nano" -v "$REPO/$IMAGES:/images" \
	-e WIFI="$WIFI" -e DEFAULT_APP="$APP" -e BOARD="$BOARD" -e PI_DISPLAY="$DISPLAY_KIND" -e PI_USB="$USB_MODE" \
	"$BASE" /bin/bash /root/licheepi-nano/tools/build/buildroot-make.sh
# (a note beside the images that they hold a key: tools/apps/publish.py --base won't publish them)
[ -f "$KEYS_FILE" ] && cp "$KEYS_FILE" "$IMAGES/ssh-authorized-keys"
echo "images in $IMAGES/ (flash: tools/board/flash_sd.sh $IMAGES)"
