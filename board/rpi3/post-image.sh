#!/bin/bash -e
# The Pi Zero W's post-image.sh (the boot partition's files, then the Nano's: the apps partition,
# base-version, the card), with the Pi 3's config.txt, display files and genimage.cfg
PI_BOARD_DIR="$(dirname "$0")" PI_BOARD_ID=rpi3 \
	exec "${BR2_EXTERNAL_LICHEEPI_NANO_PATH}/board/pi0w/post-image.sh" "$@"
