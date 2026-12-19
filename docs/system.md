# How the system works

**The SD card**: a base system, twice (two root slots, for updates: below), and, on a partition of their
own, the apps ([apps](apps.md)). The
base is a minimal Linux built with [Buildroot](https://buildroot.org) 2025.02 (the long-term series,
supported to March 2028) as a `BR2_EXTERNAL` tree (Buildroot itself unmodified):
`configs/licheepi_nano_defconfig`, `board/licheepi_nano/`, `package/`. Its own toolchain (GCC 13,
glibc, the 6.12 kernel headers) is built once in the base image; Python 3.12, OpenSSL 3.5,
wpa_supplicant 2.12, BusyBox 1.37.

**Kernel.** Mainline Linux 6.18 LTS. Mainline supports most of the F1C100s (SD card, DMA, I2C, PWM,
watchdog, audio, USB) but not its display, so [a patch](../board/licheepi_nano/linux/patches) adds
that, carried over from the [5.11 kernel fork](https://github.com/unframework/linux/commits/nano-5.11)
this project started on; another fixes the SPI controller's sampling (see [WiFi](wifi.md)). The
kernel config is cut down to what the apps use (no networking unless built with WiFi, no text
console, compiled for size), which leaves several megabytes more RAM than the old kernel did;
`STRICT_KERNEL_RWX` is off (it padded the kernel's sections to 1 MB each).

**Sound.** The chip's own audio codec (mainline's `sun4i-codec`, built in: card 0, "F1C100s Audio
Codec") drives the HPL and HPR pins, to a PAM8403 amplifier and one or two speakers
([protoboard](../hardware/protoboard/DESIGN.md), audio). The base system has `amixer` (its volume;
codecs start muted or quiet), `aplay` and `speaker-test` (alsa-utils: WAVs, a test tone) and `mpg123`
(MP3s, with its fixed-point decoder: the ARM9 has no floating point), about 1 MB in all. Playing an
MP3 takes well under 1 MB of memory; the decoding is the cost, on the same processor as the drawing.

**Device tree.** The [custom device tree](../board/licheepi_nano/linux/suniv-f1c100s-licheepi-nano-custom.dts)
builds on mainline's Lichee Pi Nano file and adds:

* the display pipeline and the 800x480 panel;
* a dimmable backlight: the backlight driver's enable pin (PE6) driven by PWM at 500 Hz;
* the I2C bus to the Nano's on-board NS2009 resistive-touch chip (PE11/PE12), with the pins'
  internal pull-ups on, since the board has none and the bus doesn't work without them;
* the micro-USB port as a USB device (a serial console for the development tools);
* the ESP32 on SPI1, for WiFi ([wifi](wifi.md)).

**Boot.** U-Boot is mainline (2025.01, whose `licheepi_nano_defconfig` has the board; it replaced
[a v2021.01 fork](https://github.com/unframework/u-boot/commits/2021.01-f1c100s) that no longer builds
with Python 3.12), set up ([`uboot.fragment`](../board/licheepi_nano/uboot.fragment)) to run `boot.scr`
straight away, loaded low in memory (mainline's own boot scan loads it at the top of the 32 MB, which
U-Boot keeps for itself: "would overwrite reserved memory", then it tries the network and stops at its
prompt, a white screen), without its usual 2-second countdown or a USB scan, and without checking for a
key press on the serial console (a serial adapter left wired to the board but unplugged makes noise that reads as
one, and the board stopped at U-Boot's prompt with a white screen). The kernel is LZ4-compressed,
which unpacks faster than gzip on this CPU, and boots `quiet`. The screen shows nothing until the
first startup script (`S00app`) puts up the current app's splash image, ready-made in the screen's
pixel format, using only shell built-ins (starting programs is slow on this CPU).

**The CPU clock** is 600 MHz, set at the start of boot by `S00app` (the F1C100s's own is 408 MHz;
600 ran cleanly in testing, and the countdown's log reports a `self-check` once a minute). For
another speed, set `CPU_MHZ` (a multiple of 24) in the device's settings, `/apps/data/device.conf`;
`setcpu MHZ` changes it until the next reboot, and `devmem 0x01C20000` shows it (24 MHz x (bits 8-12,
plus 1)).

**The time.** The board has no clock battery. Every few minutes the countdown saves the time on the
card (`/apps/data/system/clock`), and sets the clock back to it at the next start, so after a power cut
it's only behind by how long the board was off. With WiFi, network time puts it right: `ntpd`
(`pool.ntp.org`) starts each time there's a network (the `net.up` event, below: `/etc/events.d/20-ntp`;
started any earlier, it can't look up its servers and only tries again minutes later). Its event script, `/usr/sbin/ntp-event`, saves the time it gets on the
card too, and touches `/var/run/ntp-synced`, which Settings > Device › shows as "in step, checked
...". **The time zone**: `/etc/localtime` leads to `/apps/data/system/localtime`, a link to the
zone's file that `S00app` makes (New York) if it's missing, and Settings > Device › **Time zone**
changes (the zones in `BR2_TARGET_TZ_ZONELIST`; the list on the page is `ZONES` in
`apps/system/vacation_layout.py`). An app started afterwards uses the new zone; the countdown, which
runs Device settings in its own process, uses it at once.

**Events.** A small message bus tells programs what changed, much as Android's broadcasts do:
`event` ([package/eventbus](../package/eventbus)), with no daemon.

| event | when | sent by |
|---|---|---|
| `wifi.connected iface=wlan0` | joined a network (no address yet) | `wpa_cli -a`, from `S35wifi` (`/usr/sbin/wifi-event`) |
| `wifi.disconnected iface=wlan0` | lost it, or the WiFi stopped | the same |
| `net.up iface=... ip=... lease=new` (or `renewed`) | an address, its route and DNS servers are set | udhcpc's hook (`default.script.d/event`) |
| `net.down iface=...` | no way out to the network is left | the same, and `10-dhcp` |
| `time.synced` | the time was heard from the network (again every 11 minutes or so) | `ntp-event` |
| `time.unsynced` | the time servers stopped answering | the same |

So WiFi connecting leads to an address (`/etc/events.d/10-dhcp` starts udhcpc, or has it ask again: it
can't see the WiFi come and go), and that to the time (`20-ntp`). Three ways to listen:

- **a handler**: an executable in `/etc/events.d` (the base system's), run with the event and its values
  as arguments, in name order, one event at a time, stopped after a minute;
- **a running program**, such as an app's service: `event wait net.up 30` (returns at once if that's how
  things are already; exits 1 when the time's up), or `event listen net time | while read -r name rest; do ...`,
  which starts with how things are, then prints each event as it comes;
- **a look now**: `event get net`, or the one-line file `/var/run/events/state/net`.

`event send TOPIC.STATE [KEY=VALUE...]` sends one; any topic will do. An app should manage without `event`
too (`command -v event`): an older base system doesn't have it.

**Security.** No password logins over the network: root has no usable password. The WiFi build has an
SSH server (dropbear, `S50dropbear`) for the developer, keys only and only in developer mode: it starts
with a key in `/apps/data/system/ssh/authorized_keys` (the Mac's, built into the image by
`tools/build/build.sh --wifi`, or added over USB by `tools/board/ssh_setup.py`) and stops when developer
mode goes off; the build without WiFi has none. The consoles (UART0, and the micro-USB port as a USB serial port) give a root shell
straight away: whoever can plug a cable into the board can use it, as with any appliance. Apps install
only through `modinstall` with a trusted signature, or over USB by the developer; developer mode off
(Settings > Device ›, or `app lock`) goes further and runs only signed apps ([apps](apps.md)).
The web remote (below) is the exception: anyone on the same network can see the screen and touch it,
with no login, so whatever a finger can do there they can too.
`touch /apps/data/system/web-off` turns it off.

**The web remote.** `http://countdown.home/` (or the board's address) in a browser shows the screen, live,
and clicks and presses on it are touches, as the Mac's Remote Hardware does over USB ([tools](tools.md)).
`S60webremote` runs BusyBox's `httpd` on port 80, serving the system package's `web/` folder: the page,
`cgi-bin/screen` (an MJPEG stream from `fbgrab-jpeg -m`: a picture when the screen changes; the Pi
whole, up to 15 a second, encoded by its VideoCore's JPEG encoder (`/dev/video31`: 20 ms a picture
against 155 on its CPU, about 14 a second over its WiFi, 5 Dec 2026), the Nano half size and three, with
libjpeg; `?size=full` or `?size=half` to choose; fewer looks while the screen stays the same) and
`cgi-bin/touch` (into `/tmp/remote-touch`, which the apps read). The page sends presses over a WebSocket
instead once it's open: the package's `webtouch` (`fx/webtouch.c`, port 8081, which `cgi-bin/screen`
starts and which ends itself when no one has been connected for two minutes), one connection a viewer
rather than one a press, which on the Pi's lossy WiFi was most of a press's wait. So the page changes
with the system package, no reflash: `S60webremote` starts `httpd` again when a new `/apps/system`
replaces the one it was serving (a signed install renames the old one to `.old-system`), and when the
web folder first appears. The name: both boards are `countdown` on the network (udhcpc tells the router, which
names devices under its own domain: `.home` on many home routers); another for one device in
`/apps/data/system/hostname` (`S00app`, at the next boot).

**Updates.** The card has two root slots, A (partition 2) and B (partition 4), each a whole base
system with its own kernel and device tree in `/boot`, so the base system updates like an app, without
taking the card out: `tools/board/deploy.py --base` packs the build's `rootfs.ext4` (`tools/apps/pack.py
--base`: gzipped, about 21 MB) and signs it with the apps' key; on the board, `bootslot install` hands it
to `modinstall --base`, which checks the signature (against the trusted keys of the system that's
running: an update can't bring its own) and the package, refuses another board or a version that isn't
newer (`board/licheepi_nano/VERSION`, in `/etc/base-version`), unpacks it straight onto the slot not
running, and reads it back off the card to check it. Then that slot is tried at the next start
([`boot.cmd`](../board/licheepi_nano/boot.cmd), with U-Boot's environment in `uboot.env` on the boot
partition): once its app has run a minute, S99app runs `bootslot confirm` and it's the one that works;
three starts without that (a kernel that won't load, a panic, a hang the watchdog ends) and U-Boot goes
back to the other, the one that worked, and says so (`bootslot status`: "failed"). `bootslot` on the
board shows and changes all this.

**Automatic updates.** `S70autoupdate` starts the system package's `autoupdate loop`: once a night (a
random time from 2:00 to 5:00; at the next chance if two days have gone by without a check) it loads
the catalog and, if there's anything newer for this board, stops the app, updates the installed apps,
puts a newer base system in the other slot, then restarts the board (a new base) or the app. A base it
installed is kept only once it reaches the catalog within 10 minutes of the app starting (`autoupdate
confirm`, from S99app), else the board restarts and after three starts U-Boot goes back; that version is
then left alone (`skip_base` in `/apps/data/system/autoupdate.json`). Not while Settings or the picker
is open, nor with `AUTO_UPDATE=off` in device.conf (Get apps' Auto-update button, which shows the last
result). `/apps/system/autoupdate now` checks at once; the log is `/apps/data/system/autoupdate.log`. A card laid out by an older build (before the slots, or with the 128 MB apps partition) is laid out
again once, its apps kept: `tools/board/flash_sd.sh --relayout`. U-Boot and `boot.scr` aren't part of a slot: they change only by
flashing the card.

**Surviving power cuts and hangs.** The base system is mounted read-only (`ro` in the boot script's
kernel arguments, and nothing remounts it), so pulling the plug can't damage it; `rw` makes it writable
for changes by hand, `ro` (or a reboot) undoes that. What it used to write lives on the apps partition,
which stays writable (apps install while it runs): WiFi networks (`/apps/data/wifi`), the random seed
(`/apps/data/system/seedrng`); logs, `/tmp` and `/run` are in memory. The hardware watchdog
(`S01watchdog`: BusyBox's `watchdog`, fed every 4 s) reboots the board if the kernel hangs or the
system is too starved to run it (within 16 s), and `panic=5` reboots after a kernel panic; S99app
restarts an app that exits.

**The device's settings**, shared by every app: `/apps/data/device.conf` (touch calibration,
`DAY_BRIGHTNESS`, `NIGHT_BRIGHTNESS` (percent), `NIGHT_START`, `NIGHT_END` (HH:MM, default 21:00 to
07:00), `CPU_MHZ`, `CATALOG_URL`). Settings > Display in a countdown app sets the brightness and
calibrates touch; the chess clock's sliders set the brightness too.

**The apps** run as `/etc/init.d/S99app` starts them (`run`, restarted if it exits; and an
optional background `service`): [apps](apps.md).

**Memory.** The F1C100s has 32 MB, about 26 MB of it free for programs: the apps draw straight into
the framebuffer, never holding more of a screen than they must (the countdown runtime's drawing is
a small C library, `apps/system/fx/vacfx.c`, called from Python, which keeps only the day, dusk or
night picture the time of day is using). Python starts lean (`-S -OO`, and Settings, WiFi, the
picker load only when they're opened, in the app's own process). With WiFi too, it takes swap: a 32 MB
file on the apps partition (`/etc/init.d/S01swap`), used only under pressure ([wifi](wifi.md)). The
F1C200s (64 MB) is the protoboard's.

**USB power.** With the board's micro-USB port plugged into a computer, that also powers the board:
switching a bench supply off no longer resets it. A cable or adapter without the 5 V wire avoids it.
