#!/bin/bash
# Runs inside the build container for tools/build/build.sh (see there): the base system's build, done
# incrementally in a Buildroot tree that persists (/root/buildroot, a volume). WIFI=0|1,
# DEFAULT_APP, BOARD (licheepi-nano, or pi0w: the Pi Zero W, with PI_DISPLAY lcd|hdmi); the repository at
# /root/licheepi-nano; the images go to /images.
set -e
BR=/root/buildroot; EXT=/root/licheepi-nano; OUT=$BR/output
cd "$BR"

# (tools/build/build.sh seeds the volume from the base image before the first build)
[ -f "$BR/Makefile" ] || { echo "the build tree is empty: run tools/build/build.sh, which seeds it"; exit 1; }

if [ "${BOARD:-licheepi-nano}" = pi0w ]; then
	# The Pi Zero W (configs/pi0w_defconfig): the first build is a whole one (its toolchain, kernel and
	# U-Boot built: an hour or two); then, as the Nano's, what changed.
	BR2_EXTERNAL=$EXT make pi0w_defconfig >/dev/null
	STATE=$OUT/.input-hashes; touch "$STATE"
	hash_of() { (cd "$EXT" && find "$@" -type f 2>/dev/null | sort | xargs cat 2>/dev/null) | sha256sum | cut -c1-16; }
	redo() {
		local name=$1 clean=$2; shift 2
		local h; h=$(hash_of "$@")
		if [ "$(sed -n "s/^$name=//p" "$STATE")" != "$h" ]; then
			[ -d "$OUT/build" ] && echo "rebuilding $name (its inputs changed)" && eval "$clean"
			grep -v "^$name=" "$STATE" > "$STATE.tmp" || true; echo "$name=$h" >> "$STATE.tmp"; mv "$STATE.tmp" "$STATE"
		fi
	}
	redo linux 'rm -rf "$OUT"/build/linux-[0-9a-f]* "$OUT"/build/linux-custom' board/pi0w/linux.fragment configs/pi0w_defconfig
	redo busybox 'rm -rf "$OUT"/build/busybox-*' board/licheepi_nano/busybox.fragment
	redo uboot 'rm -rf "$OUT"/build/uboot-*' board/pi0w/uboot.fragment
	redo modinstall 'rm -rf "$OUT"/build/modinstall-*' package/modinstall
	redo python3 'rm -rf "$OUT"/build/python3-3*' configs/pi0w_defconfig
	redo tzdata-zones 'rm -rf "$OUT"/build/tzdata-* "$OUT"/build/host-tzdata-*' configs/pi0w_defconfig
	# (the firmware package puts config.txt in place: again each time, so its changes and the display's show)
	rm -f "$OUT"/build/rpi-firmware-*/.stamp_images_installed
	make
	rm -rf /images/*; cp -rL "$OUT"/images/* /images/
	echo "built (pi0w, display: ${PI_DISPLAY:-lcd}, USB: ${PI_USB:-device}): $(ls /images | tr '\n' ' ')"
	exit 0
fi

BR2_EXTERNAL=$EXT make licheepi_nano_defconfig >/dev/null
if [ "$WIFI" = 1 ]; then
	echo 'BR2_PACKAGE_ESP_HOSTED_NANO=y' >> .config
	echo 'BR2_LINUX_KERNEL_CONFIG_FRAGMENT_FILES="$(BR2_EXTERNAL_LICHEEPI_NANO_PATH)/board/licheepi_nano/linux/wifi.fragment"' >> .config
	echo 'BR2_PACKAGE_PYTHON3_SSL=y' >> .config
	echo 'BR2_PACKAGE_CA_CERTIFICATES=y' >> .config
	echo 'BR2_PACKAGE_BLUEZ5_UTILS=y' >> .config
	echo 'BR2_PACKAGE_BLUEZ5_UTILS_CLIENT=y' >> .config
	echo '# BR2_PACKAGE_BLUEZ5_UTILS_PLUGINS_NETWORK is not set' >> .config
	make olddefconfig >/dev/null
else
	rm -f "$OUT"/target/etc/init.d/S35wifi
fi
# no ssh server on the board (it used to come with WiFi; a package turned off leaves its files behind)
(cd "$OUT/target" && rm -rf etc/init.d/S50dropbear etc/dropbear usr/sbin/dropbear usr/bin/dropbearkey \
	usr/bin/dropbearconvert usr/bin/dbclient usr/bin/scp)
# the apps used to be packages installed into the root filesystem (harmless once they're gone)
(cd "$OUT/target" && rm -rf etc/init.d/S00splash etc/init.d/S99fbclock etc/init.d/S99vacation \
	usr/bin/fbclock usr/bin/vacation usr/lib/libvacfx.so etc/fbclock.conf etc/vacation.conf \
	usr/share/fbclock usr/share/vacation var/lib/fbclock var/lib/vacation \
	usr/lib/python3.*/site-packages/fbclock.pyc usr/lib/python3.*/site-packages/vacation*.pyc \
	etc/init.d/S40network)
# files the overlay used to have, under names it no longer uses (Buildroot copies the overlay in but never
# takes anything out): udhcpc's network time hook was "ntpd", whose `killall ntpd` stopped the new "ntp"'s ntpd
(cd "$OUT/target" && rm -f usr/share/udhcpc/default.script.d/ntpd)

# what Buildroot can't see changing: when these inputs change, start that package over
STATE=$OUT/.input-hashes; touch "$STATE"
hash_of() { (cd "$EXT" && find "$@" -type f 2>/dev/null | sort | xargs cat 2>/dev/null; echo "wifi=$WIFI") | sha256sum | cut -c1-16; }
redo() {   # redo NAME 'how to clean' INPUT...
	local name=$1 clean=$2; shift 2
	local h; h=$(hash_of "$@")
	if [ "$(sed -n "s/^$name=//p" "$STATE")" != "$h" ]; then
		echo "rebuilding $name (its inputs changed)"; eval "$clean"
		grep -v "^$name=" "$STATE" > "$STATE.tmp" || true; echo "$name=$h" >> "$STATE.tmp"; mv "$STATE.tmp" "$STATE"
	fi
}
redo linux 'rm -rf "$OUT"/build/linux-custom' board/licheepi_nano/linux configs/licheepi_nano_defconfig
redo busybox 'rm -rf "$OUT"/build/busybox-*' board/licheepi_nano/busybox.fragment
redo uboot 'rm -rf "$OUT"/build/uboot-*' board/licheepi_nano/uboot.fragment
redo bootscript 'rm -f "$OUT"/build/host-uboot-tools-*/.stamp_built "$OUT"/build/host-uboot-tools-*/.stamp_*installed' board/licheepi_nano/boot.cmd
redo esp-hosted 'rm -rf "$OUT"/build/esp-hosted-*' package/esp-hosted-nano
redo modinstall 'rm -rf "$OUT"/build/modinstall-*' package/modinstall
redo python3 'rm -rf "$OUT"/build/python3-3*' configs/licheepi_nano_defconfig      # (and wifi=, for its TLS)
redo tzdata-zones 'rm -rf "$OUT"/build/tzdata-* "$OUT"/build/host-tzdata-*' configs/licheepi_nano_defconfig   # (the zones, BR2_TARGET_TZ_ZONELIST: made by host-tzdata)
# linux-firmware's install is cheap and depends on the kernel config: always
rm -f "$OUT"/build/linux-firmware-*/.stamp_built "$OUT"/build/linux-firmware-*/.stamp_*installed

make
rm -rf /images/*; cp -rL "$OUT"/images/* /images/      # (files, not the folder: the Mac's shared folder keeps its own times)
echo "built: $(ls /images | tr '\n' ' ')"
