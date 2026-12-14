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
| `build.py` | the reference it was ported from: the plan (jobs), the schedule, each job as it happens (the digger's arm, trucks, the mixer, the crane), the building's picture (Pillow) |
| `appkit.py`, `fx/kidfx.c` | what the kids' apps share (the same files in each) |
| `tools/snap.py` | pictures of it on a desktop (`BUILD_AT=0.6 BUILD_KIND=4`: that far through building 0..4) |
