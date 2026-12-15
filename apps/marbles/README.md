# Marble run

One of the [apps](../../docs/apps.md), for children: a marble machine to watch. Fourteen glass marbles
roll down wooden ramps, clatter down staircases, hop over bumps, leap gaps and ring brass bells, then
ride the screw lift back up, round and round. Every few minutes (3, 5 or 10) the machine rebuilds itself:
the lift stops, the marbles gather in the trough, the old track slides away and a new one slides in.
Each new track is tested first, off the screen, with a marble of its own: if it sticks, or takes too
long, another is made (after 12 tries, plain ramps, which always work).

The first track starts in motion. A simulated lap supplies the starting positions and velocities
of the marbles. Quarter-round guides carry them through the turns, and slow marbles depress the
sprung bumps. The lift waits for a flight of the screw to reach the inlet before picking up a marble.

It's hands off: taps do nothing. Press and hold two seconds for Settings (how often a new track, facts;
Device settings, Apps). Settings are in `APP_DATA/marbles.conf` (`EVERY=3|5|10`, `FACTS=1|0`).

| File | |
|---|---|
| `c/marbles.c` | **the app on the frame** (and the STM32): `marbles.py` in C, on the kit (`kit/`), one program. `install.sh` builds it. (with `fx/marblefx.c`, the physics) |
| `marbles.py` | the reference it was ported from: making tracks, their pictures, the rebuilding, the card |
| `fx/marblefx.c` | the collision solver, lift, test run and initial placement. Includes `kidfx.c` and both artwork files below. |
| `fx/cabinet.c` | fixed woodwork, cloth, brass fittings and the removable track, drawn from the same geometry as the solver |
| `fx/glass.c` | moving marbles, shadows, screw lift, bells and clock hands, drawn in the current display band |
| `appkit.py`, `fx/kidfx.c` | what the kids' apps share (the same files in each) |
| `tools/snap.py` | pictures of it on a desktop |
