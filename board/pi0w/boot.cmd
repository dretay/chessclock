# Boots one of the card's two root slots (A: partition 2, B: partition 4), each a whole system: the
# kernel in its /boot. The same choice as the Nano's (board/licheepi_nano/boot.cmd: bootslot,
# bootslot_try, bootslot_tries, bootslot_failed in U-Boot's environment, uboot.env on the boot
# partition). The device tree is the Pi firmware's (the board's, with config.txt's overlays: the
# display), at ${fdt_addr}, set by U-Boot at each start: never saved (a saved one would be stale when
# config.txt changes), so it's taken out before any saveenv.
setenv fw_fdt ${fdt_addr}
setenv fdt_addr
if test -z "${bootslot}"; then setenv bootslot a; saveenv; fi
setenv boot_slot ${bootslot}
if test -n "${bootslot_try}"; then
	if test -z "${bootslot_tries}"; then setenv bootslot_tries 0; fi
	if test ${bootslot_tries} -lt 3; then
		setexpr bootslot_tries ${bootslot_tries} + 1
		setenv boot_slot ${bootslot_try}
	else
		setenv bootslot_failed ${bootslot_try}
		setenv bootslot_try
		setenv bootslot_tries
	fi
	saveenv
fi
if test "${boot_slot}" = "b"; then setenv boot_part 4; else setenv boot_part 2; fi
# video=: the display's picture as the countdown draws it, 800x480 at 32 bits (KMS would pick 16, and an
# HDMI screen's own size); D: HDMI on even when the screen doesn't say it's there (no HDMI with the LCD)
# 8250.nr_uarts=1: the header UART (the mini UART, ttyS0: a shell on it, board/pi0w/post-build.sh), which
# the firmware asks for itself when it starts Linux, but here U-Boot's command line replaces the firmware's
setenv bootargs console=tty3 quiet 8250.nr_uarts=1 loglevel=3 panic=5 rootwait root=/dev/mmcblk0p${boot_part} ro bootslot=${boot_slot} video=HDMI-A-1:800x480M-32@60D video=DPI-1:800x480-32@60 vt.global_cursor_default=0 logo.nologo
load mmc 0:${boot_part} ${kernel_addr_r} /boot/zImage && bootz ${kernel_addr_r} - ${fw_fdt}
reset
