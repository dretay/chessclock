# The frame on an ESP32-P4 with a 10.1" screen

The frame's apps as firmware, on the Guition **JC8012P4A1**: an ESP32-P4 board behind a 10.1" 1280x800 touch panel.
The apps are the same C as on the frame (`kit/`, `apps/*/c/`, `apps/countdown/c/`); only `main/` is this board's.

> **Not yet run on a board.** It was written before the board came. Both builds link, and every app has been drawn
> through the firmware's own frame code on a Mac (`tools/check.sh`). The panel, touch, clock chip, backlight, flash and
> speed are untested, and so are the WiFi, Bluetooth, the web remote and updates: see [When the board comes](#when-the-board-comes).

## What's in it

| | |
|---|---|
| Countdowns | cruise, castle, epcot, universal, new-york-city, backpacking |
| Kids' apps | antfarm, aquarium, build, butterfly, chess, cubes, earth, marbles, origami, pinball, planetarium, sky, tree, voxel, wacky |
| Screens | between countdowns: the parks' wait times, the weather, the cruise's fleet map. Without WiFi, their examples, as on the frame |
| WiFi | the time from the network, the screens' data, where the Space Station is (earth) |
| Settings | press and hold for 2 s: the app's own, Device (date, time, zone, WiFi, brightness) and Apps (choose another: it restarts) |

| MagicBand+ | the fireworks' cues, over Bluetooth |
| Remote | the screen in a browser, presses on it, and the Mac previewer's live controls |
| Updates | by itself at night, or Settings > Apps > Updates |

There's no Get apps: the apps are part of the firmware, so a new one comes with an update. No sound (no app makes any yet).

## The board

ESP32-P4 (two cores), 32 MB of PSRAM, 16 MB of flash; an ESP32-C6 for WiFi, over SDIO; a JD9365 panel
on two MIPI-DSI lanes; GSL3680 touch; an RX8025T clock chip, kept going by a **CR1220** in the board's holder.
The pins are in `main/board.h`.

It comes in variants that need different firmware:

* **The chip: v1.x or v3.x.** A build for one doesn't start on the other, so there are two: `build-v1/` and `build-v3/`.
  `tools/flash.sh` asks the chip and takes the right one.
* **The panel: old or new** (a date code on the back of the case: up to 2627, or from 2628). They need different start-up
  commands, and can't be told apart by the firmware. It guesses new on a v3 chip and old on a v1; if that's wrong, the
  command `panel old` or `panel new` changes it, and it's kept.

## WiFi

Press and hold, Device, WiFi: tap the network, type its password. (WiFi is joined as soon as Join is pressed; Cancel on
the Device page doesn't undo it.) Or in the log, `wifi NAME<tab>PASSWORD`. A hidden network: only the second way.

**The password is kept as typed**, in the board's flash, not encrypted: anyone who has the board can read it. (The
frame keeps only its hash.) `Forget` removes it from the settings, though flash may hold old bytes until they're reused.

The C6 runs its own firmware, ESP-Hosted's, which comes on it from the factory. The version it has is in the log at the
start (`wifi: the C6's firmware is ...`). If it doesn't answer, everything else still works.

## The first start

It asks for five targets to be touched (the touch screen's calibration, kept in NVS), then for a network (Back skips it).
The command `calibrate` asks again. Without one, the first board's is used: the touch controller's axes turned out to be
the screen's, not swapped as the driver this was taken from says.

## The room's light

Device settings > Display > Night and brightness: **By the room** sets the night (dim, for the apps that change at night)
and the brightness from the camera, instead of the clock's night hours. Off at first. While it's on, the camera is started
every 2 seconds, for a tenth of a second or so; the pictures are only added up (exposure and gain moved until it's mid-grey: the
sensor has no exposure control of its own), never kept or sent, and the web remote has nothing of it. Not asked for 3
minutes, it stays off. Without a reading (no camera, not measured yet) it's the clock's.

What dark and bright are was measured on the first board (`kit/kit.c`, ROOM_*): all the lights on +3.6 stops, a dim room
-0.4, a finger over it -2.0, the lights off -2.8. Night is below -1.8, day again above -1.0, each once it's lasted 4
seconds (two measurements: someone passing isn't night), and the screen follows in half a second: the lights off in a
bedroom, it's dim within about 5 seconds. The brightness goes from the night's at -2.5 to the day's at +2.5. The commands `light` (and measuring, for 3
minutes) and `light grid` (the next picture as 16 x 9 numbers) show what it sees.

The camera's driver (`components/ov02c10`) is Guition's, Apache-2.0: see its README.

## The web remote and the Mac's controls

`http://ADDRESS/` (its address is on the WiFi page) shows the screen, and clicks on it are touches. **Anyone on the same
network can do that, with no login**, as on the frame; typing a WiFi password shows it there too. The command `web off`
turns it off.

The Mac previewer's Controls (`uv run tools/preview/preview.py`, Remote) work with it over the same connection, once it's told where:

```sh
uv run tools/preview/esp_board.py http://ADDRESS     # saved; used when no other board is plugged in
```

The time of day, fireworks, the show, birds and so on are the countdowns', as on the frame. "Remote Software" shows the
board's own screen too: this firmware doesn't send its drawing.

## Updates

The firmware is in flash twice. An update goes to the copy that isn't running, after its signature is checked (the frames'
keys: `trusted.keys`), and is tried: it's kept once it has run for a minute and reached the catalog. If it crashes first, or
hasn't in 10 minutes, the old one is back and that version isn't installed by itself again.

## One app's pictures at a time

Only the chosen app's pictures are on the board (with every app's icon, for the Apps page). Choosing another restarts
the board into "Getting the pictures": its pictures are fetched over WiFi (the cruise's, the largest, take about half a
minute), checked against the ids the firmware was built knowing, and then it starts. The same happens after an update,
whose pictures may have changed. Turned off part way, it goes on at the next start; with no WiFi there, the page offers
the app whose pictures are still there.

They come from the catalog (`"pictures"`, by id, every one ever published), or from `PACKS_URL` in `device.conf`. Before
anything is published, serve them from the Mac:

```sh
tools/serve_pictures.sh                 # then, in tools/log.sh: pictures http://THE_MAC:8765/   (pictures off: the catalog)
```

To publish one: a higher number in `VERSION`, both builds, then

```sh
tools/publish.py --out /tmp/look      # what would be published, signed, in a folder: nothing is sent
tools/publish.py                      # to the frames' catalog on GitHub; it asks first
```

Nothing has been published yet, so until then the page says "nothing's been published for this board yet". The touch
controller's firmware isn't in what's published (it has no licence): `tools/flash.sh` writes it to a partition of its own.

## The C6's firmware

MagicBand+ needs Bluetooth in the C6's firmware. Whether what the board comes with has it isn't known. If the log says
`MagicBand+: Bluetooth doesn't work`:

```sh
tools/build_c6.sh                     # ESP-Hosted's own, with Bluetooth, of the version used here
tools/flash.sh --c6                   # everything, and that beside it
tools/log.sh                          # then type: c6 update
```

It's sent over the connection WiFi uses, so it needs WiFi to work already. **If it went wrong, the C6 might need flashing by
wire**, so only do this if it's needed.

## Building and flashing

On the Mac: Apple's `container`, with the `espressif/idf:v6.1` image, and `uv`. From `esp32/`:

```sh
tools/build.sh v3        # or v1: the firmware and the assets  -> build-v3/
tools/flash.sh           # both, over USB (--app: the firmware only; PICTURES=castle: whose, the cruise's if not)
tools/log.sh             # the log, and commands (Ctrl-] ends it)
```

Use the USB-C port marked `USB_UART`. `PORT=/dev/cu....` picks the serial port if there are several. If the chip
doesn't answer, hold BOOT while plugging it in.

The first build fetches the touch controller's firmware from the maker's published code into `third_party/`
(`tools/fetch_deps.sh`, checked against a known SHA-256). It has no licence, so it isn't in this repository.

Commands, typed into the log:

| | |
|---|---|
| `stats` | frame rate, how busy, drawing time, free memory, the stack's spare (also every 10 s) |
| `app NAME` | another app: `app pinball` |
| `now 2026-12-24 18:30` | set the clock, local time |
| `hold`, `tap X Y` | a press held, for Settings; a tap (in 800x480) |
| `wifi` | how the WiFi is; `wifi NAME<tab>PASSWORD` joins, `wifi forget` forgets |
| `touch` | what the touch controller says, and where |
| `light`, `light grid` | the room's light, from the camera (above) |
| `detail on`, `detail off` | a countdown scene's detail at the panel's size, or as it was (Sharper scenes) |
| `pictures URL`, `pictures off` | where another app's pictures come from: a folder (`tools/serve_pictures.sh`), or the catalog |
| `calibrate` | the touch screen calibrated again (the board restarts) |
| `update` | look for a newer version; again: install it |
| `web off`, `web on` | the web remote |
| `c6 update` | the C6's firmware (above) |
| `flip` | the picture the other way up |
| `panel old`, `panel new` | which panel it is |

## When the board comes

In this order, as each step needs the one before:

1. **Put a CR1220 in** (the clock forgets the time without power otherwise).
2. **`tools/flash.sh`**: note the chip revision it prints.
3. **`tools/log.sh`**: the app's name, the revision and the free PSRAM should come first. If the log works but the screen
   stays black or is garbled, try `panel old` or `panel new`.
4. **The picture**: the right colours (red not swapped with blue), the right way up (`flip`), no tearing or flicker.
5. **Touch**: hold for 2 s, then press the buttons in the corners. If they land elsewhere, it's the touch's range in
   `main/touch.c`: it was measured by others, with a slightly different touch firmware from the one loaded here.
6. **`stats`** in `aquarium` (it redraws most of the screen) and `cruise`. `THE PANEL NOT SCANNING` means that the
   display stopped taking frames.
7. **The clock**: set it, take the power away for a minute, look again.
8. **WiFi**: the log should give the C6's firmware version within a few seconds of the start. Join; `wifi: the time is
   the network's` should follow. Then in `castle` or `new-york-city`, the screens' data should come in a minute or so
   (`fetch: ... bytes of its stack never used`: more than 1500, or give it more in `main/fetching.c`).
9. **The web remote**: the address in a browser. If the colours are wrong there but right on the panel, it's the JPEG
   encoder's byte order (`main/web.c`).
10. **MagicBand+**: a countdown's Settings, Fireworks, tap a band effect: the log says `Bluetooth is ready`, and a band nearby
    lights up.
11. **An update**: before relying on it, publish one and watch it through, with the USB cable in.
12. **Every app**, for a few minutes each, watching the free memory and the stack.

## How it works

* **The picture** (`main/frame.c`): apps draw 800x480, which is shown 1.6 times the size, 1280x768, with 16 black rows
  above and below. 5x5 of the app's pixels are exactly 8x8 of the panel's, so the screen is scaled in such tiles, and
  only those that changed. The chip's own scaler works in sixteenths and can't do 1.6.
* **The two cores**: the app on one, the scaling on the other. The panel has two buffers, shown in turn.
* **The panel is upright** (800x1280) and the frame lies on its side, so the scaling turns it too.
* **Apps** (`apps.cmake`): each is linked into one object with only its `main` visible, as they share names. Their
  variables are in PSRAM. One runs at a time; changing it restarts the chip.
* **Assets** (`tools/make_assets.py`, `main/assets.c`): the scenes, the apps' pictures and icons, compressed, in their own
  flash partition, unpacked into PSRAM when an app wants them. The fleet map's tiles are JPEGs (7 MB otherwise). One app's
  are there at a time (`build-v3/packs/APP.bin`); `assets.bin` has them all, for the checks on the Mac.
* **WiFi** (`main/wifi.c`) has a task of its own: the app never waits for it. `main/wifi_page.c` is its page.
* **Bluetooth** (`main/band.c`): an advertisement is six commands to the C6's controller, so there's no Bluetooth stack.
* **Updates**: `main/release.c` is what to trust and where it goes (the same code on the Mac, for `tools/check_update.sh`),
  `main/update.c` when, and the flash. The firmware is built knowing every app's pictures' id (`assets_id.h`).
* **The screens' data**: `apps/countdown/c/fetch.c` does in C what the frame's Python does (`parks/waits.py`,
  `weather/fetch.py`, `ships/fetch.py`): change both. `main/fetching.c` runs it, and keeps the weather and the ships'
  schedules in NVS too, so they're there after a power cut.
* **Settings** are in NVS (`main/store.c`).

| Flash | | Used |
|---|---|---|
| `0x10000` | settings, the screens' data (nvs) | |
| `0x80000` | the touch controller's firmware | |
| `0x90000`, `0x410000` | firmware, twice, 3.5 MB each | 3.3 MB |
| `0x790000` | one app's pictures, 8.4 MB | 2.1 MB at most (the cruise's) |

With only one app's pictures there, an app has room for about four times what the cruise has now.

## Sharper scenes

The scene engine draws at 800x480 (its effects, water, cards), and the panel shows that 1.6 times the size. A countdown
app's scene also has its detail at the panel's 1280x768 (`detail.jpg`, from `tools/themegen/detail.py`: the scene made
again from its photo at that size, and how much brighter or darker each panel pixel is than the enlarged plate). `frame.c`
puts it on wherever a pixel is the plain background (the engine's `vfx_base`), not water, mixed for the time of day
(`countdown_port.c`). The windows' light too: the engine adds it to whole 800x480 pixels, so `light.jpg` says where it
goes at the panel's size (the glass, not the frames), and `frame.c` puts the light (the background less the engine's
`vfx_unlit`) there. The plates are dithered into RGB565 as they're loaded, or a night sky is bands. About 300 to 400 KB
of pictures an app; it costs next to nothing to draw, as only tiles that really
changed are drawn now. `detail off` in the log shows the scene as it was, to compare. The scenes' pictures are JPEGs (quality 90); their cards and the apps' pictures aren't.

The flip cards are drawn again at the panel's size from twice-the-size pictures (`detail.py --cards`), as they flip;
`cards off` shows the engine's, enlarged.

These sharper pictures (`detail.jpg`, `light.jpg`, `cards.jpg`, `cards_a.png`) are made from the scene, so a change in
the Scene Builder (a new photo, the windows, the card style) would leave them describing the old one. `detail.py` writes
`sharp.json` beside them (`tools/themegen/sharp_stamp.py`: a hash of the scene's own files and of `detail.py`), and
`make_assets.py` checks it every build: if the scene has changed since, it runs `detail.py` for that app first (about a
second); without the photo's work folder (`tools/themegen/work/APP/`, not in git) it leaves them out, with a warning,
and the board shows that app as the engine draws it, a little softer but never wrong. Commit the remade files with the
scene.

The pages are drawn at the panel's size too, so their words are sharp: the
kit's (Device settings, Apps, WiFi, touch calibration, updates: `k_fine` draws them 1.6 times the size, `frame.c` shows
them) and the countdown's Settings and the screens between countdowns (`fine_ui.c` makes each of the engine's calls
again on a 1280x768 picture, with its words from `ui_hi.bin.gz`: `tools/themegen/build_ui.py --scale 1.6`). They take
memory only while they're open (2 to 5 MB of PSRAM); if there isn't enough, the engine's page is shown as before.

## Checking without a board

```sh
tools/check.sh           # every app for 20 s, on the Mac: a picture of the panel from each in build-host/shots/
```

It builds the apps and the firmware's portable files (`frame.c`, `assets.c`, `countdown_port.c`) with the address and
undefined-behaviour sanitizers, and checks that what's drawn a change at a time is exactly the app's frame scaled whole,
that touches land on the pixel shown there, that Settings, Device and Apps open and close, that a WiFi password can be
typed (the WiFi itself is a pretend one), and that the screens are drawn.

```sh
tools/check_fetch.sh     # the C fetchers against the Python ones, on the same pages: the same files out?
```

```sh
tools/check_update.sh    # an update published to a folder, then installed by the board's own code, the flash two files; the
                         # power cut part way; everything that has to be refused (needs both builds)
../.venv/bin/python host/check_previewer.py      # the Mac previewer's side, with a stand-in for the board
```

## Next

1. Bring it up on the board (above) and measure.
2. Apps drawn at 1280x800 rather than scaled.

## Sources

The board's details came from others' work: the maker's code
([profi-max/JC8012P4A1_BSP_ESP32P4](https://github.com/profi-max/JC8012P4A1_BSP_ESP32P4)), chipguyhere's
[display](https://github.com/chipguyhere/JC8012P4A1C_display) and
[board](https://github.com/chipguyhere/JC8012P4A1C_board) notes (MIT; the touch driver follows theirs), and ESPHome's
panel tables ([13241](https://github.com/esphome/esphome/pull/13241),
[17457](https://github.com/esphome/esphome/pull/17457)).
