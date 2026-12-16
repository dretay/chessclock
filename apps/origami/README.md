# Origami

[Origami](../../docs/apps.md) shows how to fold 100 designs, from classic animals to illustrated
paper models. The left side shows a sheet on a walnut desk. The right side shows the current step,
progress and a preview of the finished design. A dashed line marks the crease before each fold.
The app plays hands-free and ignores taps.
Press and hold two seconds for Settings (which models, speed; Device settings, Apps). Tap Models, choose a collection and then a design, or choose All, in turn. Settings are in
`APP_DATA/origami.conf` (`MODELS=all or a model ID, e.g. tulip`, `SPEED=slow|normal|fast`).

| File | |
|---|---|
| `c/origami.c` | **the app on the frame** (and the STM32): `origami.py` and `paper.py` in C, on the kit (`kit/`), one program: the steps' timeline, the paper's folding, the panel, touch, Settings. `install.sh` builds it. `c/build.sh` builds it for this machine (`build/native/origami`). |
| `c/models.c` | the models: `models.py` and `catalog.py` in C, in the same order (catalog's designs made from their patterns, as there) |
| `fx/origamifx.c` | Perspective projection, paper materials, shadows, crease guides and finishing geometry. The STM32 build sends updated rows to the display port. |
| `origami.py`, `paper.py`, `models.py`, `catalog.py` | the reference it was ported from (`origami.py` loads `fx/origamifx.c` with ctypes); their models are the C version's, their random numbers aren't (another order of models) |
| `appkit.py` | what the Python kids' apps share (the same file in `sky`, `antfarm` and `aquarium`) |
| `tools/snap.py` | pictures of `origami.py` on a desktop, on simulated time (`ORIGAMI_MODEL=cat` for one model) |
| `tools/pack.py` | Bakes the original generated tabletop artwork in `tools/desk.png` with Pillow |
| `tools/sheet.py` | every model's steps on one picture: for checking a new model's folds |

Preview with `tools/preview/preview.py origami --native` (the C version; without `--native`,
`origami.py`) or install with `tools/board/deploy.py origami`. Or run the C version with `c/build.sh`, then
`ORIGAMI_FB=FILE APP_SIM=SECS build/native/origami` (the screen at the end in FILE, BGRX). Set
`ORIGAMI_MODEL` (a model's ID) to show only that model, `APP_SEED` to reproduce an order of models, and
`APP_NOW` (a Unix time) for the clock.

A new model: add it to `c/models.c` and to `models.py` (fold lines in table coordinates; `bring`
folds point A onto B), check it with `python3 apps/origami/tools/sheet.py OUT.png`, and compare the two
versions' pictures.


## Rendering

The desk and corner props are static artwork. The renderer keeps the texture coordinates of the
original sheet as it splits and turns. Fibres and printed waves follow the folds. Each face receives
directional light, narrow edge highlights and contact shading. Projected silhouettes cast soft shadows
on the table and across the sheet. The last steps of the plane, cup and bookmark animate their
geometry in the renderer. The fold inspection sheet shows the flat construction.

Run `python3 apps/origami/tools/pack.py` to rebuild both textures. Native, Python and standalone
STM32 builds use `fx/desk.bin`, indexed in 96-pixel tiles. The multi-app STM32 build uses
`fx/desk-small.jpg` with the shared JPEG decoder to stay within the firmware limit.
