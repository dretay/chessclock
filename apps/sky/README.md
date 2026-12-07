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
| `sky.py` | the app: the dome (redrawn once a minute), the card, touch, Settings |
| `astro.py` | where things are: sidereal time, altitude and azimuth, the Sun, the Moon (and its phase), the planets from JPL's elements (`python3 astro.py LAT LON` says what's up now) |
| `skydata.py` | 1,627 stars to magnitude 5, their names, the 88 constellations' stick figures (generated: `tools/make_skydata.py`, from [d3-celestial](https://github.com/ofrohn/d3-celestial), BSD) |
| `stories.py` | the star pictures' stories and how to find them; the planets' and the Moon's cards |
| `appkit.py` | what the kids' apps share (the same file in `antfarm`, `origami` and `aquarium`) |
| `fx/skyfx.c` | the per-frame drawing (ctypes): the stars twinkling, antialiased lines, labels over the sky |
| `tools/snap.py` | pictures of it on a desktop, on simulated time (`APP_NOW=` for a given night) |

On a Mac: `tools/preview/preview.py sky`, or `python3 apps/sky/tools/snap.py OUT 5 60` for PNGs.
