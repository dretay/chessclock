# Pinball Workshop

A pinball machine to watch. It builds a new table piece by piece, launches the ball, and works the
flippers. After three balls, it builds another table.

Each table combines a pair of raised rear ramps, midfield targets and inserts, and a lower bumper
bank. The generator varies each group's arrangement and position while leaving space for shots from
the flippers. The shooter lane and paired slingshots stay in place. Before building the table, the app simulates three launches per candidate and favors layouts where
all three balls drain, a ramp is reached, and a flipper makes a save. In play, the flippers aim for
the theme's featured shot, marked by lit arrows on the playfield. Bumper caps and slingshot rubbers move
when they kick the ball.

The rear shots draw on [Godzilla’s upper playfield](https://www.kineticist.com/news/godzilla-pinball-tutorial).
The lower layout uses the paired slingshots and right shooter lane shown in the
[Jurassic Park Home Edition switch map](https://www.sternpinball.com/wp-content/uploads/2024/08/JP-Home-Manual-Rev-A.pdf#page=35).
After assembly, a short recorded shot replay shows the layout in motion before live play begins.
The replay records hits and dropped targets along with ball and flipper positions so the lights
and spinner respond to the same shots.
The cabinet keeps local time and shows the current goal.

## Themes

Each theme has its own printed art, part colors, featured shot, goal, and celebration when the goal
is made. A theme is one `Theme` record in `c/pinball.c` (`THEMES`; `pinball.py` has the same); the goals are the four below.

| Theme | Goal | Featured shot | Celebration |
|---|---|---|---|
| Boardwalk | lock: light **PIER**, lock a ball on the ramp, ride it again for multiball | ramp | confetti |
| Gold Rush | lock: light **GOLD**, same as Boardwalk, over a train trestle | ramp | confetti |
| Copperworks | bank: drop all three targets; they reset together | target bank | embers |
| Alpine Lodge | bank: clear all three slalom gates | target bank | snow |
| Meteor Field | shower: every five bumper hits | bumper cluster | meteor streaks |
| Volcano Isle | shower: an eruption every five bumper hits | bumper cluster | embers |
| Jade Arcade | spell **JADE**, then hit the spinner for the jackpot | spinner | confetti |
| Deep Reef | spell **DIVE**, then the spinner (the submarine's propeller) | spinner | bubbles |
| Night Circus | spell **RING**, then the bumper cluster | bumper cluster | confetti |
| Snowy Village | spell **SNOW**, then the ramp; **December only** | ramp | snow |
| Haunted Manor | bank: topple all three graves; **October only** | target bank | embers |

A new table never repeats the last theme. In October and December the seasonal theme comes up about
a quarter of the time.

Hold the screen for two seconds to open Settings, with access to Device settings and Apps.

## Files

| File | What it is |
|---|---|
| `c/pinball.c` | **the app on the frame** (and the STM32): `pinball.py` in C, on the kit (`kit/`), one program. `install.sh` builds it. `c/build.sh` builds it for this machine (`build/native/pinball`). |
| `fx/pinballfx.c` | the ball, the flippers, the goals, and what's drawn each frame (on the marble run's `fx/marblefx.c`) |
| `fx/playfield.c` | Shared cabinet, printed artwork lighting, raised ramps, hardware, marquee and amber clock display. Lamp locations follow the illustrations in theme order. |
| `fx/motion.c` | Moving flippers, the ball's reflection of the playfield, shadows, wire ramp occlusion and lamp effects. |
| `pinball.py` | the reference it was ported from: the tables, their pictures, the panel (its themes and tables are the C version's; its random numbers aren't, so other tables) |

Preview with `tools/preview/preview.py pinball --native` (the C version; without `--native`,
`pinball.py`) or install with `tools/board/deploy.py pinball`. Or run the C version with `c/build.sh`, then
`PINBALL_FB=FILE APP_SIM=SECS build/native/pinball` (the screen at the end in FILE, BGRX). Set
`APP_SEED` to reproduce a sequence of tables, `APP_THEME` (a theme's name) to play only that theme,
and `APP_NOW` (a Unix time) to pretend it's another date. `tools/snap.py OUT 12 30` saves pictures of
`pinball.py`'s screen at those seconds, without the board. The log says which table was chosen and
how long choosing it took.
