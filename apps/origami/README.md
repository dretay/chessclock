# Origami

One of the [apps](../../docs/apps.md): paper models folded step by step, slowly enough to fold
along: 100 designs, from classic paper animals to illustrated folds grouped by theme. The paper folds on a cutting mat on
the left (in 3D: a fold lifts towards you or goes behind, with its shadow); the right says what to do,
step by step. It plays by itself, hands off, a model at a time, then the next; taps do nothing.
Press and hold two seconds for Settings (which models, speed; Device settings, Apps). Tap Models, choose a collection and then a design, or choose All, in turn. Settings are in
`APP_DATA/origami.conf` (`MODELS=all or a model ID, e.g. tulip`, `SPEED=slow|normal|fast`).

| File | |
|---|---|
| `origami.py` | the app: the steps' timeline, the panel, touch, Settings |
| `paper.py` | the paper: pieces placed on the table, a fold cuts them along its line and turns one side over (valley or mountain; every layer, or only the front or back flap); where every piece is part way through a step |
| `models.py` | the models: a sheet each, and its steps as fold lines, with their words |
| `catalog.py` | themed designs, their crease patterns and finishing drawings |
| `appkit.py` | what the kids' apps share (the same file in `sky`, `antfarm` and `aquarium`) |
| `fx/origamifx.c` | the per-frame drawing (ctypes): the pieces as antialiased polygons with their creases and shadows (the filler is Cube school's) |
| `tools/snap.py` | pictures of it on a desktop, on simulated time (`ORIGAMI_MODEL=cat` for one model) |
| `tools/sheet.py` | every model's steps on one picture: for checking a new model's folds |

A new model: add it to `models.py` (fold lines in table coordinates; `bring=(A, B)` folds point A
onto B), check it with `python3 apps/origami/tools/sheet.py OUT.png`.
