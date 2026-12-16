# Construction site

One of the [apps](../../docs/apps.md), for children: a building site to watch. A long-armed digger
knocks the last building down floor by floor and loads the rubble into dump trucks; it digs the hole for
the foundations; a cement mixer backs up and pours them; then the tower crane lifts the steel beams, the
walls, the roof and the sign into place one at a time, and the workers cheer. Then the next: a house, a
school, a fire station, a block of flats, an office tower, and round again. At night the finished
building's windows light up.

Where it's at goes by the clock (each building takes its share of a cycle, about an hour; or, in
Settings, one a day, 8:00 to 17:00), so after a restart or a night it catches up at once.

It's hands off: taps do nothing. Press and hold two seconds for Settings (how often, facts; Device
settings, Apps). Settings are in `APP_DATA/build.conf` (`PACE=hour|day`, `FACTS=1|0`).

| File | |
|---|---|
| `c/build.c` | **the app on the frame** (and the STM32): `build.py` in C, on the kit (`kit/`), one program. `install.sh` builds it. |
| `build.py` | the reference it was ported from: the plan (jobs), the schedule, each job as it happens (the digger's arm, trucks, the mixer, the crane), the clock and facts (Pillow) |
| `appkit.py`, `fx/kidfx.c` | what the kids' apps share (the same files in each) |
| `tools/snap.py` | pictures of it on a desktop (`BUILD_AT=0.6 BUILD_KIND=4`: that far through building 0..4) |

## Rendering

Both versions use `fx/buildfx.c`. It draws the landscape, skyline and crane once per
daylight step, then adds the building whenever a job changes the site. The moving
parts use the shared dirty rectangles in `kidfx.c` at 20 frames per second.
The excavator arm follows the floor height and slews with the rendered cab.
The truck chassis and mixer drum have separate images so the drum keeps rotating
during the pour.

The app ships with `fx/fleet.bin`. A normal build needs no Blender installation.
To change the vehicles, edit `tools/machines.py` and run these from the repository
root using Blender and a Python interpreter with Pillow.

```sh
export BUILD_RENDERS="$PWD/build/construction-renders"
blender -b --factory-startup --python-exit-code 1 -P apps/build/tools/machines.py
.venv/bin/python apps/build/tools/bake.py
sh apps/build/c/build.sh
```

The bake reduces the 3× renders to display size and packs the shared palette and
coverage masks. The native builds include this data in the executable. The Python
preview loads the same file when the app starts.

To inspect the demolition, pour, wall lift and finished school, run the following.

```sh
export APP_SEED=42 APP_NOW=1782923640
BUILD_KIND=0 BUILD_AT=.03 .venv/bin/python apps/build/tools/snap.py build/construction-renders/demo 5
BUILD_KIND=0 BUILD_AT=.42 .venv/bin/python apps/build/tools/snap.py build/construction-renders/pour 17
BUILD_KIND=4 BUILD_AT=.62 .venv/bin/python apps/build/tools/snap.py build/construction-renders/lift 24
APP_NOW=1782959640 BUILD_KIND=1 BUILD_AT=1 .venv/bin/python apps/build/tools/snap.py build/construction-renders/night 1
```
