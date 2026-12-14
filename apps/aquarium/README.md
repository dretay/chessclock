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
| `aquarium.py` | the reference it was ported from: the tank's picture (Pillow), the fish (wandering, schooling, feeding), the crab, bubbles, touch, Settings |
| `appkit.py` | what the kids' apps share (the same file in `sky`, `antfarm` and `origami`) |
| `fx/aquafx.c` | the per-frame drawing (ctypes): each kind of fish from ellipses and polygons, turning, tails wagging; plants swaying; the crab; bubbles and food |
| `tools/snap.py` | pictures of it on a desktop, on simulated time |

On a Mac: `tools/preview/preview.py aquarium --native` (the C app; without `--native`, aquarium.py), or `python3 apps/aquarium/tools/snap.py OUT 5 30` for PNGs.
