#!/bin/bash
# Write a build to the SD card (macOS). See docs/apps.md.
#
# usage: tools/board/flash_sd.sh [--all | --relayout] [--uboot] DIST_DIR [/dev/diskN]
#   DIST_DIR   the build's output (with sdcard.img, boot.vfat, rootfs.ext4, ...)
#   (default)  the base system only: the boot partition (1) and both root slots (2 and 4), so the
#              apps and their settings (partition 3) stay as they are; slot A starts
#   --uboot    U-Boot too (needed when uboot.fragment or U-Boot itself changed). The Pi Zero W's
#              and Pi 3's (build/images-pi0w, -rpi3) is on its boot partition, written each time: no --uboot
#   --relayout the whole sdcard.img, the apps and their settings kept: once, for a card laid out by an
#              older build (before the two root slots, or a smaller apps partition). They're copied off
#              the card first and back after; the board grows their filesystem to fill the partition.
#   --all      the whole sdcard.img: everything, the apps and their settings reset to the image's
# The apps partition is mostly empty (a 128 MB filesystem in 8 GB, grown on the board): only the part
# of the image with something in it is written, not gigabytes of zeros.
#   /dev/diskN the card; by default the one external disk there is (it asks before writing)
# (Without the card: base updates over USB, tools/board/deploy.py --base; docs/system.md, "Updates".)
set -e

all= uboot= relayout=
args=()
for a in "$@"; do
	case "$a" in
		--all) all=1 ;;
		--uboot) uboot=1 ;;
		--relayout) relayout=1 ;;
		-h|--help) sed -n '2,15p' "$0"; exit 0 ;;
		*) args+=("$a") ;;
	esac
done
DIST=${args[0]}
DISK=${args[1]}
[ -n "$DIST" ] || { sed -n '2,15p' "$0"; exit 1; }
[ -n "$all" ] && [ -n "$relayout" ] && { echo "--all or --relayout, not both"; exit 1; }
BOARD=$(cat "$DIST/board" 2>/dev/null || echo licheepi-nano)
need="sdcard.img boot.vfat rootfs.ext4 apps.ext4"
[ "$BOARD" = licheepi-nano ] && need="$need u-boot-sunxi-with-spl.bin"
for f in $need; do
	[ -f "$DIST/$f" ] || { echo "no $f in $DIST (is it a build's output folder?)"; exit 1; }
done
[ -n "$uboot" ] && [ "$BOARD" != licheepi-nano ] && { echo "--uboot: the $BOARD's U-Boot is on the boot partition, written anyway"; uboot=; }
echo "a build for: $BOARD$( [ -f "$DIST/display" ] && echo ", display: $(cat "$DIST/display")")$( [ -f "$DIST/usb" ] && echo ", USB: $(cat "$DIST/usb")")"

if [ -z "$DISK" ]; then
	disks=$(diskutil list external physical | sed -n 's|^\(/dev/disk[0-9]*\) .*|\1|p')
	n=$(echo "$disks" | grep -c . || true)
	if [ "$n" -ne 1 ]; then
		echo "found $n external disks${disks:+: $(echo $disks)}; say which is the card: $0 ... $DIST /dev/diskN"
		exit 1
	fi
	DISK=$disks
fi
case "$DISK" in /dev/disk[0-9]*) ;; *) echo "$DISK isn't a /dev/diskN"; exit 1 ;; esac
info() { diskutil info -plist "$1" 2>/dev/null | plutil -extract "$2" raw - 2>/dev/null || true; }   # (empty when there's no such disk or key)
[ "$(info "$DISK" Internal)" = false ] || { echo "$DISK is an internal disk: not touching it"; exit 1; }
size=$(info "$DISK" TotalSize)
[ "$size" -lt $((300 * 1024 * 1024 * 1024)) ] || { echo "$DISK is $((size / 1024 / 1024 / 1024)) GB: too big to be the SD card?"; exit 1; }
R=/dev/r${DISK#/dev/}

# where the image's partitions are (its partition table): start and length in bytes
part() { python3 -c 'import struct, sys; d = open(sys.argv[1], "rb").read(512); s, n = struct.unpack_from("<II", d, 446 + 16 * (int(sys.argv[2]) - 1) + 8); print(s * 512, n * 512)' "$DIST/sdcard.img" "$1"; }
read -r p3_off p3_len < <(part 3)
read -r p4_off p4_len < <(part 4)
MB=1048576
apps_size=$(stat -L -f %z "$DIST/apps.ext4")
for v in $p3_off $apps_size; do [ $((v % MB)) = 0 ] || { echo "the image isn't laid out in whole megabytes: $v"; exit 1; }; done
[ "$size" -ge $((p4_off + p4_len)) ] || { echo "$DISK is $((size / MB)) MB: the image needs $(((p4_off + p4_len) / MB))"; exit 1; }

# the apps partition: there, for --relayout, and no bigger than the image's
if [ -n "$relayout" ]; then
	have=$(info "${DISK}s3" IOKitSize)
	[ -n "$have" ] || { echo "the card has no apps partition to keep: flash the whole image (--all)"; exit 1; }
	[ "$have" -le "$p3_len" ] || { echo "the card's apps partition is $((have / MB)) MB, the image's $((p3_len / MB)): too big to move as it is"; exit 1; }
	[ $((have % MB)) = 0 ] || { echo "the card's apps partition isn't a whole number of megabytes ($have bytes)"; exit 1; }
elif [ -z "$all" ]; then
	# writing partitions on their own: the card must already have this layout (--relayout or --all once)
	for p in 1:boot.vfat 2:rootfs.ext4 4:rootfs.ext4; do
		part=${DISK}s${p%%:*}
		have=$(info "$part" IOKitSize || echo 0)
		need=$(stat -L -f %z "$DIST/${p#*:}")
		if [ -z "$have" ] || [ "$have" -lt "$need" ]; then
			echo "$part is ${have:-missing} bytes, ${p#*:} needs $need: the card is laid out for an older build (--relayout once: the apps are kept)"
			exit 1
		fi
	done
	have=$(info "${DISK}s3" IOKitSize)
	[ -n "$have" ] || { echo "the card has no apps partition: flash the whole image (--all) once"; exit 1; }
	[ "$have" -ge "$p3_len" ] || echo "(the card's apps partition is $((have / MB)) MB, this build's $((p3_len / MB)): --relayout once makes it bigger, the apps kept)"
fi

echo "The card: $DISK, $(info "$DISK" MediaName), $((size / 1000 / 1000 / 1000)) GB"
diskutil list "$DISK" | tail -n +2
if [ -n "$all" ]; then
	echo "Write the WHOLE image (everything on the card, including the apps' settings, is replaced)."
elif [ -n "$relayout" ]; then
	echo "Lay the card out again (the whole image), keeping the apps and their settings (${DISK}s3: copied off and back,"
	echo "into a $((p3_len / MB)) MB partition; the board grows them to fill it at its next start)."
else
	echo "Write the boot partition (${DISK}s1) and the base system to both slots (${DISK}s2, ${DISK}s4)${uboot:+, and U-Boot}; the apps (${DISK}s3) stay."
fi
read -r -p "Go ahead? [y/N] " ok
[ "$ok" = y ] || [ "$ok" = Y ] || { echo "nothing written"; exit 1; }

diskutil unmountDisk "$DISK" >/dev/null
if [ -n "$relayout" ]; then
	keep=$(mktemp -t licheepi-apps) || exit 1
	trap 'rm -f "$keep"' EXIT
	echo "copying the apps off the card"
	sudo dd if="${R}s3" of="$keep" bs=1m status=progress
	sudo chown "$(id -u)" "$keep"
	[ "$(stat -f %z "$keep")" = "$have" ] || { echo "the copy of the apps is the wrong size: nothing written"; exit 1; }
	want=$(shasum -a 256 < "$keep")
	diskutil unmountDisk "$DISK" >/dev/null
	echo "the partition table, U-Boot, the boot partition and slot A"
	sudo dd if="$DIST/sdcard.img" of="$R" bs=1m count=$((p3_off / MB)) status=progress
	diskutil unmountDisk "$DISK" >/dev/null
	echo "putting the apps back"
	sudo dd if="$keep" of="${R}s3" bs=1m status=progress
	diskutil unmountDisk "$DISK" >/dev/null
	got=$(sudo dd if="${R}s3" bs=1m count=$((have / MB)) 2>/dev/null | shasum -a 256)
	[ "$got" = "$want" ] || { echo "the apps read back differently: the copy is kept at $keep (write it to ${R}s3)"; trap - EXIT; exit 1; }
	echo "the apps are back, checked"
	echo "slot B"
	diskutil unmountDisk "$DISK" >/dev/null
	sudo dd if="$DIST/rootfs.ext4" of="${R}s4" bs=1m status=progress
elif [ -n "$all" ]; then
	echo "the partition table, U-Boot, the boot partition, slot A and the apps"
	sudo dd if="$DIST/sdcard.img" of="$R" bs=1m count=$(((p3_off + apps_size) / MB)) status=progress
	diskutil unmountDisk "$DISK" >/dev/null
	echo "slot B"
	sudo dd if="$DIST/rootfs.ext4" of="${R}s4" bs=1m status=progress
else
	# (sync: the last block padded with zeros to a whole 1k: the raw disk takes only whole blocks, and U-Boot's
	# size isn't a multiple of them; the padding falls in the gap before the first partition)
	[ -n "$uboot" ] && sudo dd if="$DIST/u-boot-sunxi-with-spl.bin" of="$R" bs=1k seek=8 conv=notrunc,sync
	# (unmounted again before each: writing to the whole disk makes macOS look at the card afresh, and it
	# mounts the FAT partition again, mid-flash: a write to a mounted partition fails part way)
	diskutil unmountDisk "$DISK" >/dev/null
	sudo dd if="$DIST/boot.vfat" of="${R}s1" bs=1m status=progress
	diskutil unmountDisk "$DISK" >/dev/null
	sudo dd if="$DIST/rootfs.ext4" of="${R}s2" bs=1m status=progress
	diskutil unmountDisk "$DISK" >/dev/null
	sudo dd if="$DIST/rootfs.ext4" of="${R}s4" bs=1m status=progress
fi
sync
diskutil eject "$DISK" >/dev/null && echo "done: the card can come out"
