# WiFi

The Nano has no radio of its own: WiFi comes from an **ESP32 on its SPI bus**, running Espressif's
[ESP-Hosted-NG](https://github.com/espressif/esp-hosted-linux) firmware, so Linux sees an ordinary
`wlan0`. Used by the countdown apps (the ships' schedules, ride wait times) and for
network time, and for SSH in developer mode (keys only: [system](system.md), "Security";
`CLOCK_SERIAL=ssh://root@ADDRESS` for the board tools).

**Memory:** WiFi costs about 4 MB of the Nano's 32 MB (the network stack and `cfg80211` built into the
kernel, and the driver's buffers, none of it given back), and a countdown app's own process about
11 MB. They fit together with swap: a 32 MB file on the apps partition (`/apps/swapfile`, made at
the first boot by `S01swap`), which the kernel moves the countdown's idle memory to under pressure.
(Compressed memory, zram, was tried and measured worse here: the countdown's memory compresses only
about 1.2:1 with the allocator's overhead, so it left less memory free; it's in `S01swap`, off.) And the fetchers run briefly and exit (the cruise's
schedules, the castle's ride waits). The F1C200s (64 MB) on the protoboard ([hardware/protoboard](../hardware/protoboard)) needs
none of that. The kernel without WiFi is a separate build.

## Building and flashing

```sh
tools/build/build.sh --wifi --app castle       # -> build/images-wifi/ (its own build tree)
tools/board/flash_sd.sh build/images-wifi       # kernel and base system; the apps stay
```

The WiFi build adds `package/esp-hosted-nano` (the `esp32_spi` driver, `S35wifi`, wpa_supplicant), the
kernel options in `board/licheepi_nano/linux/wifi.fragment`, and TLS for Python (OpenSSL, the CA
certificates). Only the kernel differs between the two builds in a way that matters for memory, and
it can be swapped on its own over USB (copy `zImage` to the boot partition, `/dev/mmcblk0p1`).

**The ESP32's firmware** is built in Espressif's ESP-IDF container and flashed over the ESP board's
own USB port:

```sh
tools/wifi/build_esp_firmware.sh esp32         # (or esp32c3) -> tools/wifi/out/esp32/
tools/wifi/flash_esp.sh esp32                  # finds the ESP's port (any USB serial but the Nano's)
```

Its settings are in `tools/wifi/sdkconfig.nano` (SPI mode 2, handshake and data-ready pins,
and Bluetooth). The firmware version must match the driver's (`ESP_HOSTED_NANO_VERSION` in
`package/esp-hosted-nano/esp-hosted-nano.mk`; the build script checks out the same commit).

## Bluetooth

The WiFi image includes BlueZ and requests Bluetooth from ESP-Hosted at boot. Bluetooth HCI shares
the existing SPI wiring with WiFi. The ESP32 MiniKit supports Classic and BLE, and the ESP32-C3
SuperMini supports BLE.

After updating the Nano image and flashing the ESP32 firmware, check both radios from the Nano's
serial console:

```sh
ip addr show wlan0
cat /sys/module/esp32_spi/parameters/radio_service_active
bluetoothctl list
```

The active service should include `bt`, and `bluetoothctl list` should show a controller. To check
discovery, open `bluetoothctl` and run `power on` followed by `scan on` at its prompt. Run
`scan off` when finished.

During a fireworks show, the ESP32 advertises two MagicBand+ cues. Gold and warm white with vibration
pattern 2 starts at the opening and broadcasts for 34 seconds. Rainbow with vibration pattern 7
starts at 0:38 and broadcasts for 20 seconds, through the finale. Standalone bursts use the original
rainbow at pattern 3 in three three-second windows. Nearby bands can receive the advertisements
without pairing.
Use **Settings → Fireworks → Demo show**, then exit Settings, to try it. On a Nano that already
has the Bluetooth-enabled base, update the renderer and countdown over USB with
`uv run tools/board/deploy.py system countdown` in developer mode.

## Wiring (ESP32 D1 mini / MiniKit; see the device tree)

| Nano | | ESP32 | |
|---|---|---|---|
| PA0 | SPI1 CS (pull-up: the pin's internal one, or 10 k to 3.3 V) | IO15 | |
| PA1 | SPI1 MOSI | IO13 | |
| PA2 | SPI1 CLK | IO14 | |
| PA3 | SPI1 MISO | IO12 | |
| PE9 | handshake (interrupt) | IO2 | |
| PE10 | data ready (interrupt) | IO4 | |
| PE2 | reset | EN (the board's RST) | |
| GND | | GND | **essential**: a ground wire straight between the two boards |

The device tree (`board/licheepi_nano/linux/suniv-f1c100s-licheepi-nano-custom.dts`) names these for
the driver (`reset-gpios`, `handshake-gpios`, `data-ready-gpios`, `spi-max-frequency`).

**Checking the wiring on the device:** with no ESP32 answering, Settings > Device › WiFi › has **Check
wiring**: what the ESP32's driver has said since it last started (the kernel log), as one finding (no sign
of it at all; it signals but answers only zeros; it answers garbled) and the wires to check, by the ESP32
D1 mini's silkscreen names (its JTAG names for IO12-15: TDI MISO, TCK MOSI, TMS clock, TDO CS). **Try
again** restarts its driver (`S35wifi restart`: the ESP reset, wlan0 waited for) and checks again, or goes
on to the networks if it answers (`vacation_wifi.wiring_check`, `restart_esp`).

### The wiring test

When Check wiring isn't enough, flash the ESP32 with the **wiring test** firmware (its source, a small
ESP-IDF project, in `tools/wifi/wiretest/`) in place of its WiFi firmware:

```sh
tools/wifi/build_esp_firmware.sh esp32 --wiretest      # -> tools/wifi/out/wiretest-esp32/
tools/wifi/flash_esp.sh esp32 PORT --wiretest
```

Each of the ESP's six signal pins then plays its own rhythm: high, then low, for a prime number of
milliseconds (TDO/IO15 5, TCK/IO13 7, TMS/IO14 11, TDI/IO12 13, IO2 17, IO4 19), so no two can be confused;
it prints the table on its own USB serial too. On the Nano, Check wiring's **Wiring test** pauses the WiFi
(its driver stopped, the SPI controller unbound), listens on its six pins for two seconds through Linux's
GPIO character device (`/dev/gpiochip0`), and names what each heard: right, swapped (and with which), silent
(not connected) or garbled (touching another wire). Then it pulls the reset line (PCLK to EN) low a moment:
every rhythm stopping for the restart says that wire is right too. Afterwards the SPI controller is bound
again and the WiFi started (`apps/system/wiretest.py`). Flash the WiFi firmware back when it's all right.
The ESP32-C3's pins are to be added to the firmware's table (and `wiretest.py`'s) when the protoboard's C3
is wired.

## On the board

`S35wifi` starts it all in the background (`/var/log/wifi.log`): the driver, then wpa_supplicant; DHCP and
network time follow each time it connects ([events](system.md); DHCP's log is in `/var/log/messages`). Networks are saved in `/apps/data/wifi/wpa_supplicant.conf` (on the apps
partition, so flashing a new base system keeps them). To add one without typing
the password into anything that logs it:

```sh
wpa_cli -i wlan0 add_network                   # prints a number, say 0
wpa_cli -i wlan0 set_network 0 ssid '"My Network"'
read -s P; wpa_cli -i wlan0 set_network 0 psk "\"$P\""; unset P
wpa_cli -i wlan0 enable_network 0; wpa_cli -i wlan0 save_config
```

(or a countdown app's Settings > WiFi, on the touchscreen).

## What it took (if WiFi misbehaves, check these first)

- **Everything received was shifted by one bit** (`Drop invalid pkt: len=98 offset=280`, a header of
  49/12 shifted left). The Nano's SPI controller samples late unless told otherwise: on the sun8i-H3
  style controller (which the F1C100s's is) mainline Linux never sets the sample mode, and its reset
  default is the delayed mode meant for 24-40 MHz. Fixed by
  `board/licheepi_nano/linux/patches/0002-spi-sun6i-use-normal-sample-mode-at-low-clock-rates.patch`.
  Found with a logic analyser: MISO read on the falling edge gave the right header, on the rising
  edge exactly the wrong one.
- **Replies got lost** (command timeouts, a reply arriving one command late). The ESP ends a
  transaction at its last byte, and the Nano can take 50 µs to milliseconds more to release CS; an
  ESP that had armed its next reply meanwhile counted that late CS edge as a finished (empty)
  transaction. Fixed in the firmware: `CONFIG_ESP_SPI_DEASSERT_HS_ON_CS=y` (`sdkconfig.nano`).
- **Scans failed** (`Scan trigger failed: ret=-22`): the driver told cfg80211 it takes no extra scan
  data, and wpa_supplicant always adds some. Fixed by
  `package/esp-hosted-nano/0001-host-accept-and-ignore-scan-IEs.patch`.
- **The Nano couldn't reset the ESP** (EN stuck at 1.3 V): the D1 mini's USB auto-reset transistors
  fight any other driver of EN while its USB is connected. Power the ESP from a bench supply (USB
  unplugged) when the Nano drives its reset; flash it with USB connected, bench supply off. The
  protoboard's ESP32-C3 SuperMini has no such circuit (and no EN pin: reset by its load switch, or a
  bodge wire to its RST button).
- The driver's own reset pulse is 0.2-0.5 ms: enough for EN, far too short to power-cycle the ESP
  through a load switch (its capacitors keep it up); that would need a longer pulse in the driver.
