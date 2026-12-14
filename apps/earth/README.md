# Earth from space

One of the [apps](../../docs/apps.md), for children: the Earth as a globe turning slowly in space, with
day and night on it as they are right now (the night side's cities lit), a pin where home is (the time
zone's city, or one picked in Settings), and the International Space Station where it really is, with
its path for the next 45 minutes. Beside it: where the Sun is overhead, the Moon, the time round the
world, where the Space Station is, a fact.

The Space Station's position comes from [api.wheretheiss.at](https://wheretheiss.at/) every 15 seconds
(the board needs the internet; nothing is sent but the request), and is worked out from its orbit in
between. Without the internet it says so; Settings can turn it off.

It's hands off: taps do nothing. Press and hold two seconds for Settings (the globe turning or still over
home, home, the Space Station, facts; Device settings, Apps). Settings are in `APP_DATA/earth.conf`
(`GLOBE=turn|still`, `PLACE=`, `ISS=1|0`, `FACTS=1|0`).

| File | |
|---|---|
| `c/earth.c` | **the app on the frame** (and the STM32): `earth.py` in C, on the kit (`kit/`), one program. `install.sh` builds it. It fetches the Space Station with `curl`, `wget` or `openssl` (whichever the board has), and reads the maps with zlib |
| `earth.py` | the reference it was ported from: the Sun and Moon, the Space Station (its orbit), the home pin, the panel |
| `fx/earthfx.c` | the globe: the maps on a sphere, lit by the Sun (drawn into the background five times a second); it includes `kidfx.c` |
| `earth_day.rgb.gz`, `earth_night.rgb.gz`, `countries.idx.gz`, `earthdata.py` | the maps and the countries' names, made by `tools/make_earthdata.py` from [Natural Earth](https://www.naturalearthdata.com/) (public domain) |
| `appkit.py`, `fx/kidfx.c` | what the kids' apps share (the same files in each) |
| `tools/snap.py` | pictures of it on a desktop (`EARTH_ISS=20,-60,1`: a Space Station to show without the internet) |
