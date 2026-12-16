# Aquarium

One of the [apps](../../docs/apps.md): a tropical tank to watch. Clownfish, a school of neon tetras,
an angelfish, goldfish, a betta, a pufferfish and a blue tang swim about (far ones dimmer and bluer);
plants sway, bubbles rise from the bubbler, a crab potters along the sand and waves its claws. At night
(21:00 to 7:00) the tank's light goes down and the fish slow down and rest low.

It's hands off: taps do nothing. Every few minutes it's feeding time (a pinch of food sprinkled on
the water floats a moment, then sinks: the fish race for it); every half minute a card shows one of the
fish (or the crab), with a fact; now and then the pufferfish puffs up. Press and hold two seconds
for Settings (the light: by the time of day or always on; fish facts; Device settings, Apps).
Settings are in `APP_DATA/aquarium.conf` (`LIGHT=auto|on`, `FACTS=1|0`).

| File | |
|---|---|
| `c/aquarium.c` | **the app on the frame** (and the STM32): `aquarium.py` in C, on the kit (`kit/`), one program. `install.sh` builds it |
| `aquarium.py` | the reference it was ported from: the clock and facts (Pillow), the fish (wandering, schooling, feeding), the crab, bubbles, touch, Settings |
| `appkit.py` | what the kids' apps share (the same file in `sky`, `antfarm` and `origami`) |
| `fx/aquafx.c` | Frame composition and changed regions, shared by the native app and Python preview |
| `fx/swimmers.c`, `fx/lagoon.c` | Species profiles, swimming, mesh projection, texture decoding and triangle rasterization |
| `fx/life.c`, `fx/water.c` | Crab, plants, bubbles, suspended particles, shadows and moving light |
| `tools/pack.py` | Builds the compact texture pack from the original artwork in `tools/textures/` |
| `tools/snap.py` | pictures of it on a desktop, on simulated time |

On a Mac: `tools/preview/preview.py aquarium --native` (the C app; without `--native`, aquarium.py), or `python3 apps/aquarium/tools/snap.py OUT 5 30` for PNGs.

## Artwork and motion

The reef and the animal texture sheet are original generated artwork. The
simulation uses the species mix from the original app, including both freshwater
and marine fish. The reef is a fixed backdrop. The renderer bends a segmented
spine and projects elliptical body sections, fins and eyes for each fish. The
puffer expands across its girth. A separate carapace and moving claws follow
the crab's walking cycle. Time, depth and position affect the lighting.

The asset pack `fx/lagoon.bin` is included in the executable. Python loads the
same file directly. A normal build uses the checked-in pack. To change the
artwork, run the following from the repository root with Pillow and NumPy
installed. Keep the animal sheet aligned to the UV islands in the packer.

```sh
.venv/bin/python apps/aquarium/tools/pack.py apps/aquarium/tools/textures
sh apps/aquarium/c/build.sh
APP_SEED=42 APP_NOW=1782923640 .venv/bin/python apps/aquarium/tools/snap.py --c build/aquarium-day 5 25 62
APP_SEED=42 APP_NOW=1782959640 .venv/bin/python apps/aquarium/tools/snap.py build/aquarium-night 11
```

The native and Python simulations use different random number generators.
A fixed seed is repeatable within each version.

The multi-app STM32 firmware uses `fx/lagoon-small.bin` with a JPEG reef and smaller animal textures. The same packer builds both versions.
