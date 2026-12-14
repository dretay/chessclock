# Night sky

One of the [apps](../../docs/apps.md): tonight's sky over where you live, as a round star map, with
the stories of the star pictures. The circle is the sky as you'd see it lying on your back (its edge
is the horizon, north at the top, east on the left); the stars twinkle (more near the horizon, as real
ones do) and the sky turns with the Earth. The card on the right goes round what's up, one at a time:
a star picture (its lines drawn in, dot to dot, in gold), a planet or the Moon (with its phase), with
its story, how to find it and which way to look. It's hands off: taps do nothing. In daytime it shows tonight's sky, an hour after dusk. Press and hold two
seconds for Settings (place, star names, how long each card stays; Device settings, Apps).

The place is the time zone's city unless one's picked (`PLACE=`; the cities are `sky.py`'s `PLACES`).
Settings are in `APP_DATA/sky.conf` (`PLACE=auto|New York|...`, `NAMES=on|bright|off`, `CARD=short|normal|long`).

| File | |
|---|---|
| `c/sky.c` | **the app on the frame** (and the STM32): `sky.py` and `astro.py` in C, on the kit (`kit/`), one program: the dome (redrawn once a minute), the card, touch, Settings. `install.sh` builds it. `c/build.sh` builds it for this machine (`build/native/sky`). |
| `c/skydata.c` | the stars, star pictures and stories, for the C app (generated from `skydata.py` and `stories.py` by `tools/make_sky_c.py`: run it again after changing either) |
| `fx/skyfx.c` | the per-frame drawing: the stars twinkling, antialiased lines. Built with `SFX_PORT` (the STM32) it sends changed rows to the platform instead of a framebuffer |
| `sky.py`, `astro.py` | the reference it was ported from (`sky.py` loads `fx/skyfx.c` with ctypes; `python3 astro.py LAT LON` says what's up now) |
| `skydata.py` | 1,627 stars to magnitude 5, their names, the 88 constellations' stick figures (generated: `tools/make_skydata.py`, from [d3-celestial](https://github.com/ofrohn/d3-celestial), BSD) |
| `stories.py` | the star pictures' stories and how to find them; the planets' and the Moon's cards |
| `appkit.py` | what the Python kids' apps share (the same file in `antfarm`, `origami` and `aquarium`) |
| `tools/snap.py` | pictures of `sky.py` on a desktop, on simulated time (`APP_NOW=` for a given night) |

Preview with `tools/preview/preview.py sky --native` (the C version; without `--native`, `sky.py`) or install
with `tools/board/deploy.py sky`. Or run the C version with `c/build.sh`, then
`SKY_FB=FILE APP_SIM=SECS APP_NOW=UNIXTIME build/native/sky` (the screen at the end in FILE, BGRX); or
`python3 apps/sky/tools/snap.py OUT 5 60` for PNGs of `sky.py`.
