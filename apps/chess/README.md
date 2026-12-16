# Chess Clock

One of the [apps](../../docs/apps.md) (the first one: the project started as this clock): a
full-screen clock for the Lichee Pi Nano's 5" 800x480 touch screen.

![The chess clock](../../docs/clock.png)

* **Left:** a chessboard replaying famous games, one sliding move every 3
  seconds. Each game opens with its name and players between the two armies.
  The caption clears on the first move.
  Captured pieces arc off the board into the tray; a pawn promoting gets a
  gold ring burst; and when a game ends in checkmate, the beaten king topples
  over and a caption names the winner.
* **Right:** a walnut chess-clock case with the hour and minutes on two clock
  faces, and a felt tray holding the pieces each side has lost.
* **Every minute** the case's plunger dips and the minute face flips over
  like a split-flap display. **On the hour** a pawn marches up the hour face
  and promotes into the new hour.
* **Press and hold the screen** for two seconds for Settings - the plunger
  sinks while you hold, and Settings opens when it reaches the bottom, so a
  passing tap (or a curious child) can't change anything. A quick tap shows
  the game's name and players again. Settings has Device settings (the time,
  daytime and night-time brightness, turning the display upside down) and
  Apps, the system's. Brightness eases between the day and night levels over
  three minutes, like a lamp dimming.

It is one C program (`c/chess.c`, on the kit: `kit/`) drawing straight to the Linux framebuffer
(`/dev/fb0`) - no X11, Wayland or SDL - the same C that runs on the STM32 board (`stm32/`, `APP=chess`).
It starts in well under a second, and animations run at up to 30 frames a second. `fbclock.py` is the
Python it was ported from: the reference for how it should look, and what makes the boot splash.

## First boot

The image starts the chess clock unless it was built with `--app castle` (say; `app chess` on the board
switches to it). A chess knight splash appears within a few seconds, then the clock. **Set the
time:** press and hold the screen until Settings opens (two seconds: the clock's plunger sinks as you
hold, so a passing tap can't change anything; a quick tap shows the game's name instead), then
**Device settings**. Adjust the brightness there too (night runs 9 PM to 7 AM, with a gentle
fade between them), or turn the display upside down. Settings are kept on the SD card, so they
survive power cuts; the time itself doesn't (the board has no clock battery; a DS3231 module on the
touch chip's I2C bus would fix that).

![The settings screen](../../docs/settings.png)

## Files

The clock is an app ([docs/apps.md](../../docs/apps.md)) called `chess`:
`install.sh` lays it out in `/apps/chess` on the board (compiling the C with `$CC`), and its settings
and log are in `/apps/data/chess`.

| In this folder | | |
|---|---|---|
| `c/chess.c` | `chess` | **the clock**: the board, the games, the clock case and its animations, touch, Settings. `c/build.sh` builds it for this machine (`build/native/chess`) |
| `c/chess.bin` | built into `chess` | Shared board and clock artwork, plunger, and shaded chess pieces |
| `fx/chessfx.c` | | its screen: the framebuffer (on a desktop a plain file, `CHESS_FB`), or the STM32's panel |
| `c/games.c` | | `games.pgn` built in, for a board without files (the STM32); made by `tools/make_games_c.py` |
| `fbclock.py` | | the Python clock it was ported from (not installed): the reference, and `--make-splash` |
| `run` | | starts it (`/etc/init.d/S99app` runs it, and restarts it if it ever exits) |
| `games.pgn` | `games.pgn` | the games it replays (standard PGN; add your own: read at every start. After changing it run `tools/make_games_c.py` for the built-in copy) |
| `splash/*.raw.gz` | | boot splash, ready-made in the screen's pixel format, one per orientation |
| `splash.sh` | | shows the splash early in boot, at a dimmed brightness |
| `fbclock.conf` | `/apps/data/chess/fbclock.conf` | the touch calibration measured for the Lichee's panel (copied the first time it runs; `run` gives it to `device.conf` when that has none) |

## Settings

The settings the clock uses are the device's, in `/apps/data/device.conf` as `KEY=VALUE` lines (Device
settings writes them); a `DAY_BRIGHTNESS` or `NIGHT_BRIGHTNESS` left in `/apps/data/chess/fbclock.conf`
from the Python clock still counts when the device has none.

| Key | Default | |
|---|---|---|
| `TOUCH_X_MIN`, `TOUCH_X_MAX`, `TOUCH_Y_MIN`, `TOUCH_Y_MAX` | measured for this panel | raw touch readings (0-4095) at the screen edges; swap a pair to flip an axis |
| `TOUCH_SWAP_XY` | `0` | `1` if moving left-right changes the raw y reading |
| `ROTATE` | `0` | `1` turns the display (and touch) upside down. A device setting: kept in `/apps/data/device.conf`, so the countdown apps and Settings turn too (Device settings > Display has it as well) |
| `DAY_BRIGHTNESS`, `NIGHT_BRIGHTNESS` | `100`, `30` | percent (5-100) |
| `NIGHT_START`, `NIGHT_END` | `21:00`, `07:00` | when night-time brightness applies (24-hour) |

Reflashing the SD card resets these to the image's defaults.

The board has no battery-backed clock, so the time resets to 1970 at every
power-up (and counts as night) until it is set in Settings.

## Logs and troubleshooting

The clock logs to `/apps/data/chess/chess.log` on the SD card, with the
previous run's log in `chess.log.1`: how many games it read, which touch screen it found, and any game
move it couldn't play (the rest of that game is skipped).

```sh
app stop|start|restart
```

To try a changed clock on the board without reflashing, `tools/board/deploy.py chess` builds it for the
board, copies it over and restarts it.

To recalibrate the touch screen: Device settings > Display > Calibrate touch.

## Hardware notes

* **Touch:** the resistive film on the 40-pin LCD connector goes to the
  board's on-board NS2009 touch chip (I2C address 0x48 on TWI0, pins
  PE11/PE12), not to the F1C100s's own touch controller. The clock polls it
  through `/dev/i2c-0`. The board has no pull-ups on that bus, so the device
  tree enables the pins' internal ones.
* **Brightness:** the backlight driver's enable pin (PE6, "PWM1") is driven as
  a 500Hz PWM backlight, set through `/sys/class/backlight`.
* **Rotation** is applied when pixels are written to the screen and when
  touch positions are read, so everything else draws the right way up.

## Trying it on a desktop

`sh apps/chess/c/build.sh` builds it for this machine; then
`CHESS_FB=screen.raw APP_SIM=SECS APP_NOW=EPOCH build/native/chess` runs SECS of simulated time as fast as
it goes and leaves the screen in `screen.raw` (800x480, BGRX). `CHESS_GAME=N` replays game N (from 0) and
`CHESS_PLY=20` starts it 20 moves in (the caption only under 6 moves, as `fbclock.py`'s preview).

The Python clock still renders a frame to a PNG (it needs Pillow and the DejaVu fonts):

```sh
FBCLOCK_FONTS=/path/to/dejavu/ttf FBCLOCK_GAMES=apps/chess/games.pgn \
FBCLOCK_PREVIEW=preview.png python3 apps/chess/fbclock.py
```

## Rebuilding the artwork

Normal builds use the checked-in artwork. To change the models or lighting,
run these commands from the repository root with Blender 5, NumPy and Pillow.
The splash generator also needs the same DejaVu fonts as the Python preview.

```sh
export CHESS_OUTPUT="$PWD/build/chess-set"
blender -b --factory-startup --python-exit-code 1 -P apps/chess/tools/render_set.py
python3 apps/chess/tools/bake.py
python3 apps/chess/fbclock.py --make-splash apps/chess/splash 800x480x32
sh apps/chess/c/build.sh
```

`render_set.py` builds the turned profiles, carves the knight, cuts the rook and
bishop, and renders both finishes in Cycles. It also renders both kings on
their sides for checkmate. `bake.py` creates the veneers and clock case, adds
contact shadows, saves the full-size splash knight in `tools/knight.png`, and
packs the display artwork into `c/chess.bin`. Each board square has its own
16-colour palette. The plunger and pieces share a 256-colour palette with
a separate byte of coverage per pixel. The native clock expands the visible
part of a square on demand, keeping the full board out of the animation heap.

Run `python3 apps/chess/tools/simulate.py FONT_DIR build/chess-sim` to check
the opening caption, minute flip, checkmate, capture tray, promotion and touch
feedback on a desktop.
