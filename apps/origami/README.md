# Origami

One of the [apps](../../docs/apps.md): paper models folded step by step, slowly enough to fold
along: 100 designs, from classic paper animals to illustrated folds grouped by theme. The paper folds on a cutting mat on
the left (in 3D: a fold lifts towards you or goes behind, with its shadow); the right says what to do,
step by step. It plays by itself, hands off, a model at a time, then the next; taps do nothing.
Press and hold two seconds for Settings (which models, speed; Device settings, Apps). Tap Models, choose a collection and then a design, or choose All, in turn. Settings are in
`APP_DATA/origami.conf` (`MODELS=all or a model ID, e.g. tulip`, `SPEED=slow|normal|fast`).

| File | |
|---|---|
| `c/origami.c` | **the app on the frame** (and the STM32): `origami.py` and `paper.py` in C, on the kit (`kit/`), one program: the steps' timeline, the paper's folding, the panel, touch, Settings. `install.sh` builds it. `c/build.sh` builds it for this machine (`build/native/origami`). |
| `c/models.c` | the models: `models.py` and `catalog.py` in C, in the same order (catalog's designs made from their patterns, as there) |
| `fx/origamifx.c` | the per-frame drawing: the pieces as antialiased polygons with their creases and shadows (the filler is Cube school's). Built with `OFX_PORT` (the STM32) it sends changed rows to the platform instead of a framebuffer |
| `origami.py`, `paper.py`, `models.py`, `catalog.py` | the reference it was ported from (`origami.py` loads `fx/origamifx.c` with ctypes); their models are the C version's, their random numbers aren't (another order of models) |
| `appkit.py` | what the Python kids' apps share (the same file in `sky`, `antfarm` and `aquarium`) |
| `tools/snap.py` | pictures of `origami.py` on a desktop, on simulated time (`ORIGAMI_MODEL=cat` for one model) |
| `tools/sheet.py` | every model's steps on one picture: for checking a new model's folds |

Preview with `tools/preview/preview.py origami --native` (the C version; without `--native`,
`origami.py`) or install with `tools/board/deploy.py origami`. Or run the C version with `c/build.sh`, then
`ORIGAMI_FB=FILE APP_SIM=SECS build/native/origami` (the screen at the end in FILE, BGRX). Set
`ORIGAMI_MODEL` (a model's ID) to show only that model, `APP_SEED` to reproduce an order of models, and
`APP_NOW` (a Unix time) for the clock.

A new model: add it to `c/models.c` and to `models.py` (fold lines in table coordinates; `bring`
folds point A onto B), check it with `python3 apps/origami/tools/sheet.py OUT.png`, and compare the two
versions' pictures.
