#!/usr/bin/env python3
"""Makes Earth from space's maps from Natural Earth (public domain: https://www.naturalearthdata.com/;
the GeoJSON copies at github.com/nvkelso/natural-earth-vector), downloaded once into build/earthdata/.

    python3 apps/earth/tools/make_earthdata.py        (needs Pillow: the repo's .venv)

Writes, in apps/earth/:
  earth_day.rgb.gz     the world by day: 1024 x 512 RGB, longitude -180..180 left to right, latitude 90..-90 top to bottom
  earth_night.rgb.gz   the same by night: dark, with city lights
  countries.idx.gz     1024 x 512 bytes: 0 sea, else 1 + the country's index in earthdata.COUNTRIES
  earthdata.py         COUNTRIES: their names
"""
import gzip, json, math, os, random, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
REPO = os.path.normpath(os.path.join(APP, "..", ".."))
CACHE = os.path.join(REPO, "build", "earthdata")
BASE = "https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/"
TW, TH = 1024, 512
S = 2                                            # (drawn twice the size, then shrunk: smooth coasts)


def get(name):
    p = os.path.join(CACHE, name)
    if not os.path.exists(p):
        os.makedirs(CACHE, exist_ok=True)
        with urllib.request.urlopen(BASE + name, timeout=120) as r: data = r.read()
        open(p, "wb").write(data)
    return json.load(open(p))


def rings(geom):
    if geom["type"] == "Polygon": return geom["coordinates"]
    if geom["type"] == "MultiPolygon": return [r for poly in geom["coordinates"] for r in poly]
    return []


def xy(lon, lat, w, h): return ((lon + 180) / 360 * w, (90 - lat) / 180 * h)


# where the deserts, rainforests, tundra and ice are, roughly: (lon0, lon1, lat0, lat1)
DESERT = [(-17, 35, 16, 31), (35, 60, 15, 31), (55, 72, 25, 37), (90, 115, 38, 46), (75, 92, 36, 42), (118, 142, -32, -19),
          (12, 25, -28, -19), (-118, -104, 29, 37), (-113, -101, 24, 30), (-72, -68, -28, -18), (52, 66, 38, 46)]
FOREST = [(-76, -46, -14, 4), (9, 30, -5, 5), (95, 125, -8, 8), (-92, -76, 6, 18), (140, 151, -8, -2)]
TUNDRA = [(-170, -60, 58, 75), (40, 180, 62, 78), (-180, -150, 60, 72)]
ICE = [(-75, -10, 59, 85), (-180, 180, -90, -60)]


def inside(boxes, lon, lat): return any(a <= lon <= b and c <= lat <= d for a, b, c, d in boxes)


def land_colour(lon, lat, rng):
    if inside(ICE, lon, lat) or abs(lat) > 80: return (236, 240, 246)
    if inside(DESERT, lon, lat): return (210, 182, 126)
    if inside(FOREST, lon, lat): return (40, 108, 48)
    if inside(TUNDRA, lon, lat): return (128, 136, 104)
    if abs(lat) < 20: return (74, 136, 62)
    if abs(lat) < 50: return (102, 148, 78)
    return (74, 114, 66)


def main():
    from PIL import Image, ImageDraw, ImageFilter
    land = get("ne_50m_land.geojson")
    countries = get("ne_110m_admin_0_countries.geojson")
    places = get("ne_50m_populated_places_simple.geojson")
    rng = random.Random(1)
    W2, H2 = TW * S, TH * S
    # the sea: deeper blue away from the coasts is too much work; by latitude instead
    day = Image.new("RGB", (W2, H2)); d = ImageDraw.Draw(day)
    for y in range(H2):
        lat = 90 - y / H2 * 180; k = abs(lat) / 90
        d.line((0, y, W2, y), fill=(int(22 + 20 * k), int(70 + 30 * k), int(140 - 10 * k)))
    mask = Image.new("L", (W2, H2), 0); md = ImageDraw.Draw(mask)
    for f in land["features"]:
        for ring in rings(f["geometry"]):
            md.polygon([xy(lo, la, W2, H2) for lo, la in ring], fill=255)
    # land colours, a coarse grid by latitude and a little noise, smoothed
    col = Image.new("RGB", (TW // 4, TH // 4))
    for y in range(TH // 4):
        for x in range(TW // 4):
            col.putpixel((x, y), land_colour(x / (TW // 4) * 360 - 180, 90 - y / (TH // 4) * 180, rng))
    col = col.resize((W2, H2), Image.BILINEAR).filter(ImageFilter.GaussianBlur(10))
    day.paste(col, (0, 0), mask)
    # borders, faint
    bd = ImageDraw.Draw(day)
    for f in countries["features"]:
        for ring in rings(f["geometry"]):
            bd.line([xy(lo, la, W2, H2) for lo, la in ring], fill=(170, 186, 150), width=1)
    day = day.resize((TW, TH), Image.LANCZOS)
    # night: dark land, the sea darker, city lights
    night = Image.new("RGB", (W2, H2), (6, 10, 24))
    night.paste((18, 22, 32), (0, 0), mask)
    glow = Image.new("L", (W2, H2), 0); gd = ImageDraw.Draw(glow)
    for f in places["features"]:
        p = f["properties"]; lo, la = f["geometry"]["coordinates"][:2]
        pop = max(p.get("pop_max") or 0, 1)
        r = max(0.8, (math.log10(pop) - 4.2)) * S * 1.0
        x, y = xy(lo, la, W2, H2)
        gd.ellipse((x - r, y - r, x + r, y + r), fill=min(255, int(60 + 30 * math.log10(pop))))
    glow = glow.filter(ImageFilter.GaussianBlur(1.6 * S))
    night.paste((255, 206, 120), (0, 0), glow)
    night = night.resize((TW, TH), Image.LANCZOS)
    # which country where
    idx = Image.new("L", (TW, TH), 0); idd = ImageDraw.Draw(idx)
    names = []
    for f in sorted(countries["features"], key=lambda f: f["properties"].get("NAME", "")):
        name = f["properties"].get("NAME_EN") or f["properties"].get("NAME")
        names.append(name)
        for ring in rings(f["geometry"]):
            idd.polygon([xy(lo, la, TW, TH) for lo, la in ring], fill=len(names))
    for name, img in (("earth_day.rgb.gz", day), ("earth_night.rgb.gz", night), ("countries.idx.gz", idx)):
        with gzip.GzipFile(os.path.join(APP, name), "wb", 9, mtime=0) as fh: fh.write(img.tobytes())
    with open(os.path.join(APP, "earthdata.py"), "w") as fh:
        fh.write('"""Made by tools/make_earthdata.py from Natural Earth (public domain): the countries, in countries.idx.gz\'s order."""\n')
        fh.write("COUNTRIES = %r\n" % (names,))
    with open(os.path.join(APP, "c", "countries_gen.h"), "w") as fh:          # (the same, for the C app)
        fh.write("/* made from earthdata.py (tools/make_earthdata.py): the countries, in countries.idx.gz's order */\n")
        fh.write("static const char *const COUNTRIES[] = {\n")
        for n in names: fh.write('    "%s",\n' % n.replace("\\", "\\\\").replace('"', '\\"'))
        fh.write("};\n#define NCOUNTRIES %d\n" % len(names))
    print("wrote", len(names), "countries;", ", ".join(n for n in ("earth_day.rgb.gz", "earth_night.rgb.gz", "countries.idx.gz")),
          [os.path.getsize(os.path.join(APP, n)) for n in ("earth_day.rgb.gz", "earth_night.rgb.gz", "countries.idx.gz")])
    day.save(os.path.join(CACHE, "day.png")); night.save(os.path.join(CACHE, "night.png"))


if __name__ == "__main__":
    main()
