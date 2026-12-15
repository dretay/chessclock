# Ant farm

One of the [apps](../../docs/apps.md). A new colony starts with a branching nest, a queen’s chamber,
a nursery, a pantry and a small mound. Diggers expand the nest a grain at a time and carry sand to
the mound. The queen lays eggs and nurses look after them. With food in the pantry, eggs become
larvae, then pupae, then new ants. The clock keeps the farm in `APP_DATA/farm-c.bin` and the Python
preview uses `APP_DATA/farm.json`. Existing farms keep their tunnels and rooms. A farm fills up over
two or three days and then a new one can be started.

The time zone’s city determines where the sun and moon appear in the sky. The moon shows its
current phase. The light changes at dusk, and the ants slow down at night.

The ants walk in profile above ground. Underground you can see their six legs, jointed antennae
and the highlights on their shells as they turn. Every ant has a name and a job. With **colour-coded
ants** on, diggers have orange abdomens, foragers green, nurses pink and the guard red. The queen
wears a crown. This is the default. Turn colour coding off in Settings for natural shell colours
and a queen you can recognise by her longer abdomen.

The farm fills the screen, but for a bar along the bottom: the time, big enough to read across the room,
on the left; the day, how many ants (and babies) and the colour key on the right.

Things happen you can follow:

- **Food and scent trails.** Every few minutes a bit of food turns up on the ground (a seed, a bit of apple,
  sugar, a crumb; sooner when the pantry's empty). It's hidden until a scout finds it; the scout carries a
  piece home leaving a dotted scent trail, and when it gets back the other foragers follow the trail out.
- **Nurses.** The queen lays her eggs in her room; nurses carry them to the nursery, fetch food from the
  pantry for the queen and the larvae, and keep the babies clean.
- **New ants.** A pupa that has food comes out as a new ant with a sparkle, pale at first, darkening over
  twenty minutes.
- **Events,** every twenty to forty minutes: rain (everyone hurries in, the doors are plugged with sand), a
  beetle (the guard chases it off), a cave-in (the diggers carry the fallen sand away), a strawberry (too
  big for one ant: foragers and diggers carry it in together).
- **The day.** In the morning the foragers go out for breakfast; at night most of the ants sleep together
  near the queen while a few nurses stay up.

It runs on its own: there's nothing to do but watch. What's happening is told top right (with the ant
it's about ringed), between ant facts. Taps do nothing; press and hold two seconds for Settings (speed,
facts, colours, a new farm; Device settings, Apps). Settings are in `APP_DATA/antfarm.conf`
(`SPEED=calm|busy`, `FACTS=1|0`, `COLORS=1|0`); the ants' names are kept with the farm.

| File | |
|---|---|
| `c/antfarm.c` | **the app on the frame** (and the STM32): `antfarm.py` in C, on the kit (`kit/`), one program. `install.sh` builds it; it reads a frame's `farm.json` once, so the farm goes on |
| `antfarm.py` | the reference it was ported from: the colony (the tunnels as a graph the ants walk), digging, foraging and scent trails, the brood, events, the sky and hill, the bar, Settings |
| `facts.py` | ant facts; the jobs and their colours; the foods; the ants' names |
| `astro.py` | where the sun and the moon are (the same file in `sky`) |
| `appkit.py` | what the kids' apps share (the same file in `sky`, `origami` and `aquarium`) |
| `fx/antfx.c` | Shared renderer for soil layers, roots and stones, tunnel depth and lighting, sky and plants, insects, food and events. Terrain is drawn when the farm loads or the light changes. Digging updates the affected wall and floor pixels. |
| `tools/snap.py` | pictures of it on a desktop, on simulated time (`ANT_BROOD_X=20`: the brood grows faster) |

On a Mac: `tools/preview/preview.py antfarm --native` (the C app; without `--native`, antfarm.py), or `python3 apps/antfarm/tools/snap.py OUT 5 600` for PNGs
(the farm is kept in OUT/data between runs: run it again for the next hour).
