# Ant farm

One of the [apps](../../docs/apps.md): a colony in a glass farm that digs, forages and grows, day
after day. The diggers dig tunnels and rooms (the queen's, a nursery, a pantry, more as they go) a
grain at a time, and carry the sand up to the hill by the way in, which grows; the queen lays eggs,
nurses look after them, and eggs become larvae, then pupae, then new ants, while there's food in the
pantry. The farm is kept (`APP_DATA/farm.json`, saved every minute), so it's a little further on each
day: it's full after two or three days, and then a new farm can be started. At night the sky goes
dark and the ants slow down.

A broad-headed guard watches the first entrance and touches antennae with returning foragers.

It runs on its own: there's nothing to do but watch. Every few minutes a bit of food turns up on the
ground (a seed, a bit of apple, sugar, a crumb; sooner when the pantry's empty): foragers fetch it to
the pantry, and the brood needs it to hatch. Taps do nothing; press and hold two seconds for Settings (speed, facts, a new farm; Device
settings, Apps). Settings are in `APP_DATA/antfarm.conf` (`SPEED=calm|busy`, `FACTS=1|0`).

| File | |
|---|---|
| `antfarm.py` | the app: the colony (the tunnels as a graph the ants walk), digging, the brood, the sky and hill, touch, Settings |
| `facts.py` | ant facts, what each kind of ant does, the foods |
| `appkit.py` | what the kids' apps share (the same file in `sky`, `origami` and `aquarium`) |
| `fx/antfx.c` | the per-frame drawing (ctypes): ants (legs stepping), eggs, larvae, pupae and food; tunnels carved into the sand |
| `tools/snap.py` | pictures of it on a desktop, on simulated time (`ANT_BROOD_X=20`: the brood grows faster) |

On a Mac: `tools/preview/preview.py antfarm`, or `python3 apps/antfarm/tools/snap.py OUT 5 600` for PNGs
(the farm is kept in OUT/data between runs: run it again for the next hour).
