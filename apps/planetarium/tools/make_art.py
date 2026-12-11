#!/usr/bin/env -S uv run -q python
"""Planetarium's pictures, made on a desktop (numpy: too slow for the board, and the same every time):
the Sun, the planets, Pluto and a comet close up; their moons; and the little planets of the overview,
each lit from 12 directions (the side towards the Sun lit, wherever it is in its orbit).

    python3 apps/planetarium/tools/make_art.py

Writes apps/planetarium/art/: index.json ({name: [file, offset, w, h]}) and the pictures, RGBA, gzipped
(mini.rgba.gz: everything small, in one file; each close-up in its own, loaded when it's shown).
The textures are made up (noise, bands, craters) except the Earth's: apps/earth's daytime map.
"""
import gzip, json, math, os
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
REPO = os.path.normpath(os.path.join(APP, "..", ".."))
OUT = os.path.join(APP, "art")
SS = 3                                                  # (drawn 3x bigger, then shrunk: smooth edges)
ANGLES = 12                                             # the overview's planets: lit from this many directions


# ---------------------------------------------------------------------- noise

_lat = {}
def lattice(seed):
    if seed not in _lat: _lat[seed] = np.random.default_rng(seed).random((64, 64, 64)).astype(np.float32)
    return _lat[seed]


def vnoise(L, x, y, z):
    xi, yi, zi = np.floor(x), np.floor(y), np.floor(z)
    fx, fy, fz = x - xi, y - yi, z - zi
    fx, fy, fz = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy), fz * fz * (3 - 2 * fz)
    xi, yi, zi = xi.astype(int) % 64, yi.astype(int) % 64, zi.astype(int) % 64
    x1, y1, z1 = (xi + 1) % 64, (yi + 1) % 64, (zi + 1) % 64
    def lerp(a, b, t): return a + (b - a) * t
    c00 = lerp(L[xi, yi, zi], L[x1, yi, zi], fx); c10 = lerp(L[xi, y1, zi], L[x1, y1, zi], fx)
    c01 = lerp(L[xi, yi, z1], L[x1, yi, z1], fx); c11 = lerp(L[xi, y1, z1], L[x1, y1, z1], fx)
    return lerp(lerp(c00, c10, fy), lerp(c01, c11, fy), fz)


def fbm(p, freq, octaves=5, seed=0, stretch=(1, 1, 1)):
    """Fractal noise at points p (x, y, z arrays on the unit sphere), about 0..1."""
    L = lattice(seed); x, y, z = p
    total, amp, norm = 0.0, 1.0, 0.0
    for o in range(octaves):
        f = freq * 2 ** o
        total = total + amp * vnoise(L, x * f * stretch[0] + 31.7 + o * 17.1, y * f * stretch[1] + 11.3 + o * 7.9, z * f * stretch[2] + 5.1 + o * 3.3)
        norm += amp; amp *= 0.5
    return total / norm


def mix(a, b, t):
    t = np.clip(t, 0, 1)[..., None]
    return np.asarray(a, np.float32) * (1 - t) + np.asarray(b, np.float32) * t


def unit(v): v = np.asarray(v, np.float64); return v / np.linalg.norm(v)


# ---------------------------------------------------------------------- spheres

class Grid:
    """A square of pixels (supersampled) round a sphere of radius R px, with pad px of room round it."""
    def __init__(self, R, pad=0, w=None, h=None):
        self.R, self.S = R, R * SS
        self.W = (w or 2 * (R + pad)) * SS; self.H = (h or 2 * (R + pad)) * SS
        j, i = np.mgrid[0:self.H, 0:self.W].astype(np.float32) + 0.5
        self.x = (i - self.W / 2) / self.S; self.y = (self.H / 2 - j) / self.S
        self.d2 = self.x ** 2 + self.y ** 2; self.d = np.sqrt(self.d2)
        self.inside = self.d2 <= 1
        self.z = np.sqrt(np.clip(1 - self.d2, 0, None))


def surface(g, tilt=0.0, spin=0.0):
    """The sphere's points in its own frame (its pole tipped tilt radians towards us, turned spin): (lat, lon, (px, py, pz))."""
    ct, st = math.cos(tilt), math.sin(tilt)
    ty = g.y * ct + g.z * st; tz = -g.y * st + g.z * ct; tx = g.x
    cs, sn = math.cos(spin), math.sin(spin)
    px, pz = tx * cs + tz * sn, -tx * sn + tz * cs
    return np.arcsin(np.clip(ty, -1, 1)), np.arctan2(px, pz), (px, ty, pz)


def shade(g, light, ambient=0.03, limb=0.0, soft=0.8):
    L = unit(light)
    ndl = np.clip(g.x * L[0] + g.y * L[1] + g.z * L[2], 0, 1)
    s = ambient + (1 - ambient) * ndl ** soft
    if limb: s = s * ((1 - limb) + limb * g.z ** 0.6)
    return s, ndl


def finish(rgb, alpha, size):
    """Supersampled float RGB and alpha to a picture of size (w, h), smooth-edged."""
    a = np.clip(alpha, 0, 1)
    arr = np.dstack([np.clip(rgb, 0, 255) * a[..., None], a * 255]).astype(np.uint8)
    img = Image.fromarray(arr, "RGBa")                   # (premultiplied: no dark fringes when it's shrunk)
    return img.resize(size, Image.LANCZOS).convert("RGBA")


def planet(R, tex, light=(-0.85, 0.2, 0.5), tilt=0.0, spin=0.0, limb=0.25, atmo=None, ambient=0.03, pad=0, atmo_k=1.0):
    g = Grid(R, pad + (3 if atmo else 0))
    lat, lon, p = surface(g, tilt, spin)
    rgb = tex(lat, lon, p)
    s, ndl = shade(g, light, ambient, limb)
    col = rgb * s[..., None]
    alpha = g.inside.astype(np.float32)
    if atmo is not None:
        L = unit(light)
        lit = np.clip((g.x * L[0] + g.y * L[1]) / np.maximum(g.d, 1e-6) * 0.8 + 0.45, 0, 1)
        rim = (1 - g.z) ** 3 * lit * atmo_k
        col = col * (1 - rim[..., None] * 0.6) + np.asarray(atmo, np.float32) * rim[..., None] * 0.9
        out = (~g.inside) & (g.d < 1.06)
        ha = np.clip(1 - (g.d - 1) / 0.06, 0, 1) ** 2 * lit * 0.8 * atmo_k
        col[out] = np.asarray(atmo, np.float32); alpha[out] = ha[out]
    side = g.W // SS
    return finish(col, alpha, (side, side))


def craters(p, n, seed, rmin, rmax, depth=0.25):
    """A factor (about 1) darkening crater floors and lighting their rims."""
    rng = np.random.default_rng(seed); f = np.ones_like(p[0])
    for _ in range(n):
        c = unit(rng.normal(size=3)); r = rng.uniform(rmin, rmax) * (1 if rng.random() < 0.8 else 2)
        ang = np.arccos(np.clip(p[0] * c[0] + p[1] * c[1] + p[2] * c[2], -1, 1))
        k = ang / r
        f = f * np.where(k < 1, 1 - depth * (1 - k ** 2) + 0.18 * depth * np.exp(-((k - 0.92) / 0.08) ** 2), 1 + 0.12 * depth * np.exp(-((k - 1.05) / 0.12) ** 2))
    return f


# ---------------------------------------------------------------------- the textures

def tex_mercury(lat, lon, p):
    n = fbm(p, 2.5, 5, 1)
    base = mix((120, 112, 104), (178, 168, 156), n)
    return base * craters(p, 90, 11, 0.03, 0.12)[..., None]


def tex_venus(lat, lon, p):
    n = fbm(p, 1.6, 5, 2, stretch=(1, 4, 1))
    w = fbm(p, 3, 4, 3)
    return mix(mix((206, 170, 112), (244, 222, 172), n), (250, 238, 205), w * 0.5)


_earth = None
def tex_earth(lat, lon, p):
    global _earth
    if _earth is None:
        raw = gzip.open(os.path.join(REPO, "apps", "earth", "earth_day.rgb.gz")).read()
        _earth = np.frombuffer(raw, np.uint8).reshape(512, 1024, 3).astype(np.float32)
    u = ((lon / (2 * math.pi) + 0.5) % 1.0) * 1023; v = (0.5 - lat / math.pi) * 511
    base = _earth[np.clip(v.astype(int), 0, 511), np.clip(u.astype(int), 0, 1023)]
    c = fbm(p, 2.2, 5, 4, stretch=(1, 2.2, 1))
    clouds = np.clip((c - 0.5) * 3.2, 0, 0.85)
    return mix(base, (250, 252, 255), clouds)


def tex_mars(lat, lon, p):
    n = fbm(p, 1.8, 6, 5)
    base = mix((120, 58, 36), (205, 112, 66), n * 1.3 - 0.1)
    base = mix(base, (230, 160, 110), np.clip((fbm(p, 4, 3, 6) - 0.55) * 3, 0, 0.5))
    base = base * craters(p, 25, 12, 0.03, 0.08, 0.15)[..., None]
    cap = np.clip((np.abs(lat) - 1.18) * 8 + (fbm(p, 6, 3, 7) - 0.5), 0, 1)
    return mix(base, (246, 244, 240), cap)


def banded(lat, p, stops, seed, wobble=0.06, grain=0.25):
    """Colour by latitude (stops: [(sin lat, (r, g, b)), ...] from the south up), with the bands' edges stirred."""
    t = np.sin(lat) + wobble * (fbm(p, 3, 5, seed, stretch=(1, 2.5, 1)) - 0.5) * 2
    ys = [s for s, _ in stops]; cols = np.array([c for _, c in stops], np.float32)
    out = np.empty(lat.shape + (3,), np.float32)
    for k in range(3): out[..., k] = np.interp(t, ys, cols[:, k])
    fine = fbm(p, 9, 3, seed + 1, stretch=(1, 6, 1))
    return out * (1 - grain / 2 + grain * fine)[..., None]


def tex_jupiter(lat, lon, p):
    cream, tan, brown, orange, pale = (236, 226, 206), (206, 170, 128), (150, 102, 72), (214, 146, 96), (220, 214, 200)
    stops = [(-1, (150, 140, 128)), (-0.82, (176, 160, 140)), (-0.6, pale), (-0.5, tan), (-0.42, cream), (-0.33, orange),
             (-0.24, brown), (-0.16, tan), (-0.06, cream), (0.06, (240, 230, 214)), (0.14, brown), (0.22, orange), (0.3, brown),
             (0.38, cream), (0.48, tan), (0.58, pale), (0.7, (190, 170, 150)), (0.85, (170, 156, 140)), (1, (150, 140, 128))]
    col = banded(lat, p, stops, 21, 0.035)
    # the Great Red Spot: an oval storm south of the equator, with a pale ring round it
    dlat, dlon = (lat - math.radians(-22)) / 0.11, (np.angle(np.exp(1j * (lon + 0.45)))) / 0.23
    r = np.sqrt(dlat ** 2 + dlon ** 2)
    swirl = fbm(p, 14, 3, 22)
    col = mix(col, (238, 222, 200), np.clip((1.35 - r) * 4, 0, 1) * (r > 0.95))
    col = mix(col, mix((196, 92, 62), (224, 132, 92), swirl), np.clip((1.0 - r) * 5, 0, 1))
    return col


def tex_saturn(lat, lon, p):
    stops = [(-1, (176, 168, 140)), (-0.7, (204, 186, 140)), (-0.45, (222, 202, 152)), (-0.3, (232, 212, 162)), (-0.15, (214, 190, 138)),
             (0, (240, 222, 174)), (0.15, (218, 194, 140)), (0.32, (232, 212, 160)), (0.5, (212, 190, 140)), (0.75, (190, 180, 150)), (1, (150, 160, 170))]
    return banded(lat, p, stops, 31, 0.02, 0.12)


def tex_uranus(lat, lon, p):
    stops = [(-1, (150, 206, 214)), (-0.4, (170, 222, 226)), (0, (176, 226, 230)), (0.5, (184, 230, 232)), (0.85, (206, 240, 240)), (1, (214, 244, 244))]
    return banded(lat, p, stops, 41, 0.02, 0.06)


def tex_neptune(lat, lon, p):
    stops = [(-1, (40, 70, 170)), (-0.6, (54, 92, 200)), (-0.35, (40, 72, 180)), (-0.1, (66, 110, 220)), (0.2, (58, 100, 214)), (0.6, (48, 84, 196)), (1, (40, 70, 170))]
    col = banded(lat, p, stops, 51, 0.04, 0.18)
    dlat, dlon = (lat - math.radians(-20)) / 0.08, np.angle(np.exp(1j * (lon + 0.4))) / 0.2
    r = np.sqrt(dlat ** 2 + dlon ** 2)
    col = mix(col, (20, 36, 110), np.clip((1 - r) * 4, 0, 1))
    streak = np.exp(-((lat - math.radians(-30)) / 0.035) ** 2) * np.clip(1 - np.abs(np.angle(np.exp(1j * (lon + 0.25)))) / 0.5, 0, 1)
    streak2 = np.exp(-((lat - math.radians(28)) / 0.03) ** 2) * np.clip(1 - np.abs(np.angle(np.exp(1j * (lon - 0.6)))) / 0.7, 0, 1)
    return mix(col, (236, 242, 255), (streak + streak2 * 0.8) * (0.5 + 0.6 * fbm(p, 10, 3, 52)))


def tex_pluto(lat, lon, p):
    n = fbm(p, 2.2, 5, 61)
    col = mix((150, 112, 86), (214, 184, 150), n)
    dark = np.exp(-((lat - math.radians(-5)) / 0.32) ** 2) * np.clip(1 - np.abs(np.angle(np.exp(1j * (lon + 1.1)))) / 0.9, 0, 1)
    col = mix(col, (88, 50, 36), dark * 0.85)
    # the heart (Tombaugh Regio): two round lobes and a point, bright nitrogen ice
    def lobe(clat, clon, r):
        ang = np.arccos(np.clip(np.sin(lat) * math.sin(clat) + np.cos(lat) * math.cos(clat) * np.cos(lon - clon), -1, 1))
        return np.clip((r - ang) / 0.05, 0, 1)
    heart = np.maximum(np.maximum(lobe(0.42, -0.2, 0.36), lobe(0.36, 0.33, 0.3)), lobe(0.05, 0.08, 0.2))
    return mix(col, (242, 230, 210), heart * (0.75 + 0.2 * n))


def tex_moon(lat, lon, p):
    maria = np.clip((fbm(p, 1.5, 4, 71) - 0.52) * 5, 0, 1)
    col = mix((176, 172, 166), (98, 96, 96), maria)
    return col * craters(p, 70, 72, 0.03, 0.11, 0.2)[..., None] * (0.92 + 0.16 * fbm(p, 8, 3, 73))[..., None]


def tex_rock(base, seed, n_craters=30):
    def t(lat, lon, p):
        n = fbm(p, 2.5, 4, seed)
        return mix(np.asarray(base) * 0.72, np.asarray(base) * 1.12, n) * craters(p, n_craters, seed + 1, 0.06, 0.18, 0.25)[..., None]
    return t


def tex_io(lat, lon, p):
    n = fbm(p, 2.5, 5, 81)
    col = mix((214, 196, 80), (246, 232, 140), n)
    spots = np.clip((fbm(p, 7, 3, 82) - 0.62) * 8, 0, 1)
    col = mix(col, (200, 96, 40), spots)
    return mix(col, (40, 30, 24), np.clip((fbm(p, 9, 2, 83) - 0.72) * 9, 0, 1))


def tex_europa(lat, lon, p):
    col = mix((210, 196, 176), (244, 238, 226), fbm(p, 2, 4, 91))
    cracks = np.clip(1 - np.abs(fbm(p, 4, 3, 92) - 0.5) * 30, 0, 1)
    return mix(col, (164, 96, 66), cracks * 0.8)


def tex_titan(lat, lon, p):
    return mix((196, 134, 52), (232, 170, 80), fbm(p, 1.5, 3, 101, stretch=(1, 3, 1)))


def tex_triton(lat, lon, p):
    col = mix((206, 180, 170), (240, 226, 218), fbm(p, 2.5, 4, 111))
    return mix(col, (182, 132, 122), np.clip((-np.sin(lat) - 0.2) * 2, 0, 0.6))


def tex_charon(lat, lon, p):
    col = mix((140, 136, 134), (196, 192, 188), fbm(p, 2.5, 4, 121))
    return mix(col, (130, 70, 54), np.clip((np.sin(lat) - 0.75) * 5, 0, 0.8)) * craters(p, 20, 122, 0.05, 0.14, 0.2)[..., None]


def sun(R, pad):
    g = Grid(R, pad)
    lat, lon, p = surface(g, 0.1, 0.0)
    gran = fbm(p, 22, 4, 131)
    mu = g.z
    core, edge = np.array((255, 222, 120), np.float32), np.array((228, 98, 18), np.float32)
    col = mix(edge, core, mu ** 0.7) * (0.82 + 0.34 * gran)[..., None] * (0.6 + 0.4 * mu ** 0.5)[..., None]
    rng = np.random.default_rng(132)
    for _ in range(4):                                                 # sunspots: a dark middle, a grey edge
        clat = rng.choice((-1, 1)) * rng.uniform(0.15, 0.4); clon = rng.uniform(-1.0, 1.0); r = rng.uniform(0.015, 0.032)
        ang = np.arccos(np.clip(np.sin(lat) * math.sin(clat) + np.cos(lat) * math.cos(clat) * np.cos(lon - clon), -1, 1))
        col = col * (1 - 0.45 * np.clip((r * 1.9 - ang) / 0.01, 0, 1))[..., None] * (1 - 0.5 * np.clip((r - ang) / 0.006, 0, 1))[..., None]
    alpha = g.inside.astype(np.float32)
    out = ~g.inside
    glow = np.exp(-(g.d - 1) * 7.5) * 0.95
    rays = 0.85 + 0.3 * vnoise(lattice(133), np.arctan2(g.y, g.x) * 6, g.d * 0.0, g.d * 0.0)   # (the glow a little uneven round it)
    col[out] = mix((255, 150, 50), (255, 214, 120), np.exp(-(g.d - 1) * 14))[out]
    edge = np.clip((1 + pad / R - g.d) / (0.35 * pad / R), 0, 1)              # (nothing left of it at the picture's edge)
    alpha[out] = np.clip(glow * rays * edge, 0, 1)[out]
    side = g.W // SS
    return finish(col, alpha, (side, side))


def ringed(R, tex, B, rings, light=(-0.85, 0.2, 0.5), tilt=0.0, w_px=None, h_px=None, ambient=0.03, body=True):
    """A planet with rings round its equator, seen B radians above the rings' plane: rings in front of the
    planet's lower half, behind its upper half. rings(r) -> (rgb array, alpha array) for r in planet radii."""
    g = Grid(R, 0, w_px, h_px)
    lat, lon, p = surface(g, tilt)
    s, _ = shade(g, light, ambient, 0.3)
    pc = tex(lat, lon, p) * s[..., None]
    sb = math.sin(B)
    v = g.y / sb; r = np.sqrt(g.x ** 2 + v ** 2)
    rc, ra = rings(r, g)
    front = v < 0                                                      # (the near side of the rings: below the middle)
    col = np.zeros(g.x.shape + (3,), np.float32); alpha = np.zeros(g.x.shape, np.float32)
    back = ~front
    col[back] = rc[back]; alpha[back] = ra[back]
    if body: col[g.inside] = pc[g.inside]; alpha[g.inside] = 1        # (the planet over the rings behind it)
    # the rings in front, over the planet
    a = np.where(front, ra, 0)[..., None]
    col = col * (1 - a) + rc * a
    alpha = np.where(front, alpha + ra * (1 - alpha), alpha)
    return finish(col, alpha, (g.W // SS, g.H // SS))


def saturn_rings(r, g):
    prof = [(1.11, 0.0), (1.24, 0.08), (1.25, 0.22), (1.52, 0.3), (1.53, 0.8), (1.75, 0.95), (1.94, 0.85), (1.95, 0.06), (2.02, 0.12),
            (2.03, 0.72), (2.2, 0.62), (2.21, 0.1), (2.22, 0.6), (2.27, 0.5), (2.28, 0.0)]
    a = np.interp(r, [x for x, _ in prof], [y for _, y in prof])
    stri = 0.85 + 0.3 * vnoise(lattice(141), r * 40, r * 0, r * 0)
    col = mix((150, 132, 104), (236, 220, 186), np.interp(r, (1.2, 1.6, 1.9, 2.3), (0.2, 0.9, 1.0, 0.75)))
    lit = np.clip(0.75 + 0.35 * (g.x / np.maximum(r, 1e-6)) * -1, 0.55, 1.05)   # (a little brighter on the Sun's side)
    return col * (stri * lit)[..., None], np.clip(a * stri, 0, 1)


def uranus_rings(r, g):
    a = np.zeros_like(r)
    for rr, w, k in ((1.64, 0.012, 0.35), (1.73, 0.01, 0.3), (1.84, 0.012, 0.35), (2.0, 0.02, 0.7)):
        a = a + k * np.exp(-((r - rr) / w) ** 2)
    return np.broadcast_to(np.array((190, 200, 210), np.float32), r.shape + (3,)).copy(), np.clip(a, 0, 1)


def comet(w, h):
    """Halley's comet close up: the nucleus, its glowing coma, the straight blue gas tail and the curved
    dusty one, streaming away from the Sun (off the picture, bottom left)."""
    k = 2
    j, i = np.mgrid[0:h * k, 0:w * k].astype(np.float32) + 0.5
    x, y = i / k, j / k
    nx, ny = 112.0, 330.0
    dx, dy = x - nx, y - ny
    r = np.sqrt(dx * dx + dy * dy)
    th = math.radians(-30)                                             # the gas tail: straight away from the Sun
    s = dx * math.cos(th) + dy * math.sin(th); t = -dx * math.sin(th) + dy * math.cos(th)
    ion = np.where(s > 0, np.exp(-(t / (3 + 0.045 * s)) ** 2) * np.exp(-s / 300), 0)
    ion = ion * (0.75 + 0.5 * vnoise(lattice(151), s * 0.03, t * 0.25, s * 0))
    ang = np.arctan2(dy, dx)                                           # the dust tail: curving, spreading
    centre = th + 0.32 + 0.0011 * r
    width = 0.09 + 0.0011 * r
    dust = np.where(r > 4, np.exp(-((np.angle(np.exp(1j * (ang - centre)))) / width) ** 2) * np.exp(-r / 210), 0)
    dust = dust * (0.8 + 0.4 * vnoise(lattice(152), ang * 30, r * 0.02, r * 0))
    coma = np.exp(-(r / 16) ** 1.4) + 0.35 * np.exp(-r / 55)
    col = (np.array((120, 180, 255), np.float32) * ion[..., None] * 1.1 + np.array((255, 232, 186), np.float32) * dust[..., None] * 1.0
           + np.array((235, 248, 255), np.float32) * coma[..., None])
    a = np.clip(ion * 0.95 + dust * 0.9 + coma, 0, 1)
    a = a * np.clip((w - x) / 140, 0, 1) ** 1.5 * np.clip(y / 70, 0, 1)        # (faded out at the picture's right and top edges)
    col = col / np.maximum(a, 1e-3)[..., None]
    # the nucleus: a small dark lump, lit from the Sun's side
    lump = r < (7 + 1.6 * np.sin(ang * 3 + 0.5) + 1.0 * np.sin(ang * 5))
    litk = np.clip(0.5 - (dx * -0.7 + dy * 0.7) / 9, 0, 1)
    col[lump] = mix((60, 56, 52), (170, 162, 150), litk)[lump]; a[lump] = 1
    return finish(col, a, (w, h))


def glow(r, rgb):
    """A soft round glow (the overview's comet head)."""
    s = 2 * r + 1; k = 4
    j, i = np.mgrid[0:s * k, 0:s * k].astype(np.float32) + 0.5
    d = np.sqrt((i / k - s / 2) ** 2 + (j / k - s / 2) ** 2) / r
    a = np.clip(np.exp(-d * 3.2) * 1.3, 0, 1) * (d < 1)
    return finish(np.broadcast_to(np.array(rgb, np.float32), a.shape + (3,)).copy(), a, (s, s))


# ---------------------------------------------------------------------- what's made

PLANETS = [  # (name, texture, overview radius px, close-up radius px, extra)
    ("mercury", tex_mercury, 3, 96, {}),
    ("venus", tex_venus, 4.5, 108, {"atmo": (250, 236, 200), "atmo_k": 0.7}),
    ("earth", tex_earth, 4.5, 104, {"atmo": (110, 170, 255), "spin": -1.4, "tilt": 0.3}),
    ("mars", tex_mars, 3.5, 100, {"atmo": (236, 170, 130), "atmo_k": 0.4, "tilt": 0.25}),
    ("jupiter", tex_jupiter, 10, 122, {"limb": 0.45}),
    ("saturn", tex_saturn, 8, 76, {}),
    ("uranus", tex_uranus, 6, 96, {"atmo": (200, 240, 245), "atmo_k": 0.6, "tilt": 1.2, "limb": 0.4}),
    ("neptune", tex_neptune, 6, 96, {"atmo": (120, 160, 255), "atmo_k": 0.6, "limb": 0.4}),
    ("pluto", tex_pluto, 2.5, 92, {"spin": 0.0, "tilt": 0.2}),
]
MOONS = [  # (name, texture, diameter px in the close-up)
    ("moon", tex_moon, 30), ("phobos", tex_rock((120, 100, 86), 161, 12), 10), ("deimos", tex_rock((150, 132, 112), 163, 8), 8),
    ("io", tex_io, 15), ("europa", tex_europa, 13), ("ganymede", tex_rock((150, 136, 120), 165, 25), 18), ("callisto", tex_rock((96, 86, 76), 167, 40), 17),
    ("enceladus", tex_rock((236, 238, 240), 169, 10), 9), ("rhea", tex_rock((190, 186, 180), 171, 20), 12), ("titan", tex_titan, 18),
    ("miranda", tex_rock((176, 176, 176), 173, 10), 8), ("ariel", tex_rock((200, 196, 192), 175, 12), 11), ("umbriel", tex_rock((110, 108, 106), 177, 12), 11),
    ("titania", tex_rock((186, 172, 162), 179, 16), 13), ("oberon", tex_rock((170, 150, 140), 181, 18), 13),
    ("proteus", tex_rock((120, 116, 112), 183, 10), 9), ("triton", tex_triton, 18), ("charon", tex_charon, 46),
]


def main():
    os.makedirs(OUT, exist_ok=True)
    index = {}
    mini = bytearray()
    def put_mini(name, img):
        index[name] = ["mini.rgba.gz", len(mini), img.width, img.height]; mini.extend(img.tobytes())
    def put_big(name, img):
        fn = name + ".rgba.gz"
        with gzip.GzipFile(os.path.join(OUT, fn), "wb", 9, mtime=0) as f: f.write(img.tobytes())
        index[name] = [fn, 0, img.width, img.height]
        print("  %s: %dx%d" % (name, img.width, img.height))
    # the overview's planets, lit from each direction (k: the Sun is at angle 2 pi k / ANGLES on the screen, y down)
    for name, tex, r_ov, r_big, ex in PLANETS:
        for k in range(ANGLES):
            a = 2 * math.pi * k / ANGLES
            light = (math.cos(a), -math.sin(a), 0.35)
            if name == "saturn":
                img = ringed(int(r_ov), tex, math.radians(44), saturn_rings, light, w_px=int(r_ov * 4.7) + 2, h_px=int(r_ov * 3.3) + 2, ambient=0.12)
            else:
                R = max(2, int(round(r_ov * 2)))
                g_img = planet(R, tex, light, ex.get("tilt", 0.0), ex.get("spin", 0.0), ex.get("limb", 0.25), None, 0.12)
                img = g_img.resize((int(round(r_ov * 2)) + 1,) * 2, Image.LANCZOS)
            put_mini("%s_%d" % (name, k), img)
    print("overview planets: %d" % (len(PLANETS) * ANGLES))
    for name, tex, d in MOONS:
        R = max(4, d)
        img = planet(R, tex, (-0.85, 0.2, 0.5), 0.0, 0.0, 0.2, None, 0.04)
        put_mini("moon_" + name, img.resize((d, d), Image.LANCZOS))
    # the Earth to scale beside the giants and the Sun
    for d in (3, 16, 22, 48, 50):                                       # (the Sun, Saturn, Jupiter, Uranus, Neptune)
        e = planet(max(8, d), tex_earth, (-0.85, 0.2, 0.5), 0.3, -1.4, 0.2, (110, 170, 255), 0.05)
        put_mini("earth_%d" % d, e.resize((d + 2, d + 2), Image.LANCZOS))
    put_mini("sun_small", sun(13, 12))
    put_mini("comet_head", glow(6, (220, 240, 255)))
    with gzip.GzipFile(os.path.join(OUT, "mini.rgba.gz"), "wb", 9, mtime=0) as f: f.write(bytes(mini))
    print("mini: %d KB raw" % (len(mini) // 1024))
    # the close-ups
    put_big("big_sun", sun(168, 52))
    for name, tex, r_ov, r_big, ex in PLANETS:
        if name == "saturn":
            img = ringed(r_big, tex, math.radians(20), saturn_rings, w_px=int(r_big * 4.7), h_px=int(r_big * 2.3))
        elif name == "uranus":
            body = planet(r_big, tex, (-0.85, 0.2, 0.5), ex["tilt"], 0.0, ex["limb"], ex["atmo"], 0.03, 0, ex["atmo_k"])
            rings = ringed(r_big, tex, math.radians(62), uranus_rings, w_px=int(r_big * 4.2), h_px=int(r_big * 3.8), body=False)
            img = rings.copy(); img.alpha_composite(body, ((img.width - body.width) // 2, (img.height - body.height) // 2))
            fa = np.asarray(rings).copy(); fa[: fa.shape[0] // 2, :, 3] = 0          # (the rings' near half over the planet again)
            img.alpha_composite(Image.fromarray(fa, "RGBA"))
        else:
            img = planet(r_big, tex, (-0.85, 0.2, 0.5), ex.get("tilt", 0.0), ex.get("spin", 0.0), ex.get("limb", 0.25), ex.get("atmo"), 0.03, 0, ex.get("atmo_k", 1.0))
        put_big("big_" + name, img)
    put_big("big_comet", comet(470, 470))
    json.dump(index, open(os.path.join(OUT, "index.json"), "w"), indent=0, sort_keys=True)
    print("wrote", os.path.relpath(OUT, REPO))


if __name__ == "__main__":
    main()
