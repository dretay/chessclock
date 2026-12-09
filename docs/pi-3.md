# The Raspberry Pi 3

The Pi Zero W's system ([pi-zero-w](pi-zero-w.md)) on a Raspberry Pi 3 B, B+ or A+: four 1.2-1.4 GHz
Cortex-A53 cores, 1 GB, WiFi and Bluetooth on the board, Ethernet on the B and B+. It runs 32-bit (ARMv7),
as Buildroot's `raspberrypi3_defconfig` does. Its Buildroot config is `configs/rpi3_defconfig`, the Pi
Zero W's with the Pi 3's kernel config (`bcm2709`), U-Boot (`rpi_3_32b`), device trees and boot files
(`board/rpi3/`) on top. Everything else (the boot through U-Boot and `bootslot`, the card's layout, WiFi,
SSH, the 40-pin panel's wiring, touch) is the Pi Zero W's, so its page holds for the Pi 3 too, except for
what's below.

## Building

```sh
tools/build/build.sh --board rpi3                    # the 7" panel on the GPIO header (DPI)
tools/build/build.sh --board rpi3 --display hdmi     # an 800x480 HDMI display
tools/build/build.sh --board rpi3 --display kippah   # Adafruit's DPI Kippah and its 7" panel
tools/board/flash_sd.sh --all build/images-rpi3      # the first time: the whole card
```

Its own build tree (`licheepi-out-rpi3-2025`) and its own compiler: the Pi Zero W's ARMv6 code would run
on it, but the Pi 3's is built for its own CPU, as each board's is. The first build is a whole one (an
hour or two). Images: `build/images-rpi3/`.

## What's different from the Pi Zero W

- **USB is always a host**: the Pi 3's USB sockets are its hub's, so a USB touch controller (the TFP401
  board's AR1100) plugs straight in, with no `--usb-touch` and no OTG adapter. There's no USB serial
  console.
- **The console** is the header UART (ttyS0: a 3.3 V USB-serial adapter, GND pin 6, its RX to pin 8, its TX
  to pin 10, 115200), which `tools/board/boardlib.py` uses when there's no USB console, or SSH (developer
  mode, as on the Pi Zero W: `build.sh` bakes in this Mac's key by default). With the LCD, pins 8 and 10
  are the display's: SSH only.
- **Ethernet** (3 B, 3 B+): `S36ethernet` asks DHCP for an address when there's an `eth0`; network time
  comes with the lease, as it does over WiFi. Settings > WiFi is still only about WiFi.
- **WiFi**: the 3 B has the Pi Zero W's chip (CYW43438, 2.4 GHz); the 3 B+ and 3 A+ have a CYW43455 (2.4 and
  5 GHz). Same driver, same firmware package.
- **Sound**: with HDMI, the headphone jack (`dtparam=audio=on` in `display-hdmi.txt`; HDMI's own sound is
  off, so the jack is the only card). With the LCD there's none: the jack is played through the PWM the
  backlight uses.
- **The CPU clock**: `ondemand` (`S11board`) up to 1.2 GHz (3 B) or 1.4 GHz (3 B+, A+). `CPU_MHZ` in
  `device.conf`, if set, caps it, as on the Pi Zero W.
- **Power**: a Pi 3 wants a 2.5 A supply; the firmware slows it down when the voltage sags (a lightning
  bolt in the corner of an HDMI screen).

## Apps and the catalog

Each app with compiled code in it (the system package, Cube school) is built for the Pi 3 with its own
compiler: `tools/board/deploy.py` asks the board and compiles for it, and `tools/apps/publish.py`
publishes it for each board, the Pi 3's as `ID-rpi3-VERSION`. So `publish.py` needs the Pi 3's build
tree too now (`tools/build/build.sh --board rpi3` once), as it does the Pi Zero W's. Base updates:
`deploy.py --base build/images-rpi3`; published as `base-rpi3-VERSION`, in the catalog's `bases`.

## Tried on the hardware

8 Dec 2026, a Pi 3 B with Adafruit's DPI Kippah and its 7" panel: boots through U-Boot and `bootslot`, WiFi,
SSH (the baked-in key), the panel at 800x480 with `--display kippah`'s settings (the `lcd` layout's colours
come out scrambled on the Kippah: its wiring isn't the padhi one), the AR1100 touch on USB found. Not yet:
the 3 B+ and A+, `--display lcd` on its own wiring, HDMI, Ethernet, sound, a base update into slot B.
