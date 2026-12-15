# Wacky machine

One of the [apps](../../docs/apps.md), for children: a chain-reaction machine (a "Rube Goldberg
machine") to watch, doing a simple job the long way round. It builds itself part by part, a hand drops
the first ball, and each part sets off the next, along the top, down the tube on the right and back
along the bottom, until the last ball flicks the switch and the job gets done. The building takes a
minute (or 2, or 5, in Settings), a part at a time with the card saying what each one does; the
machine runs once at the end, packs itself away, and the next one starts.

- The parts (`parts.py`; five of the 16 in each machine, in any order): dominoes, a seesaw that flings the
  next ball, a bucket on a pulley that lifts a gate, a hammer on a trip lever, a toy car, a funnel and a
  trampoline, a dart board on a hinge, a candle that burns through a string, a radio-controlled car, a
  balloon and a pin, a balloon rocket, a rubber duck in a filling tub, a mousetrap, a catapult and a
  weight, a xylophone and a spring, a fan and a sailboat.
- The jobs (`jobs.py`; 11): turn on the light, raise a flag, water a
  flower, make toast, blow out the birthday candles, feed the goldfish, launch a rocket, wake the cat,
  ring the school bell, open the curtains on a sunrise, pour the cereal.
- 16 × 15 × 14 × 13 × 12 orders of parts, times 11 jobs: over five million different machines, picked at random.

Every part takes a ball in at one end and sends one out at the other, at the shelf's height, so any
order works; each part's movements are worked out before the run (when the ball lands, when the next
one leaves), so every machine works every time.

It's hands off: taps do nothing. Press and hold two seconds for Settings (how long each machine takes to build: 1, 2 or 5 minutes; facts;
Device settings, Apps). Settings are in `APP_DATA/wacky.conf` (`BUILD=1|2|5`, `FACTS=1|0`).

| File | |
|---|---|
| `c/wacky.c` | **the app on the frame** (and the STM32): `wacky.py` in C, on the kit (`kit/`), one program. `install.sh` builds it. (`c/parts.c`: the parts and the jobs, `parts.py` and `jobs.py` in C) |
| `wacky.py` | the reference it was ported from: making, building, running and packing away machines; the card |
| `parts.py` | a ball's movement, and the parts (each one's fixed bits, its plan, its moving bits); the start and the tube |
| `jobs.py` | the end of the machine: the switch, and the jobs |
| `appkit.py` | shared Python runtime for the kids' apps |
| `fx/kidfx.c` | Wacky Machine's local renderer. It shades moving parts and combines their silhouettes into soft shadows in 48-row bands. |
| `fx/workshop.c`, `fx/models.c` | cabinet, surface finishes and mechanical assemblies. Both are included by `kidfx.c` for the clock and the Python preview. |
| `tools/snap.py` | pictures of it on a desktop (`WACKY_PARTS=dominoes,seesaw,bucket,hammer,car WACKY_END=light`: that machine) |
