# The countdown on an STM32F746 (experiment)

The question: could the countdown run on a microcontroller, like Nintendo's Alarmo (an STM32H730), instead of
a Linux board? To find out, this folder ports it to the **STM32F746IGT6**, a 216 MHz Cortex-M7 with 320 KB of
RAM. That chip is older and slower than an H7, so whatever runs well here runs well on an H7.

Two firmwares:

* **`APP=clock`:** the first stage, one flip-clock screen redone in C with LVGL, to measure the drawing cost.
* **`APP=cruise`** (or any countdown app: castle, epcot...): the real thing. The frame's own countdown, the same C
  the frame runs (`apps/countdown/c/`, on `kit/`, drawing with `apps/system/fx/vacfx.c`), on the kids' firmware
  (`src/kids/`). It covers:
  * the living scene, the flip cards and fireworks;
  * touch, and Settings (press and hold for 2 s), the frame's pages;
  * the chip's real-time clock, and settings saved in flash.

  Any app whose picture is a scene can be loaded: cruise, castle, epcot, universal, new-york-city and
  backpacking. Each one is a "scene pack" that tools on the Mac make from the app's own files.

## Hardware

| Part | Notes |
|---|---|
| Waveshare **Open746I-C** | Core746I module: STM32F746IGT6, 8 MB IS42S16400J SDRAM, 8 MHz and 32.768 kHz crystals |
| Waveshare **7inch Capacitive Touch LCD (F)** | 1024x600, GT811 touch controller, on the board's FFC LCD connector |
| A SEGGER **J-Link** | on the board's 20-pin JTAG/SWD header; it flashes, loads the scene packs and carries the log |
| 5 V power | the board's own power input (the J-Link doesn't power it) |

The board has no battery on the clock's backup supply (VBAT): the time survives a reset but not a power cut.

## Software on the Mac

* **[STM32CubeCLT](https://www.st.com/en/development-tools/stm32cubeclt.html):** the scripts find
  `arm-none-eabi-gcc` and `gdb` in `/opt/ST/STM32CubeCLT_*`.
* **[J-Link Software](https://www.segger.com/downloads/jlink/):** `JLinkExe` and `JLinkGDBServerCLExe`, on
  `PATH` or in `/Applications/SEGGER`.
* **CMake and Ninja:** `brew install cmake ninja`.
* **The repository's Python:** `tools/setup.sh` at the top of the repository, used for the scene packs.

`tools/build.sh` runs `tools/fetch_deps.sh` the first time. It fetches ST's CMSIS and HAL, SEGGER RTT and
LVGL 9.6 (pinned versions) into `third_party/`.

## Flashing the cruise countdown

All commands run from `stm32/`. Wire the J-Link to the board and power both, then:

```sh
# 1. the firmware: build, then write it to the chip's flash (it stays there)
APP=cruise tools/build.sh                 # -> build-cruise/cruise.bin (must stay under 256 KB: checked)
APP=cruise tools/flash.sh                 # J-Link: load, verify, reset, run

# 2. the scene: make the app's scene pack, then load it
uv run python tools/make_scene_pack.py ../apps/cruise build-cruise/cruise.pack   # (from the repository's top: no path needed)
tools/load_pack.sh build-cruise/cruise.pack
```

After step 1 the panel stays black, and the log says "waiting for the scene pack" until step 2 loads it.
`load_pack.sh` does two things, then restarts the chip:

* it writes the biggest read-only files that fit (`cruise-flash.bin`, up to 256 KB: the Settings text) into the
  chip's flash, where they stay;
* it writes the rest (`cruise.pack`, up to 4.1 MB: the pictures) into SDRAM.

The countdown starts a moment after the restart.

**Another app.** Build its firmware (`APP=epcot`: the same code, with its name), flash it, then make its pack
and load it:

```sh
APP=epcot tools/build.sh && APP=epcot tools/flash.sh
uv run python tools/make_scene_pack.py ../apps/epcot build-epcot/epcot.pack
tools/load_pack.sh build-epcot/epcot.pack
```

**After a power cut,** SDRAM is empty: reload the pack. `FLASH=0` skips rewriting the part that is still in
flash:

```sh
FLASH=0 tools/load_pack.sh build-cruise/cruise.pack
```

**Re-flashing the firmware** (step 1) leaves the pack's flash part and the saved settings alone, because
they're in other flash sectors. It does restart the chip, which reads the SDRAM pack again; that pack is
still there unless the power went off. A kids' firmware is bigger, and writes over the flash part: load the pack
again after one.

### Using it

* **Press and hold the screen for 2 s.** A bar fills under the cards, then Settings opens. It has:
  * **the trip's date;**
  * **Device ›:** today's date and time, which sets the clock;
  * **Fireworks ›:** random bursts, a nightly show, both or off; how often; the show's time; "Demo show";
    MagicBand+ (its page shows, but nothing here can reach a band);
  * **Theme ›:** the app's own setting: the ship to follow, or the rides.

  **Save** keeps the changes in flash. Settings cancels by itself after 90 s untouched.
* **The clock** (UTC on the RTC; the zone is `device.conf`'s, else America/New_York) starts at 2026-12-13 17:00
  if it was never set or lost power. Set the real time in Settings › Device after every power cut.
* **Saved settings belong to the board, not to the app** (the same flash store as the kids' apps). After switching
  apps, set the date and theme again.

### The log, and commands

```sh
APP=cruise tools/log.sh        # the live log (RTT through the J-Link); type commands into it
APP=cruise tools/dump_log.sh   # what's new in the log, read from RAM: a fallback when log.sh shows nothing
```

Every 10 s the log shows frames per second, how busy the CPU is, the heap, and the time spent copying to the panel;
every minute the countdown's own line (its frames, the days to go, the engine's self-check). Commands
(`tools/rtt_send.sh "LINE"`, or typed into `log.sh`; the kids' firmware's, `src/kids/port.c`):

| Command | Does |
|---|---|
| `now 2027-02-15 15:50` | sets the clock (local time) |
| `hold` | a press held 2.2 s in the middle: opens Settings |
| `tap 400 240` | a tap at that point (800x480) |
| `stats` | the timings now |

### Where things are

| Memory | Holds |
|---|---|
| flash `0x08000000` | the firmware, at most 256 KB (sectors 0-4) |
| flash `0x08040000` | the scene pack's flash part, up to 256 KB (sector 5) |
| flash `0x08080000` | the saved files: settings, device.conf (sectors 6 and 7, used in turn: `src/kids/store.c`) |
| SDRAM `0xD0000000` | the 800x480 frame (bank 0), then the heap: the blended scene, the engine's work (~1.6 MB of 2) |
| SDRAM `0xD02C0000` | the scene pack, up to 4.1 MB |
| SDRAM `0xD06D4000` | the panel's 1024x600 RGB565 buffer (uncached) |

A pack (format `VPK1`) holds the day, dusk and night pictures as RGB565, the water and mask, the window lights,
and the cards pre-scaled. With them come the app's own files, as on the frame: `app.json`, the scene's
`theme.json`, `defaults.conf` and the runtime's `countdown.conf`; and `ui.bin.gz`, the system's pre-drawn text cut
to every font's characters and the countdown's own words (225 KB; the rest is drawn a character at a time).

## How the countdown port works

* **The engine is unchanged in what it draws.** Builds with `VACFX_MCU` and `VFX_PIX16` change only three
  things:
  * it keeps 16-bit (RGB565) pixels throughout, which halves memory traffic;
  * it reads files from the pack, not a filesystem;
  * it reports which rows changed instead of writing to a Linux frame buffer.

  The Linux build stays 32-bit and draws byte for byte as before; `tools/test/check.py` compares all the
  renders.
* **The countdown is the frame's** (`apps/countdown/c/`): what differs by platform is behind its port
  (`cd_port.h`). Here that's `src/countdown/port.c`: the pack lookup (files by name), the engine's frame, and no
  screens between countdowns, MagicBand+ or live controls. The rest (clock, touch, the flash store, the log, the
  copy to the panel, `malloc` in SDRAM) is the kids' firmware's (`src/kids/`).
* **No tearing.** The engine draws into its own frame. Each frame, only the changed rows are copied to the
  panel buffer, and only once the panel's scan-out is clear of them.
* **800x480 stretched to 1024x600** during that copy:
  * **across:** the CPU converts 25 source pixels to 32 panel pixels at a time, with constant weights,
    into a 4-row ring in fast internal RAM;
  * **down:** the DMA2D blends the two ring rows around each panel row.

  About 24 us per panel row, for the changed parts only.
* **Touch:** the GT811 on a bit-banged I2C bus (PD12 and PD13, reset PD11, interrupt PD7). It's read only
  after its interrupt fires; reading at other times returns garbage.
* **The clock:** the RTC on the 32.768 kHz crystal, started only if it isn't already running.

Source: `apps/countdown/c/` (the countdown, Settings, the screens), `src/countdown/` (the pack and the port),
`src/kids/` (the firmware) and `src/hw/` (display, touch, RTC).

## Results

The cruise on the panel, 8 Dec 2026 (its own C port, before the frame's countdown replaced it):

| | |
|---|---|
| frames per second | 25 by day, 22-24 at night, about 18 while the light changes (dusk, dawn) |
| CPU busy drawing | 45-50% (Epcot: 25-31%) |
| copy to the panel | about 9 ms a frame: 380 rows, 190k pixels |
| firmware | 115 KB of the 128 KB allowed |
| SDRAM | full: the frame, a 1.6 MB heap, the 3.3 MB pack and the 1.2 MB panel buffer |

The frame's countdown on the kids' firmware, 14 Dec 2026, night: 22-25 fps, 76-78% busy; firmware 196 KB, RAM 209
KB; heap 1.6 MB of 2; packs 3.8 MB in SDRAM and 228 KB in flash.

The clock experiment, 7 Dec 2026 (LVGL; panel at 32 MHz, 37.5 Hz):

| | render only | on the panel |
|---|---|---|
| CPU busy, all cards flipping | 3-8% | 4-8%; 7-10% with a photo and 150 px Arvo digits |
| worst frame | 10 ms | 12 ms; 18 ms with photo and big digits; 78 ms for a full-screen draw |
| flash / RAM | 374 KB / 248 KB | 378 KB / 248 KB plus 1.2 MB of SDRAM |

What it took to get there:

* **Memory bandwidth, not the CPU, sets the pace.** The panel's scan-out alone reads about 46 MB/s from a
  16-bit SDRAM bus. Two changes did more than any code change:
  * turning on SDRAM read bursts, which took the copy from 54 to 34 us per row;
  * keeping the streams in different SDRAM banks.
* **8 MB of SDRAM is barely enough.** It fits only because the 16-bit engine needs half the memory, and the
  largest pictures live in the chip's flash.
* **About 40% of the screen changes every frame,** mostly the water. Copying only what changed is essential.

### The clock firmware (`APP=clock`)

```sh
tools/build.sh                     # render only: measures LVGL's drawing, no panel -> build/countdown.bin
tools/build.sh -DWITH_DISPLAY=ON   # on the panel: SDRAM, LTDC 1024x600 RGB565, DMA2D
tools/flash.sh
tools/log.sh
```

Photo background for it: `uv run python tools/make_bg.py [scene.rgb.gz|picture.png]`, then
`tools/load_bg.sh`, which loads it at 0xD0200000. The card digits are Arvo Bold 150 px, from
`tools/gen_fonts.sh`.

### The kids' apps (`APP=kids`, or one: `APP=cubes`)

```sh
APP=kids tools/build.sh            # several apps in one firmware (KIDS_APPS: cubes, antfarm, aquarium, origami, marbles)
APP=kids tools/flash.sh
APP=kids tools/dump_log.sh
APP=kids tools/rtt_send.sh "app antfarm"     # switch apps without the screen (the board restarts into it)
```

The same C as the frame (`apps/APP/c/`, on `kit/`). Settings has the kit's own Device settings (date and time, time
zone, day and night brightness) and, with more than one app, Apps: picking one saves it and restarts the board into
it. Each app is linked into one object that shows only its `APP_main`, so the apps' own names never clash, and with
several apps their variables go in SDRAM (`ld/stm32f746ig.ld`'s `.kids_apps`): together they're more than the 320 KB
of RAM. That costs nothing measurable (Ant farm runs 12 fps either way). The five apps make 370 KB of the 512 KB.
The RTC holds UTC; the zone is `device.conf`'s `TIME_ZONE`, its rules the kit's (`k_zone_offset`).

## Not done

* **Standalone running.** The pack lives in SDRAM and is lost at power-off. Keeping it needs permanent
  storage: a QSPI flash chip (16 MB, about $1) or a microSD card.
* **The screens between countdowns:** the ship map, ride waits and weather. They're in the countdown's C
  (`screens.c`), switched off here (`cdp_screens`): they need WiFi for their data, and the map room for its pictures.
* **WiFi:** none on this chip. It would take an ESP32 module as a coprocessor. So there's no catalog, no
  updates and no network time.
* **A coin cell on VBAT,** so the clock survives a power cut.
* **App pictures** on the Apps page (the names only: the 240x144 pictures would take 70 KB of flash each).

## ESP32: what this means for other microcontrollers

Research done alongside the port (estimates, not measured):

* **ESP32-S3 boards with a display** (800x480, 8 MB PSRAM, 16 MB flash, WiFi and touch built in, about $15-30
  with the panel) are the cheapest that could work.
  * **For:**
    * the panel matches the art, so there's no stretch;
    * the flash can be read in place, so the pictures stay there and free the RAM for two panel buffers
      (no tearing by design);
    * WiFi is on the chip.
  * **Against:**
    * PSRAM is slower than this SDRAM;
    * there's no 2D accelerator;
    * the RGB panel reads its buffer from PSRAM continuously.

  The estimate is 15-20 fps.
* **ESP32-P4** (two 400 MHz cores, up to 32 MB of faster PSRAM, a 2D accelerator, and an ESP32-C6 alongside for
  WiFi) is the comfortable fit. The whole cruise app, map included, would fit without the memory juggling
  done here. Boards like Elecrow's 7" 1024x600 cost about $70. Check the P4's chip revision before buying: v3
  is the production one.
* **Either way, only the port layer moves.** `port.c` and the display code would be rewritten for ESP-IDF,
  and the pack would go into memory-mapped flash; `vacfx.c` stays as it is.

**The conclusion so far:** ship on the Raspberry Pi Zero. Every app already runs there, with WiFi, the catalog,
updates and the web remote. A microcontroller would save roughly $10-15 a unit and bring an instant start-up
with no SD card to corrupt. But it means rewriting every app in C, which only pays off at thousands of units.
This branch is the evidence that such a cost-down can be done later, and the target for it: 16-32 MB of RAM
and a 2D accelerator.
