# Planetarium

One of the [apps](../../docs/apps.md): the solar system, going round. Laid out like [Night sky](../sky/README.md):
the picture on the left, a card on the right.

The left starts as the whole solar system seen from above at a slant: the Sun, the eight planets and
Pluto where they really are today, moving on in their orbits (sped up: a year every 20 seconds, so Mercury
whizzes round and Neptune hardly moves), each lit on the side facing the Sun; the asteroid belt; and
comet Encke, its tail growing as it swings in past the Sun and always pointing away from it. Distances are
squeezed (on a logarithm, so Mercury and Pluto both fit) and the planets drawn bigger than they are; the
date it's showing is at the bottom.

The card goes round the Sun, the planets, Pluto and the comets, one at a time, out from the Sun, with the
time at the top. For each, that one's orbit lights up in gold first; then the left shows it close up:
the Sun's spots and the loops of gas leaping off its edge, Jupiter's Great Red Spot, Saturn's rings, Uranus
from above its pole, Pluto's heart, a comet's two tails streaming. The moons go round, in front and
behind (Io quickest, Callisto slowest; Triton backwards), and beside the giants and the Sun is the Earth,
to scale. Back to today each time the tour starts again. It's hands off: taps do nothing. Press and hold
two seconds for Settings (how fast the planets go round, how long each card stays; Device settings, Apps).

Settings are in `APP_DATA/planetarium.conf` (`SPEED=slow|normal|fast`, `CARD=short|normal|long`).

| File | |
|---|---|
| `c/planetarium.c` | **the app on the frame** (and the STM32): `planetarium.py` in C, on the kit (`kit/`), one program. `install.sh` builds it. It reads `art/` (`index.json` and the `.rgba.gz` pictures); `c/make_bodies.py` makes `c/bodies_gen.h` from `bodies.py` |
| `planetarium.py` | the reference it was ported from: the solar system and the close-ups (redrawn each frame with `fx/kidfx.c`), the card, Settings |
| `orbits.py` | where the planets are: JPL's orbital elements (1800-2050), and comet Encke's |
| `bodies.py` | the tour: each card's words and facts, the close-ups' moons (their real order and periods, sped up) |
| `art/` | the pictures: the planets close up, their moons, the little planets lit from 12 directions (made by `tools/make_art.py`) |
| `appkit.py`, `fx/kidfx.c` | what the kids' apps share (the same files in each) |
| `tools/make_art.py` | makes `art/` on a desktop (numpy): the textures are made up, except the Earth's ([apps/earth](../earth/README.md)'s map) |
| `tools/snap.py` | pictures of it on a desktop, on simulated time (`APP_NOW=` for a given day) |

On a Mac: `tools/preview/preview.py planetarium --native` (the C app; without `--native`, planetarium.py), or `python3 apps/planetarium/tools/snap.py OUT 5 20` for PNGs.
