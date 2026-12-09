# The Raspberry Pi Zero W

The same system as the Lichee Nano's (the countdown apps, Settings, signed apps, A/B base updates, the
USB serial console the tools use), on a Raspberry Pi Zero W: 512 MB instead of 32, WiFi and Bluetooth
on the board (no ESP32), a 1 GHz ARMv6 core with hardware floating point. Its board files are
`board/pi0w/`, its Buildroot config `configs/pi0w_defconfig`; most of the system is the Nano's
(`board/licheepi_nano/rootfs-overlay`, its post-build and post-image scripts), with the Pi's on top.
The Raspberry Pi 3 runs this same system: [pi-3](pi-3.md).

## Building

```sh
tools/build/build.sh --board pi0w                    # the 7" panel on the GPIO header (DPI)
tools/build/build.sh --board pi0w --display hdmi     # an 800x480 HDMI display
tools/build/build.sh --board pi0w --display kippah   # Adafruit's DPI Kippah (its touch on USB: --usb-touch implied)
tools/board/flash_sd.sh --all build/images-pi0w      # the first time: the whole card
```

Its own build tree (`licheepi-out-pi0w-2025`), seeded from the base image's Buildroot and downloads; the
first build is a whole one (its toolchain, the Raspberry Pi kernel and U-Boot are built: an hour or
two). Then, as the Nano's, only what changed. Images: `build/images-pi0w/`.

**The display** is only the boot partition's `display.txt`, a copy of `display-lcd.txt` or
`display-hdmi.txt` (both are on the card). The root filesystem is the same for both, so a base update
doesn't change it. To switch a card without rebuilding: on the Mac, copy the other file over
`display.txt` on its boot partition.

## How it boots

The Pi's ROM reads the FAT boot partition: its firmware (`bootcode.bin`, `start.elf`) reads
`config.txt`, applies the overlays it names to the board's device tree (`bcm2708-rpi-zero-w.dtb`:
the display, the USB port as a device, software I2C for the touch chip), then starts U-Boot
(`u-boot.bin`), which runs `boot.scr` (`board/pi0w/boot.cmd`): the Nano's choice of root slot (A or B,
`bootslot`), then the kernel from that slot's `/boot`, with the firmware's device tree. So the kernel
and its modules update with a base update; the firmware, the device tree and the overlays are the
card's, from when it was flashed (`flash_sd.sh` writes the boot partition each time).

The card: boot (FAT, 64 MB), slot A, the apps (8 GB), slot B: the Nano's layout, so `bootslot`,
`S00app` and the apps find everything where they do on the Nano.

## Wiring the 7" panel (`--display lcd`)

The 40-pin RGB panel, 18 bits (RGB666, as the Nano drives it): the "padhi" layout, which leaves GPIO 18
(hardware PWM: the backlight) and GPIO 26/27 (the touch chip's I2C) free. The panel's two lowest bits of
each colour (R0-R1, G0-G1, B0-B1) to ground.

| Signal | GPIO | Header pin | | Signal | GPIO | Header pin |
|---|---|---|---|---|---|---|
| PCLK (DCLK) | 0 | 27 | | G2 | 12 | 32 |
| DE | 1 | 28 | | G3 | 13 | 33 |
| VSYNC | 2 | 3 | | G4 | 14 | 8 |
| HSYNC | 3 | 5 | | G5 | 15 | 10 |
| B2 | 4 | 7 | | G6 | 16 | 36 |
| B3 | 5 | 29 | | G7 | 17 | 11 |
| B4 | 6 | 31 | | R2 | 20 | 38 |
| B5 | 7 | 26 | | R3 | 21 | 40 |
| B6 | 8 | 24 | | R4 | 22 | 15 |
| B7 | 9 | 21 | | R5 | 23 | 16 |
| backlight PWM | 18 | 12 | | R6 | 24 | 18 |
| touch SDA | 26 | 37 | | R7 | 25 | 22 |
| touch SCL | 27 | 13 | | 3.3 V | | 1, 17 |
| | | | | 5 V | | 2, 4 |
| | | | | GND | | 6, 9, 14, 20, 25, 30, 34, 39 |

- **Backlight:** the panel's LEDs need about 20 V at 20-40 mA: a boost driver (the Nano has one on its
  board, a PT4103) from 5 V, its enable/PWM input on GPIO 18. Brightness: `/sys/class/backlight`, as on
  the Nano (Settings' brightness and the night dimming work as they do there).
- **Touch:** the panel's four touch lines (pins 37-40: XR, YD, XL, YU) to an NS2009 (I2C address 0x48),
  powered from 3.3 V, on GPIO 26 (SDA) and 27 (SCL), each with a 4.7k pull-up to 3.3 V. It's software I2C
  (`config.txt`), which `S11board` makes `/dev/i2c-0`, where the apps look.
- **Timings** (`board/pi0w/display-lcd.txt`): the Nano's (33.26 MHz, 800x480; syncs active low). If the
  picture is shifted or sparkles, add `pixclk-invert` there; if red and blue are swapped, `bgr666-padhi`
  for `rgb666-padhi`.

## USB touch (`--usb-touch`)

For a touch controller on USB, as Adafruit's TFP401 HDMI-to-40-pin board has: the Pi's USB port is a
host instead of the Mac's serial port (`dr_mode=host` in `config.txt`). Wiring: the board's touch USB to
the Pi's **USB** port through an OTG adapter (micro-USB plug to USB-A socket); the Pi's power on **PWR**.
The apps take the first input device with absolute X and Y when there's no NS2009 (`EvdevTouch` in
`apps/system/vacation_touch.py`; it's looked for again every few seconds, so it can be plugged in later);
Settings > Calibrate touch calibrates it.

The console is then the header UART (a 3.3 V USB-serial adapter: GND pin 6, its RX to pin 8, its TX to
pin 10; a root shell at 115200, as the Nano's UART0), which `tools/board/boardlib.py` uses by itself when
there's no USB console: everything works over it, slower (about 11 KB/s against the USB port's 600+).

```sh
tools/build/build.sh --board pi0w --display hdmi --usb-touch
```

## SSH, in developer mode

Over WiFi, instead of a cable: an SSH server (dropbear, `S50dropbear`) that runs only while the board is
in developer mode (Settings > Device > Developer, or `app unlock`; it starts and stops within a few
seconds of that changing). Until a key is added, root's initial password, `root`, logs in; once one is,
keys only, no passwords (the password stays in the read-only `/etc/shadow`, but nothing takes it then:
the consoles are shells without a login).

**A key in the image** (the usual way): `tools/build/build.sh --board pi0w` builds this Mac's
`~/.ssh/id_ed25519.pub` (else `id_rsa.pub`) into the base image, or `--ssh-key PATH`'s; `S50dropbear` adds
it to the apps partition's keys at boot, so SSH is keys only from the first boot and the initial password
never logs in. `--no-ssh-key` leaves it out. `tools/apps/publish.py --base` refuses an image with a key in
it (`build/images-pi0w/ssh-authorized-keys` says so), since every board that installed it would let that
key in. The board is `countdown` on the network (`ssh root@countdown.home` on a router that names devices
under `.home`).

Without one, set it up once, over the WiFi (the address: Settings > WiFi) or the serial console:

```sh
tools/board/ssh_setup.py ADDRESS             # this Mac's ~/.ssh/id_ed25519.pub in, with the initial password
tools/board/ssh_setup.py                     # the same over the serial console
ssh root@ADDRESS                             # a shell
tools/board/deploy.py ...                    # any of the tools, and the previewer's Remote, over SSH
```

`ssh_setup.py` remembers the address (`~/.config/licheepi-nano/board-ssh`): the tools and the previewer's
Remote (hardware and software preview) use it by themselves when there's no USB or CP2102 cable (a cable
first: `boardlib.find_port`; `CLOCK_SERIAL=ssh://root@ADDRESS` picks one board). The previewer looks again
each time it connects, so it moves between the cable and the WiFi by itself.

The keys and the board's own host key are on the apps partition (`/apps/data/system/ssh`, root's
`~/.ssh`), so they stay across base updates; `flash_sd.sh --all` clears them, and the initial password
works again. In developer mode on a network you don't trust, add a key straight away. The tools drive the SSH
shell as they do the serial one (`boardlib.SshPort`), so everything works the same, as fast as the WiFi.

## An HDMI display (`--display hdmi`)

A 7" 800x480 HDMI display, or the same 40-pin panel on an HDMI driver board. The picture is 800x480 at
32 bits whatever the display says it can do (`boot.cmd`'s `video=` arguments), so a big monitor may not
show it. Its backlight is its own (no brightness setting). Touch: the NS2009 on GPIO 26/27, as above, or a USB touch controller (`--usb-touch`, above).

## What's different from the Nano

- **WiFi and Bluetooth** are always there: `S35wifi` (`board/pi0w/rootfs-overlay`) starts the board's
  own chip (brcmfmac, loaded by mdev); the networks, Settings > WiFi and network time are the Nano's.
  The WPA2 handshake is wpa_supplicant's, not the chip firmware's (`/etc/modprobe.d/brcmfmac.conf`:
  with the firmware's, it joined once and then stayed stuck, associated but with no link).
  The MagicBand+ works through BlueZ as it does with the ESP32.
- **No sound**: the Pi Zero has no audio output of its own (its PWM pins are the display's and the
  backlight's). With HDMI, a sound card might appear for the display; the apps are silent otherwise.
- **The CPU clock**: up to 1 GHz, as fast as it's needed: `S11board` sets the `ondemand` governor (the
  kernel's default, `powersave`, held it at 700 MHz). `CPU_MHZ` in `device.conf` (`setcpu`) is the most
  it runs at here (700 to 1000 MHz, in 100 MHz steps), not a clock to set as on the Nano. Measured on the
  board (3 Dec 2026, the cruise's daytime scene): 25 fps (the countdown's own limit), a frame drawn in
  13 ms (the sea's ripple 7.8, the copy to the screen 3.5), a third of the CPU; `-O3` changed nothing,
  and the ripple's time is its scattered reads, which the ARM1176's SIMD instructions don't help.
- **No swap**: `S01swap` makes none on a board with the memory.
- **The serial console** is the USB port's (ttyGS0). Use the port marked **USB** (not PWR) for the Mac,
  with a data cable (a charge-only one powers the Pi and shows nothing); it powers the Pi too. The
  header's UART (GPIO 14/15, pins 8 and 10) has U-Boot's messages; U-Boot needs it turned on
  (`enable_uart=1`), and with the LCD, Linux gives those pins back to the display.

## Apps and the catalog

The apps are the same files, except the system package's compiled parts (its drawing library, the
splash dots, the screen grabber), which are built for each board. The image has them built for the Pi.
`tools/board/deploy.py` asks the board which it is and compiles for it (in the Pi's build tree:
`tools/build/build.sh --board pi0w` once first). Base updates name their board: `modinstall` takes only
one for its own (`deploy.py --base build/images-pi0w`; published as `base-pi0w-VERSION`, in the
catalog's `bases`).

The catalog's compiled apps (the system package) are the Nano's: a Pi doesn't offer them (`catalog.py`,
`for_this_board`), and `publish.py` publishes apps only for the Nano. The Pi gets its system package
with its base system, until the catalog has an entry per board.

## Tried on the hardware

3 Dec 2026, `--display hdmi`: on an HDMI monitor and on Adafruit's TFP401 HDMI-to-40-pin board with an
800x480 panel: the countdown at 800x480, 32 bits (KMS), boots through U-Boot and `bootslot` (slot A
known to work), the USB console, WiFi (joined, network time). Not yet: the 40-pin panel on the GPIO
header (`--display lcd`), touch (no NS2009 wired), a base update into slot B, Bluetooth.

If the screen stays dark: no `uboot.env` on the card's boot partition after a start means U-Boot never
ran its script (it writes that file on the first start). U-Boot's messages are on the header UART at
115200 (a 3.3 V USB-serial adapter: GND pin 6, its RX to pin 8, its TX to pin 10).
