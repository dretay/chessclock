# Butterfly garden

One of the [apps](../../docs/apps.md), for children: a garden where butterflies live their lives, to
watch. Butterflies lay eggs on the milkweed's leaves; each egg hatches into a caterpillar that eats and
grows, hangs up as a chrysalis, and comes out a butterfly that dries its wings, then flies off to the
flowers (and, one day, away). Six kinds: monarchs, swallowtails, painted ladies, cabbage whites, red
admirals, little blues. Wild ones visit when the garden is quiet. At night the butterflies roost and
fireflies come out. The top shows the day and how many of each stage there are; the card, what just
happened (an egg, a hatching, a new butterfly) or a fact.

It's hands off: taps do nothing. Press and hold two seconds for Settings (how fast life goes: quick, a
few hours; normal, a day or two; slow, about a week; facts; start a new garden; Device settings, Apps).
Settings are in `APP_DATA/butterfly.conf` (`SPEED=quick|normal|slow`, `FACTS=1|0`); the garden is kept in
`APP_DATA/garden.json` (life goes on only while the app runs).

| File | |
|---|---|
| `c/butterfly.c` | **the app on the frame** (and the STM32): `butterfly.py` in C, on the kit (`kit/`), one program. `install.sh` builds it. |
| `butterfly.py` | the reference it was ported from: the garden's pictures (Pillow, by day and night), life (eggs, caterpillars, chrysalises, butterflies), flying, the card |
| `appkit.py` | what the kids' apps share (the same file in each) |
| `fx/kidfx.c` | the per-frame drawing the kids' apps share (the same file in each): what moves, drawn off the screen, only its boxes copied |
| `tools/snap.py` | pictures of it on a desktop, on simulated time (`BUTTERFLY_X=200`: life 200 times faster) |
