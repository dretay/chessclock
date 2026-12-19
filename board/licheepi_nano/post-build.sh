#!/bin/sh -e
# After Buildroot has filled the root filesystem:
# - the consoles: UART0 (ttyS0) and the micro-USB port as a USB serial port (ttyGS0: what the Mac sees,
#   see linux/linux_defconfig) each give a root shell straight away. Physical access is the trust: root
#   has no usable password (BR2_TARGET_ENABLE_ROOT_LOGIN off), so over the network only SSH with a key
#   logs in (the WiFi build, in developer mode: S50dropbear).
INITTAB="${TARGET_DIR}/etc/inittab"
sed -i -e '/getty.*ttyS0/d' -e '/getty.*ttyGS0/d' -e '/console shell/d' "${INITTAB}"
sed -i '/^# Put a getty on the serial port/a ttyS0::respawn:-/bin/sh # console shell (UART0)\nttyGS0::respawn:-/bin/sh # console shell (USB serial)' "${INITTAB}"
grep -q 'ttyGS0.*console shell' "${INITTAB}" || printf 'ttyS0::respawn:-/bin/sh # console shell (UART0)\nttyGS0::respawn:-/bin/sh # console shell (USB serial)\n' >> "${INITTAB}"
# - the root filesystem is read-only (boot.cmd's "ro", and no remount): what used to be written to it lives
#   on the apps partition instead. The random seed: /apps/data/system/seedrng (S00app makes the folder).
# no cron daemon (busybox.fragment): its start script, left by an earlier build with BusyBox's crond on
rm -f "${TARGET_DIR}/etc/init.d/S50crond"
# nor udhcpc's old network time hook (an earlier overlay's: now etc/events.d/20-ntp), left in the build tree
rm -f "${TARGET_DIR}/usr/share/udhcpc/default.script.d/ntp"

# - SSH (dropbear, S50dropbear from the overlay), in every board's build with a network: this one's WiFi
#   build and the Pis' (whose post-build.sh runs after this). Without dropbear (this one's build without
#   WiFi) its start script goes:
[ -x "${TARGET_DIR}/usr/sbin/dropbear" ] || rm -f "${TARGET_DIR}/etc/init.d/S50dropbear"
#   root's ~/.ssh on the apps partition (the root filesystem is read-only): SSH's authorized keys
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

# - the base system's version (board/licheepi_nano/VERSION: bumped for each base update; modinstall --base
#   installs only a newer one), and where bootslot mounts the boot partition (its uboot.env) for a moment
cp "${BR2_EXTERNAL_LICHEEPI_NANO_PATH}/board/licheepi_nano/VERSION" "${TARGET_DIR}/etc/base-version"
# - which board this is (modinstall, the app catalog and tools/board/deploy.py ask; the Pi Zero W's
#   post-build.sh, run after this one, says pi0w)
echo licheepi-nano > "${TARGET_DIR}/etc/board"
# - its name on the network, for both boards: "countdown" (udhcpc gives it to the router, which may name the
#   device by it: http://countdown.home/, the web remote, S60webremote). Here rather than the defconfigs'
#   BR2_TARGET_GENERIC_HOSTNAME, which builds the kernel and Python again; another name for one device:
#   /apps/data/system/hostname (S00app)
echo countdown > "${TARGET_DIR}/etc/hostname"
sed -i -e 's/^\(127\.0\.1\.1[[:space:]]\+\).*/\1countdown/' "${TARGET_DIR}/etc/hosts"
mkdir -p "${TARGET_DIR}/mnt/boot"

# - the time zone (Settings > Device > Time zone): /etc/localtime leads to a link on the apps partition,
#   which S00app makes (New York) and Device settings change. (Without the partition: UTC.)
ln -sfn /apps/data/system/localtime "${TARGET_DIR}/etc/localtime"
rm -f "${TARGET_DIR}/etc/timezone"

mkdir -p "${TARGET_DIR}/etc/default"
echo 'SEEDRNG_ARGS="--seed-dir=/apps/data/system/seedrng"' > "${TARGET_DIR}/etc/default/seedrng"
