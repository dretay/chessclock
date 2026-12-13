"""Ant farm: a colony in a glass farm that digs, forages and grows, day after day.

The ants dig tunnels and rooms (a royal room for the queen, a nursery, a pantry, more as they go),
carrying each load of sand up to the hill by the entrance, which grows. The queen lays eggs; nurses
look after them; eggs become larvae, then pupae, then new ants, as long as there's food in the
pantry. The farm is kept (APP_DATA/farm.json), so it's a little further on each day. The sun and the
moon are where they really are (astro.py; the place: the time zone's city), rising, crossing and setting
behind the hills; day, dusk and night follow the sun, and at night the sky goes dark and the ants slow down.

Every ant has a name and a job, and (with colour-coded ants, the default) its job's colour: diggers
orange, foragers green, nurses pink, the guard red; the queen wears a crown. Now and then a bit of food
turns up on the ground (sooner when the pantry's empty): a scout finds it, carries a piece home leaving
a scent trail, and the others follow the trail out. Nurses carry the queen's eggs to the nursery and
food to the queen and the larvae; a new ant comes out with a sparkle, pale at first. Every twenty
minutes or so something happens: rain (everyone inside, the doors plugged), a beetle (the guard chases
it off), a cave-in (the diggers clear it), a strawberry (a team carries it in). At night the ants
sleep near the queen.

It runs on its own, nothing to do but watch: what's happening is told top right (the ant it's about
ringed), between ant facts. Taps do nothing; press and hold two seconds for Settings (speed, facts,
colours, a new farm; Device settings, Apps).

On a desktop (tools/snap.py):
  ANT_FB      the screen: /dev/fb0, or a plain file (800x480 XRGB)
  ANT_LIB     fx/libantfx.so (.dylib on a Mac)
  ANT_BROOD_X the brood grows this many times as fast (with APP_SIM)
  ANT_EVENT_EVERY=MIN,MAX  seconds between events; ANT_EVENTS=rain,beetle,...  these first, in turn
  and appkit's APP_FONTS, APP_SIM, APP_NOW, APP_SEED
"""
import ctypes, json, math, os, random, sys, time
from collections import deque

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import appkit                                                   # noqa: E402
from appkit import W, H, SIM, font, wrap                        # noqa: E402
SYSTEM, DATA, PICKER, DEVICE = appkit.paths(HERE)

from PIL import Image, ImageDraw                    # noqa: E402
import facts                                                    # noqa: E402
import astro                                                    # noqa: E402

CONF = os.path.join(DATA, "antfarm.conf")
SAVE = os.path.join(DATA, "farm.json")
DEVICE_CONF = os.path.join(os.path.dirname(os.path.abspath(DATA)), "device.conf")
ZONE_LINK = os.path.join(os.path.dirname(os.path.abspath(DATA)), "system", "localtime")

# the farm: the whole screen but a bar along the bottom (the time, who's who); sky above the ground, sand below
BAR_H = 52
GX0, GY0, GX1, GY1 = 0, 0, W, H - BAR_H
SURF = 82                                        # the ground's level (the sand's top)
OLD_GX0, OLD_NS = 18, 75                         # (farms saved before: in a wooden frame, 18 px in)
SAND = (GX0, SURF, GX1, GY1)
MARGIN = 14                                      # tunnels keep this far from the glass's edges
STEP = 4.0                                       # a dig: the tunnel this much longer
TUNNEL_R = 7.5                                   # a tunnel's half-width
SURF_STEP = 10                                   # the ground's walking points, this far apart
NS = (GX1 - GX0 - 16) // SURF_STEP + 1           # how many
MOUND_CELL = 4
FPS = 15
ANT_SIZE = 1.7                                   # (1: 12 px long)
LIFT = 5                                         # an ant on the ground: its middle this far above it
MAX_ANTS = 36
BROOD_SECS = {"egg": 15 * 60, "larva": 15 * 60, "pupa": 15 * 60}     # (a new ant 45 minutes after its egg)
LAY_SECS = 6 * 60
SPEEDS = {"calm": 24.0, "busy": 40.0}            # walking, px a second (by day)
SPEED_LABELS = {"calm": "Calm", "busy": "Busy"}
FACT_SECS = 40
FOOD_EVERY = (180, 480)                          # (seconds between bits of food turning up; a hungry colony: FOOD_SOON)
FOOD_SOON = (30, 90)
DIGS_PER_HOUR = 150                              # the colony's digging, by day: 600 px of tunnel an hour (the farm full in a day or two)
FULL = 1800                                      # points dug when the farm's full (then they keep it tidy)
NEWS_SECS = 10                                   # something happening: told this long
TRAIL_SECS, TRAIL_MAX = 90, 260                  # a scent trail's dots: how long they last, how many at most
CALLOW_SECS = 20 * 60                            # a new ant: pale, darkening over this long
SPARKLE_SECS = 1.6
RAIN_SECS = 120
EVENT_EVERY = tuple(float(v) for v in os.environ["ANT_EVENT_EVERY"].split(",")) if os.environ.get("ANT_EVENT_EVERY") else (20 * 60, 40 * 60)
BROOD_X = float(os.environ.get("ANT_BROOD_X", "1")) if SIM else 1.0
BAR_TOP, BAR_LOW = (74, 50, 30), (40, 26, 15)      # the bar: dark soil
SAND_TOP, SAND_LOW = (226, 192, 140), (176, 132, 86)
TUNNEL, RIM = (150, 112, 74), (176, 136, 90)
DARK, DARK_K = (16, 20, 38), 0.36    # night: the dirt and the hill this much of the way to DARK (the sky's already dark)
TEXT = (255, 255, 255)
GOLD, GOLD_TEXT = (255, 200, 80), (30, 20, 8)


def rgb32(c): return (c[0] << 16) | (c[1] << 8) | c[2]


class Words:
    """Draws on a picture, and the same shapes in a mask (where the words are)."""
    def __init__(self, img, mask): self.d, self.m = ImageDraw.Draw(img), ImageDraw.Draw(mask)
    def textlength(self, *a, **k): return self.d.textlength(*a, **k)
    def text(self, xy, s, font, fill): self.d.text(xy, s, font=font, fill=fill); self.m.text(xy, s, font=font, fill=255)
    def ellipse(self, box, fill, outline=None): self.d.ellipse(box, fill=fill, outline=outline); self.m.ellipse(box, fill=255, outline=255)
    def polygon(self, pts, fill, outline=None): self.d.polygon(pts, fill=fill, outline=outline); self.m.polygon(pts, fill=255, outline=255)


def food(kind):
    """(its name, its colour) of a kind of food."""
    for k, words, rgb in facts.FOODS + [facts.STRAWBERRY]:
        if k == kind: return words, rgb
    return "some food", (200, 160, 100)


class Fx:
    def __init__(self):
        lib = os.environ.get("ANT_LIB") or os.path.join(HERE, "fx", "libantfx.so")
        fx = self.fx = ctypes.CDLL(lib)
        F, I, U = ctypes.c_float, ctypes.c_int, ctypes.c_uint32
        fx.afx_open.argtypes = [ctypes.c_char_p]
        fx.afx_blit.argtypes = [I, I, I, I, ctypes.c_char_p, I]
        fx.afx_read.argtypes = [I, I, I, I, ctypes.c_char_p]
        fx.afx_show.argtypes = [I, I, I, I]
        fx.afx_sand.argtypes = [I, I, I, I, U, U]
        fx.afx_carve.argtypes = [F, F, F, I]
        fx.afx_ant.argtypes = [F, F, F, F, F, I, U, I]
        fx.afx_style.argtypes = [U, F, I]
        fx.afx_overlay.argtypes = [I, I, I, I, ctypes.c_char_p]
        fx.afx_limit(GY1)                                              # (the ants: never over the bar)
        if fx.afx_open(os.environ.get("ANT_FB", "/dev/fb0").encode()) != 0: sys.exit("antfarm: couldn't open the screen")
        fx.afx_rotate(int(appkit.rotated(DEVICE_CONF)))                 # (the screen upside down: Device settings > Display)
        fx.afx_sand(GX0, SURF, GX1, GY1, rgb32(TUNNEL), rgb32(RIM))

    def blit(self, img, x, y, to_screen=True):
        img = img.convert("RGB"); self.fx.afx_blit(x, y, img.width, img.height, img.tobytes(), 1 if to_screen else 0)

    def read(self, box):
        x0, y0, x1, y1 = box
        buf = ctypes.create_string_buffer((x1 - x0) * (y1 - y0) * 3)
        self.fx.afx_read(x0, y0, x1 - x0, y1 - y0, buf)
        return Image.frombytes("RGB", (x1 - x0, y1 - y0), buf.raw)


# ---------------------------------------------------------------------- pictures

def at_night(c, night):
    """A colour of the dirt (or the hill), darkened at night."""
    return tuple(int(v + (d - v) * DARK_K) for v, d in zip(c, DARK)) if night else tuple(c)


def sand_picture(seed, stone=None):
    """The sand: lighter at the top, layers of slightly different sand, grains, pebbles."""
    w, h = SAND[2] - SAND[0], SAND[3] - SAND[1]
    rng = random.Random(seed)
    # Paint continuous sediment beds. Their fine seams follow the same contours.
    img = Image.new("RGB", (w, h), (185, 135, 100))
    d = ImageDraw.Draw(img)
    beds = [(0, (98, 77, 52)), (11, (134, 100, 66)), (24, (203, 162, 112)),
            (68, (223, 183, 132)), (115, (203, 148, 107)), (126, (187, 127, 91)),
            (157, (208, 154, 111)), (218, (191, 145, 111)), (260, (210, 168, 121)),
            (305, (184, 139, 104)), (344, (166, 122, 91))]
    for depth, color in beds:
        phase = rng.uniform(0, math.tau)
        contour = [(x, depth + min(depth / 4, 6) * math.sin(x / 82 + phase)
                    + min(depth / 8, 3) * math.sin(x / 29 + phase)) for x in range(0, w + 12, 12)]
        d.polygon([*contour, (w, h), (0, h)], fill=color)
        if depth:
            d.line(contour, fill=tuple(min(255, c + 11) for c in color), width=1)
    for _ in range(w * h // 18):
        x, y = rng.randrange(w), rng.randrange(h)
        tint = rng.choice((-9, -5, 6, 10))
        color = tuple(max(0, min(255, c + tint)) for c in img.getpixel((x, y)))
        d.line((x, y, x + rng.choice((0, 0, 1, 2)), y), fill=color)
    # Tapered rootlets follow the upper soil, forking from a few larger roots.
    for x in range(9, w, 37):
        px, py = x + rng.randrange(-8, 9), 0
        segments = rng.randrange(3, 9)
        for i in range(segments):
            nx, ny = px + rng.randrange(-6, 7), py + rng.randrange(3, 9)
            d.line((px, py, nx, ny), fill=(173, 137, 92), width=2 if i < 2 else 1)
            if i % 2 == 1:
                side = rng.choice((-1, 1))
                d.line([(px, py), (px + 5*side, py + 2), (px + 9*side, py + 7)], fill=(185, 149, 102))
            px, py = nx, ny
    # Filter the pebble artwork separately so the sand keeps its fine grain.
    pebble = Image.new("RGBA", (36, 36))
    d = ImageDraw.Draw(pebble)
    for _ in range(70):                                          # pebbles
        px, py = rng.randrange(4, w - 4), rng.randrange(14, h - 4)
        r = rng.uniform(1.5, 4.5); g = rng.randrange(120, 170)
        col = (g + 10, g, g - 12)
        pebble.paste((0, 0, 0, 0), (0, 0, 36, 36))
        d.ellipse((18 - r * 2.6, 18 - r * 2, 18 + r * 2.6, 18 + r * 2), fill=col)
        d.ellipse((18 - r * 1.2, 18 - r * 1.4, 18, 18 - r * 0.2), fill=tuple(min(255, c + 30) for c in col))
        stamp = pebble.resize((18, 18), Image.Resampling.LANCZOS)
        img.paste(stamp, (px - 9, py - 9), stamp)
    if stone:
        cx, cy = stone[0] - GX0, stone[1] - SURF
        # A rounded water-worn cobble, with an oblique mineral vein under the patina.
        for dy in range(-20, 21):
            for dx in range(-35, 36):
                u, v = dx / 33, (dy + 0.12 * dx) / 17
                depth = 1 - u*u - v*v
                if depth <= 0: continue
                light = 24 * math.sqrt(depth) - 14 * u - 15 * v
                vein = abs(dy + 0.32 * dx - 2 * math.sin(dx / 7))
                grain = rng.randrange(-5, 6) + (12 if vein < 1.4 else 0)
                img.putpixel((cx + dx, cy + dy), tuple(int(c + light + grain) for c in (112, 105, 91)))
    return img


SKY = {"day": ((120, 176, 232), (206, 230, 248)), "dusk": ((60, 64, 130), (246, 160, 110)), "night": ((10, 14, 36), (30, 40, 76))}


# where the farm is, for the sun and the moon: the time zone's city (as Night sky has it)
ZONE_PLACE = {"America/New_York": (40.71, -74.01), "America/Chicago": (41.88, -87.63), "America/Denver": (39.74, -104.99),
              "America/Phoenix": (33.45, -112.07), "America/Los_Angeles": (34.05, -118.24), "America/Anchorage": (61.22, -149.90),
              "Pacific/Honolulu": (21.31, -157.86), "America/Halifax": (44.65, -63.57), "America/Puerto_Rico": (18.47, -66.11),
              "America/Mexico_City": (19.43, -99.13), "Europe/London": (51.51, -0.13), "Europe/Paris": (48.86, 2.35),
              "Europe/Athens": (37.98, 23.73), "Asia/Dubai": (25.20, 55.27), "Asia/Shanghai": (31.23, 121.47),
              "Asia/Tokyo": (35.68, 139.69), "Australia/Sydney": (-33.87, 151.21)}


def place():
    """(latitude, longitude): the time zone's city; else the zone's middle (its offset), 40 degrees north."""
    zone = None
    for path in (ZONE_LINK, "/etc/localtime"):
        try:
            z = os.readlink(path)
            if "zoneinfo/" in z: zone = z.split("zoneinfo/", 1)[1]; break
        except OSError: pass
    zone = zone or os.environ.get("TZ", "").lstrip(":")
    if zone in ZONE_PLACE: return ZONE_PLACE[zone]
    return 40.0, time.localtime().tm_gmtoff / 240.0


DAY_ALT, NIGHT_ALT = 2.0, -8.0                   # the sun this high: day; this low: night; between: dawn or dusk
SKY_TOP_Y, SKY_ARC = 15, 68                      # the sky: a body straight up this far down it; at the horizon, this much lower
SUN_R, MOON_R = 12, 10


def daypart(alt):
    """Day, dusk (or dawn) or night, by how high the sun is."""
    if alt >= DAY_ALT: return "day"
    if alt >= NIGHT_ALT: return "dusk"
    return "night"


def sky_xy(alt, az, lat, w):
    """Where a body at (alt, az) goes in the sky strip: across by its direction (looking south, the east
    on the left; south of the equator, looking north, the east on the right), up by its height."""
    v = az if lat >= 0 else (az + 180) % 360
    u = min(1.0, max(0.0, (v - 60) / 240))
    x = 20 + u * (w - 40)
    up = (min(alt, 60) / 60) ** 0.7 if alt > 0 else alt / 60       # (a low winter sun: still up in the sky)
    return x, SKY_TOP_Y + SKY_ARC * (1 - up)


# ---------------------------------------------------------------------- the colony

class Ant:
    __slots__ = ("x", "y", "ang", "phase", "role", "name", "node", "way", "then", "carry", "carry_rgb", "wait", "busy", "seed", "kind", "home",
                 "greeted", "greeting_until", "born", "crumb", "helping", "laid", "brood")

    def __init__(self, role, node, x, y, rng, name=""):
        self.role, self.node, self.x, self.y, self.name = role, node, x, y, name
        self.ang, self.phase = rng.uniform(0, 6.28), rng.uniform(0, 6.28)
        self.way = []            # points to walk through
        self.then = None         # what to do on arriving
        self.carry, self.carry_rgb = 0, 0
        self.wait = 0.0          # seconds to stand still (resting, digging, cleaning)
        self.busy = ""           # what it's doing, in words
        self.seed = rng.random() * 100
        self.kind = {"queen": 1, "guard": -1}.get(role, 0)
        self.greeted = False
        self.greeting_until = 0.0
        self.home = None
        self.born = None         # when it came out of its cocoon (new ants are pale for a while)
        self.crumb = None        # the food on the ground it's bringing a piece of (it leaves a scent trail home)
        self.helping = None      # (a digger) the food it was called to help carry
        self.laid = None         # where it left its last dot of scent
        self.brood = None        # (a nurse) the egg it's carrying


class Farm:
    """The tunnels (a graph: the ground's walking points, then every point dug), the rooms, the hill,
    food, brood; saved as JSON."""

    def __init__(self, rng):
        self.rng = rng
        self.nx, self.ny, self.nr, self.adj = [], [], [], []
        self.mound = [0.0] * ((GX1 - GX0) // MOUND_CELL + 1)
        for i in range(NS):
            x = GX0 + 8 + i * SURF_STEP
            self.add_node(x, SURF - 3, 0)
            if i: self.link(i - 1, i)
        self.entrances = []      # (surface node, first tunnel node)
        self.tips = []           # tunnels being dug: {"node", "heading", "left", "then"}
        self.rooms = []          # {"node", "purpose", "rx", "ry", "k"} (k: how far dug, 0..1)
        self.crumbs = []         # food on the ground: {"x", "kind", "left"}
        self.pantry = []         # food stored: [x, y, rgb]
        self.brood = []          # [x, y, stage, age]
        self.created = time.time()
        self.sand_seed = rng.randrange(1 << 30)
        stone_x = rng.choice((138, 662)) + rng.randint(-32, 32)
        self.stone = [stone_x, rng.randint(235, 360)]
        self.fresh = []
        self.workers = 10
        self.crew = []           # the workers' [name, job], the first ten then each new one as it's born
        self.grid = {}
        self.lay_at = 0.0

    # -- the graph

    def add_node(self, x, y, r):
        self.nx.append(float(x)); self.ny.append(float(y)); self.nr.append(float(r)); self.adj.append([])
        i = len(self.nx) - 1
        if i >= NS: self.grid.setdefault((int(x) // 16, int(y) // 16), []).append(i)
        return i

    def link(self, a, b):
        if b not in self.adj[a]: self.adj[a].append(b); self.adj[b].append(a)

    def near(self, x, y, dist, skip=()):
        """Dug points within dist of (x, y) (not those in skip)."""
        out = []
        gx, gy = int(x) // 16, int(y) // 16
        for cx in range(gx - 2, gx + 3):
            for cy in range(gy - 2, gy + 3):
                for i in self.grid.get((cx, cy), ()):
                    if i in skip: continue
                    if (self.nx[i] - x) ** 2 + (self.ny[i] - y) ** 2 < dist * dist: out.append(i)
        return out

    def path(self, a, b):
        """The points from a to b (breadth first), or None."""
        if a == b: return [a]
        prev = {a: None}; q = deque([a])
        while q:
            n = q.popleft()
            for m in self.adj[n]:
                if m not in prev:
                    prev[m] = n
                    if m == b:
                        out = [m]
                        while prev[out[-1]] is not None: out.append(prev[out[-1]])
                        return out[::-1]
                    q.append(m)
        return None

    def surface_y(self, x):
        i = max(0, min(len(self.mound) - 1, int((x - GX0) // MOUND_CELL)))
        return SURF - self.mound[i]

    def surface_node(self, x):
        return max(0, min(NS - 1, int(round((x - GX0 - 8) / SURF_STEP))))

    def settle_surface(self):
        for i in range(NS): self.ny[i] = self.surface_y(self.nx[i]) - LIFT

    def room(self, purpose):
        for r in self.rooms:
            if r["purpose"] == purpose and r["k"] >= 0.5: return r
        return None

    # -- digging

    def start_entrance(self, x, fx=None):
        """A new way in from the ground at x: a tunnel heading down."""
        s = self.surface_node(x)
        n = self.add_node(self.nx[s], SURF + 2, TUNNEL_R)
        self.link(s, n); self.entrances.append((s, n))
        if fx: fx.fx.afx_carve(self.nx[n], SURF + 2, TUNNEL_R, 1)
        self.tips.append({"node": n, "heading": math.pi / 2 + self.rng.uniform(-0.3, 0.3), "left": self.rng.uniform(60, 110), "then": "room", "chain": [n],
                          "force": not self.rooms})

    def dig(self, tip, fx, to_screen=True):
        """The tunnel at tip a step longer (or its room bigger): what's carved, carved. Returns False when
        the tip has finished."""
        if "room" in tip:
            r = tip["room"]; r["k"] = min(1.0, r["k"] + 0.12)
            self.carve_room(r, fx, to_screen)
            return r["k"] < 1.0
        n = tip["node"]; x, y = self.nx[n], self.ny[n]
        h = tip["heading"] + self.rng.uniform(-0.38, 0.38)
        # steering: no steep climbs; along the bottom, not into it; off the side walls; down from the top
        if math.sin(h) < -0.35: h = -h
        if y > GY1 - MARGIN - 24 and math.sin(h) > 0.1: h = 0.1 if math.cos(h) >= 0 else math.pi - 0.1
        if x < GX0 + MARGIN + 30 and math.cos(h) < 0: h = math.pi - h
        if x > GX1 - MARGIN - 30 and math.cos(h) > 0: h = math.pi - h
        if y < SURF + 40 and math.sin(h) < 0.2: h = h * 0.7 + (math.pi / 2) * 0.3
        nx, ny = x + STEP * math.cos(h), y + STEP * math.sin(h)
        if not (GX0 + MARGIN < nx < GX1 - MARGIN and SURF + 3 < ny < GY1 - MARGIN):      # (off the edge: turn, try again)
            tip["stuck"] = tip.get("stuck", 0) + 1
            tip["heading"] = math.pi / 2 if ny <= SURF + 3 else h + math.pi / 2
            return tip["stuck"] < 6                              # (cornered: that tunnel's done)
        if "home" not in tip:                                   # (where it starts from: not a tunnel to join)
            tip["home"] = self.near(self.nx[tip["chain"][0]], self.ny[tip["chain"][0]], 40 + self.nr[tip["chain"][0]])
        recent = set(tip["chain"][-8:]) | set(tip["home"]) if len(tip["chain"]) < 12 else set(tip["chain"][-8:])
        hits = self.near(nx, ny, 28, recent)
        if hits:
            j = min(hits, key=lambda i: (self.nx[i] - nx) ** 2 + (self.ny[i] - ny) ** 2)
            dd = math.hypot(self.nx[j] - nx, self.ny[j] - ny)
            if dd < 11:                                          # (broke through into another tunnel: join it)
                self.link(n, j); self.carve_line(x, y, self.nx[j], self.ny[j], TUNNEL_R, fx, to_screen); return False
            away = math.atan2(ny - self.ny[j], nx - self.nx[j])  # (getting close: steer off)
            h = h + 0.5 * math.sin(away - h)
            nx, ny = x + STEP * math.cos(h), y + STEP * math.sin(h)
        if self.stone:
            sx, sy = self.stone
            # Reserve room for a chamber as well as its approaching tunnel.
            if ((nx - sx) / 72) ** 2 + ((ny - sy) / 42) ** 2 < 1:
                h = math.atan2((y - sy) / 42**2, (x - sx) / 72**2)
                h += math.pi / 2 if math.cos(h + math.pi / 2 - tip["heading"]) > 0 else -math.pi / 2
                nx, ny = x + STEP * math.cos(h), y + STEP * math.sin(h)
        m = self.add_node(nx, ny, TUNNEL_R); self.link(n, m)
        self.carve_line(x, y, nx, ny, TUNNEL_R, fx, to_screen)
        tip["node"], tip["heading"], tip["stuck"] = m, h * 0.85 + tip.get("aim", h) * 0.15, 0
        tip["chain"].append(m); tip["chain"] = tip["chain"][-30:]
        tip["left"] -= STEP
        if tip["left"] <= 0:
            if tip["then"] == "room" and (tip.get("force") or len(self.near(nx, ny, 44, set(tip["chain"]))) == 0):
                purposes = [p for p in ("queen", "nursery", "pantry") if not any(r["purpose"] == p for r in self.rooms)]
                r = {"node": m, "purpose": purposes[0] if purposes else "room", "rx": self.rng.uniform(22, 32), "ry": self.rng.uniform(11, 15), "k": 0.0}
                self.rooms.append(r); tip["room"] = r
                self.nr[m] = r["rx"]
                return True
            return False
        return True

    def carve_line(self, x0, y0, x1, y1, r, fx, to_screen):
        n = max(1, int(math.hypot(x1 - x0, y1 - y0) / 2))
        for k in range(n + 1):
            fx.fx.afx_carve(x0 + (x1 - x0) * k / n, y0 + (y1 - y0) * k / n, r, 1 if to_screen else 0)

    def carve_room(self, r, fx, to_screen):
        """Sweep connected hollows along the chamber floor as excavation advances."""
        n = r["node"]; cx, cy = self.nx[n], self.ny[n]
        k = r["k"]; rx, ry = max(TUNNEL_R, r["rx"] * k), max(TUNNEL_R, r["ry"] * k)
        if r["purpose"] == "queen":
            rx *= 1.18
        steps = max(1, int((rx - ry) / 2))
        for i in range(-steps, steps + 1):
            x = cx + (rx - ry) * i / steps
            u = i / steps
            radius, floor = ry, cy + ry
            if r["purpose"] == "queen":
                radius *= 1 + 0.58 * math.exp(-5 * (u + 0.3)**2)
                floor -= 3 * k * max(0, u)
            elif r["purpose"] == "nursery":
                radius *= 0.85 + 0.22 * math.cos(2 * math.pi * u)
                floor += 2 * k * math.cos(2 * math.pi * u)
            elif r["purpose"] == "pantry":
                floor += u * 4 * k
                radius *= 1.05 + 0.15 * u
            fx.fx.afx_carve(x, floor - radius, radius, int(to_screen))

    def carve_all(self, fx):
        for a in range(NS, len(self.nx)):
            for b in self.adj[a]:
                if b > a: self.carve_line(self.nx[a], self.ny[a], self.nx[b], self.ny[b], TUNNEL_R, fx, False)
            if self.adj[a] and all(b < NS for b in self.adj[a]): fx.fx.afx_carve(self.nx[a], self.ny[a], TUNNEL_R, 0)
        for s, n in self.entrances: fx.fx.afx_carve(self.nx[n], SURF + 2, TUNNEL_R, 0)
        for r in self.rooms: self.carve_room(r, fx, False)

    def pile(self, x):
        """A load of sand on the hill near x (sand slides: it piles up into a cone)."""
        i = int((x - GX0) // MOUND_CELL) + self.rng.randrange(-3, 4)
        for _ in range(40):
            i = max(1, min(len(self.mound) - 2, i))
            l, r = self.mound[i - 1], self.mound[i + 1]
            if self.mound[i] - min(l, r) < 1.4 + self.rng.random(): break
            i += -1 if l < r else 1
        self.mound[i] = min(40, self.mound[i] + 0.6)
        for j in (i - 1, i + 1):                                 # (and a little either side: rounder)
            if 0 <= j < len(self.mound): self.mound[j] = min(40, self.mound[j] + 0.2)

    # -- saving

    def save(self, path):
        nodes = [[round(self.nx[i], 1), round(self.ny[i], 1), round(self.nr[i], 1)] for i in range(NS, len(self.nx))]
        edges = [[a, b] for a in range(NS, len(self.nx)) for b in self.adj[a] if b < a or b < NS]
        tips = [{k: v for k, v in t.items() if k != "room"} | ({"room": self.rooms.index(t["room"])} if "room" in t else {}) for t in self.tips]
        data = {"v": 3, "surface": SURF, "gx0": GX0, "ns": NS, "created": self.created, "sand": self.sand_seed, "stone": self.stone, "nodes": nodes, "edges": edges, "entrances": self.entrances,
                "tips": tips, "rooms": self.rooms, "mound": [round(m, 2) for m in self.mound], "crumbs": self.crumbs,
                "pantry": self.pantry, "brood": self.brood, "workers": self.workers, "crew": self.crew}
        tmp = path + ".tmp"
        with open(tmp, "w") as f: json.dump(data, f); f.flush(); os.fsync(f.fileno())
        os.replace(tmp, path)

    @classmethod
    def load(cls, path, rng):
        d = json.load(open(path))
        f = cls(rng)
        f.created, f.sand_seed = d["created"], d["sand"]
        f.stone = d.get("stone")
        dy = SURF - d.get("surface", 132)
        gx0, ns = d.get("gx0", OLD_GX0), d.get("ns", OLD_NS)
        def node(i):                                          # (an index then: a dug point's, past the ground's; a ground point's, by where it was)
            if i >= ns: return i - ns + NS
            return f.surface_node(gx0 + 8 + i * SURF_STEP)
        if f.stone: f.stone[1] += dy
        for x, y, r in d["nodes"]: f.add_node(x, y + dy, r)
        for a, b in d["edges"]: f.link(node(a), node(b))
        f.entrances = [(node(a), node(b)) for a, b in d["entrances"]]
        f.rooms = d["rooms"]
        for r in f.rooms: r["node"] = node(r["node"])
        f.tips = []
        for t in d["tips"]:
            if "room" in t: t["room"] = f.rooms[t["room"]]
            t["node"] = node(t["node"]); t["chain"] = [node(i) for i in t.get("chain", [])]
            if "home" in t: t["home"] = [node(i) for i in t["home"]]
            f.tips.append(t)
        shift = round((gx0 - GX0) / MOUND_CELL)                # (the hill: under the same x as before)
        mound = [0.0] * max(0, shift) + d["mound"][max(0, -shift):]
        f.mound = mound[:len(f.mound)] + [0.0] * max(0, len(f.mound) - len(mound))
        f.crumbs, f.pantry, f.brood, f.workers = d["crumbs"], d["pantry"], d["brood"], d["workers"]
        f.crew = d.get("crew", [])
        for item in f.pantry + f.brood: item[1] += dy
        f.settle_surface()
        return f


# ---------------------------------------------------------------------- the app

class App:
    def __init__(self):
        self.conf = appkit.read_conf(CONF)
        self.clock = appkit.Clock()
        self.rng = random.Random(int(os.environ["APP_SEED"])) if os.environ.get("APP_SEED") else random.Random()
        appkit.stop_splash()
        self.fx = Fx()
        self.touch = appkit.open_touch(DEVICE_CONF, "antfarm")
        self.presses = appkit.Presses(self.touch, self.clock)
        self.backlight = appkit.Backlight(DEVICE_CONF)
        self.fact_i = self.rng.randrange(len(facts.FACTS)); self.fact_at = self.clock.now()
        self.news, self.news_until = None, -1e9       # (head, body, the ant it's about or None): something happening
        self.shown = None                             # what's told top right now (the strip's drawn again when it changes)
        self.trail = deque(maxlen=TRAIL_MAX)          # scent: (x, y, when)
        self.sparkles = []                            # [x, y, when, size]
        self.carried, self.claimed = set(), set()     # id()s of eggs in a nurse's jaws, and that a nurse is on its way to
        self.event = None                             # rain, a beetle, a cave-in, a strawberry: {"kind": ...}
        self.event_at = self.clock.now() + self.rng.uniform(*EVENT_EVERY)
        self.event_order = [k for k in os.environ.get("ANT_EVENTS", "").split(",") if k]     # (pictures: these first)
        self.where, self.sky_at, self.sky_now = place(), None, None
        self.part = self.daypart()
        self.bar_shown = None
        self.strip_dirty, self.strip_at = True, -1e9
        self.hold_shown = -1
        self.dirt_night = None; self.set_dirt(self.part == "night")
        self.food_kind = self.rng.randrange(8)
        self.food_at = self.clock.now() + self.rng.uniform(*FOOD_SOON)
        self.saved_at = self.clock.now()
        self.dig_tokens = 1.0                # digs the colony may do now (DIGS_PER_HOUR fills it)
        self.farm = None
        try:
            if os.path.exists(SAVE): self.farm = Farm.load(SAVE, self.rng)
        except (OSError, ValueError, KeyError, IndexError, TypeError) as e:
            print("antfarm: couldn't read the saved farm (%s): a new one" % e, flush=True)
        if self.farm is None: self.new_farm(draw=False)
        self.draw_all()
        self.make_ants()

    # -- settings

    def speed(self): return SPEEDS.get(self.conf.get("SPEED", "calm"), SPEEDS["calm"])
    def facts_on(self): return self.conf.get("FACTS", "1") != "0"
    def colors_on(self): return self.conf.get("COLORS", "1") != "0"

    # -- the farm

    def set_dirt(self, night):
        """Dirt for the day or the night (darker, as the sky is), tunnels carved to match. True: it changed
        (the whole farm's to be drawn again)."""
        if night == self.dirt_night: return False
        self.dirt_night = night
        self.fx.fx.afx_sand(GX0, SURF, GX1, GY1, rgb32(at_night(TUNNEL, night)), rgb32(at_night(RIM, night)))
        self.fx.fx.afx_night(int(night))                                # (the ants moonlit: a pale rim, to see them by)
        return True

    def sand(self, seed):
        img = sand_picture(seed, self.farm.stone)
        return Image.blend(img, Image.new("RGB", img.size, DARK), DARK_K) if self.dirt_night else img

    def new_farm(self, draw=True):
        """A new colony: a queen and ten workers, with a way in and the queen's room dug."""
        f = self.farm = Farm(self.rng)
        f.created = self.clock.wall()
        f.start_entrance(self.rng.uniform(300, 500))
        f.tips[0]["left"] = self.rng.uniform(120, 170)
        # (dug at once: the colony's first tunnel and the queen's room)
        self.fx.blit(self.sand(f.sand_seed), SAND[0], SAND[1], to_screen=False)
        for _ in range(200):
            if not f.tips: break
            t = f.tips[0]
            if not f.dig(t, self.fx, to_screen=False): f.tips.remove(t)
            if f.room("queen") and f.room("queen")["k"] >= 1: break
        f.tips = []
        q = f.room("queen")
        f.tips.append({"node": q["node"], "heading": 0.3 if self.rng.random() < 0.5 else math.pi - 0.3, "left": 90, "then": "room", "chain": [q["node"]]})
        for _ in range(3): f.pantry.append(self.pantry_spot(f) + [list(facts.FOODS[0][2])])
        f.save(SAVE)
        if draw: self.draw_all(); self.make_ants()

    def pantry_spot(self, f=None):
        f = f or self.farm
        r = f.room("pantry") or f.room("queen")
        n = r["node"]; k = r["k"]
        side = 1 if r["purpose"] == "pantry" else self.rng.choice((-1, 1))
        offset = self.rng.uniform(-0.2, 0.2)
        x = f.nx[n] + (side * 0.45 + offset) * r["rx"] * k
        y = f.ny[n] + r["ry"] * k * 0.55 - 2
        height = min(5, len(f.pantry) * 0.45) * (1 - abs(offset) * 5)
        return [x, y - self.rng.uniform(0, height)]

    def make_ants(self):
        f = self.farm
        q = f.room("queen")
        self.queen = Ant("queen", q["node"], f.nx[q["node"]], f.ny[q["node"]] + 2, self.rng, facts.QUEEN)
        self.queen.ang = 0.0; self.queen.busy = facts.ROLES["queen"][1]
        self.ants = []
        self.trail.clear(); self.carried.clear(); self.claimed.clear(); self.news = None
        if self.event: self.end_event()
        roles = ["digger", "forager", "digger", "nurse", "forager", "digger", "forager", "nurse", "digger", "forager"]
        while len(f.crew) < f.workers:                            # (a farm from before the ants had names: name them now)
            i = len(f.crew)
            f.crew.append([self.new_name(), "guard" if i == 0 else roles[i % len(roles)]])
        for name, role in f.crew[:f.workers]:
            n = f.entrances[0][0] if role == "guard" else self.rng.choice([e[1] for e in f.entrances] + [q["node"]])
            a = Ant(role, n, f.nx[n], f.ny[n], self.rng, name)
            a.wait = self.rng.uniform(0, 3)
            self.ants.append(a)

    def new_name(self):
        used = {c[0] for c in self.farm.crew}
        free = [n for n in facts.NAMES if n not in used]
        if free: return self.rng.choice(free)
        base = self.rng.choice(facts.NAMES)
        return "%s %d" % (base, 1 + sum(1 for u in used if u.split(" ")[0] == base))

    def draw_all(self):
        """The whole screen: sand (every tunnel carved again), sky, the bar."""
        f = self.farm
        bar = Image.new("RGB", (1, BAR_H))
        for y in range(BAR_H): bar.putpixel((0, y), tuple(int(BAR_TOP[j] + (BAR_LOW[j] - BAR_TOP[j]) * y / (BAR_H - 1)) for j in range(3)))
        self.bar_bg = bar.resize((W, BAR_H))
        ImageDraw.Draw(self.bar_bg).line((0, 0, W, 0), fill=(110, 78, 48), width=2)
        self.fx.blit(self.sand(f.sand_seed), SAND[0], SAND[1], to_screen=False)
        f.carve_all(self.fx)
        f.settle_surface()
        self.strip_dirty = True; self.draw_strip(force=True)
        self.draw_bar(to_screen=False, force=True)
        self.fx.fx.afx_show(0, 0, 0, 0)
        self.fx.fx.afx_forget()

    # -- the sky strip: the sky, the hill, food on the ground, news or a fact

    def draw_strip(self, force=False):
        now = self.clock.now()
        if not force and (not self.strip_dirty or now - self.strip_at < 1.0): return
        self.strip_dirty, self.strip_at = False, now
        f = self.farm
        w, h = GX1 - GX0, SURF + 2 - GY0
        part = self.daypart()
        rain = self.raining()
        top, low = SKY[part] if not rain else ((112, 122, 138), (168, 176, 186)) if part == "day" else ((22, 26, 38), (48, 54, 70))
        g = Image.new("RGB", (1, 32))
        for y in range(32): g.putpixel((0, y), tuple(int(top[j] + (low[j] - top[j]) * y / 31) for j in range(3)))
        img = g.resize((w * 2, h * 2), Image.BILINEAR); d = ImageDraw.Draw(img)
        if part == "night":
            rng = random.Random(9)
            for _ in range(50):
                x, y = rng.randrange(w), rng.randrange(h - 30); b = rng.randrange(120, 255)
                d.rectangle((x * 2, y * 2, x * 2 + 1, y * 2 + 1), fill=(b, b, b))
        if not rain: lit_x = self.draw_sun_moon(d, w, top, low)       # (behind the hills: they rise and set there)
        else: lit_x = None
        if rain:                                                 # (grey clouds over it all)
            rng = random.Random(4)
            for _ in range(14):
                x, y, r = rng.randrange(0, w * 2), rng.randrange(-10, 50), rng.randrange(30, 70)
                d.ellipse((x - r * 1.6, y - r * 0.7, x + r * 1.6, y + r * 0.7), fill=(140, 146, 158) if part == "day" else (40, 44, 58))
        # Low silhouettes leave the upper sky clear for the clock and fact.
        horizon = SURF - GY0
        palette = {"day": ((165, 193, 179), (133, 168, 143)),
                   "dusk": ((170, 139, 147), (128, 116, 132)),
                   "night": ((45, 53, 78), (37, 49, 62))}
        landscape = random.Random(f.sand_seed)
        for layer, color in enumerate(palette[part]):
            phase = landscape.uniform(0, math.tau)
            ridge = []
            for x in range(0, w + 8, 8):
                height = 13 - 6 * layer + 4 * math.sin(x / 68 + phase) + 2 * math.sin(x / 31 + phase)
                ridge.append((2*x, 2*(horizon - height)))
            d.polygon([(0, 2*h), *ridge, (2*w, 2*h)], fill=color)
        # the ground and the hill
        pts = [(0, h)]
        for i, m in enumerate(f.mound):
            pts.append((i * MOUND_CELL, SURF - m - GY0))
        pts += [(w, SURF - GY0), (w, h)]
        mound = Image.new("L", (w * 2, h * 2), 0)
        ImageDraw.Draw(mound).polygon([(x * 2, y * 2) for x, y in pts], fill=255)
        img.paste(at_night(SAND_TOP, self.dirt_night), (0, 0), mound)
        # Keep the sandy crest and its embedded pebbles attached to the growing mound.
        for i, depth in enumerate(f.mound[:-1]):
            if depth < 2:
                continue
            x = i * MOUND_CELL
            y = horizon - depth
            d.line((2*x, 2*y, 2*(x + MOUND_CELL), 2*(horizon - f.mound[i+1])),
                   fill=at_night((239, 207, 155), self.dirt_night), width=2)
            for j in range(3, int(depth), 5):
                offset = (i * 7 + j * 3) % MOUND_CELL
                d.ellipse((2*(x+offset), 2*(y+j), 2*(x+offset)+2, 2*(y+j)+1),
                          fill=at_night((178, 137, 93), self.dirt_night))
        rng = random.Random(5)
        for _ in range(90):                                      # grass, where there's no hill
            x = rng.randrange(4, w - 4)
            if f.mound[min(len(f.mound) - 1, x // MOUND_CELL)] > 2: continue
            gy = SURF - GY0
            for k in range(3):
                gx = x + k * 2
                tip_x, tip_y = gx + rng.uniform(-3, 3), gy - rng.uniform(4, 10)
                d.line((gx * 2, gy * 2, tip_x * 2, tip_y * 2),
                       fill=(86, 150, 70) if part == "day" else (40, 70, 40), width=2)
        for s, n in f.entrances:                                 # the way in: a dark hole in the hill's top (plugged with sand in the rain)
            x = f.nx[s] - GX0; y = f.surface_y(f.nx[s]) - GY0
            d.ellipse((x * 2 - 12, y * 2 - 4, x * 2 + 12, y * 2 + 6), fill=(70, 48, 28))
            if rain:
                d.ellipse((x * 2 - 13, y * 2 - 7, x * 2 + 13, y * 2 + 5), fill=at_night((206, 168, 116), self.dirt_night), outline=at_night((150, 112, 70), self.dirt_night), width=2)
        for c in f.crumbs:
            x = c["x"] - GX0; y = f.surface_y(c["x"]) - GY0 - 3
            col = food(c["kind"])[1]
            r = 3 + min(4, c["left"] * 0.6) if c["kind"] != "strawberry" else 4 + min(6, c["left"] * 0.45)
            x, y, r = 2*x, 2*y, 2*r
            if c["kind"] == "strawberry":                        # (a heart of red, with seeds and green leaves on top)
                d.polygon([(x - r, y - r * 0.5), (x - r * 0.6, y - r), (x, y - r * 0.85), (x + r * 0.6, y - r), (x + r, y - r * 0.5), (x, y + r * 0.9)], fill=col, outline=(150, 20, 30))
                for i in range(7):
                    sx, sy = x + ((i * 37) % 11 - 5) * r / 7, y - r * 0.6 + ((i * 23) % 9) * r / 9
                    d.ellipse((sx - 1.5, sy - 2, sx + 1.5, sy + 2), fill=(255, 230, 140))
                for k in (-1, 0, 1):
                    d.polygon([(x, y - r * 0.85), (x + k * r * 0.7 - 3, y - r * 1.25), (x + k * r * 0.7 + 3, y - r * 1.2)], fill=(60, 160, 60))
            elif c["kind"] == "sugar":
                d.polygon([(x-r,y), (x,y-r), (x+r,y-1), (x+2,y+r/2)], fill=col)
                d.line([(x-r,y), (x+2,y+r/2), (x+r,y-1)], fill=(168,185,192), width=2)
            else:
                d.ellipse((x-r,y-r*0.8,x+r,y+r*0.6), fill=col,
                          outline=tuple(max(0, v-60) for v in col), width=2)
                if c["kind"] == "seed":
                    d.line((x-r*0.65,y+1,x+r*0.6,y-2), fill=(130,94,52), width=2)
                elif c["kind"] == "apple":
                    d.ellipse((x-r*0.8,y-r*0.75,x+r*0.8,y), fill=(255,222,177))
        img = img.resize((w, h), Image.Resampling.LANCZOS)
        mask = Image.new("L", (w, h), 0)
        d = Words(img, mask)                                     # (the words: drawn, and drawn again over ants walking behind them)
        # top right: news, or an ant fact
        self.shown = self.panel_text()
        head, body = self.shown or (None, None)
        if head:
            bw = 392
            bx0 = 4 if lit_x is not None and lit_x > w / 2 else w - bw - 4     # (out of the sun's way, or the moon's)
            lines = wrap(d, body, font(13), bw - 20)[:3]
            bh = 26 + 17 * len(lines)
            panel = Image.new("RGBA", (bw, bh), (0, 0, 0, 0))
            ImageDraw.Draw(panel).rounded_rectangle((0, 0, bw - 1, bh - 1), radius=10, fill=(20, 24, 40, 170))
            img.paste(panel, (bx0, 6), panel)
            ImageDraw.Draw(mask).rounded_rectangle((bx0, 6, bx0 + bw - 1, 6 + bh - 1), radius=10, fill=200)
            d.text((bx0 + 10, 12), head, font=font(12, True), fill=GOLD)
            for i, l in enumerate(lines): d.text((bx0 + 10, 29 + i * 17), l, font=font(13), fill=(240, 240, 250))
        img = img.crop((0, 0, w, SURF - GY0))
        self.fx.blit(img, GX0, GY0)
        over = img.convert("RGBA"); over.putalpha(mask.crop((0, 0, w, SURF - GY0)))
        self.fx.fx.afx_overlay(GX0, GY0, over.width, over.height, over.tobytes())
        self.draw_bar()

    def draw_sun_moon(self, d, w, top, low):
        """The sun and the moon where they really are in the sky now (at twice the size: d draws on the
        strip's big picture). Returns where across the one to keep the words clear of is (None: neither's up)."""
        (s_alt, s_az), (m_alt, m_az), lit, waxing = self.sky()
        lat = self.where[0]
        horizon = SURF - GY0
        def sky_at(y):
            k = min(1.0, max(0.0, y / (horizon + 2)))
            return tuple(int(top[j] + (low[j] - top[j]) * k) for j in range(3))
        keep = None
        mx, my = sky_xy(m_alt, m_az, lat, w)
        if my - MOON_R < horizon:
            X, Y, R = mx * 2, my * 2, MOON_R * 2
            day = s_alt >= NIGHT_ALT
            if not day: d.ellipse((X - R, Y - R, X + R, Y + R), fill=(52, 58, 84))         # (the dark part, faintly)
            right = waxing == (lat >= 0)                         # (the lit side faces the sun)
            sgn, pts = (1 if right else -1), []
            k = max(0.0, min(1.0, lit))
            for i in range(25):
                t = math.pi * (i / 24 - 0.5)
                pts.append((X + sgn * R * math.cos(t), Y + R * math.sin(t)))
            for i in range(25):
                t = math.pi * (0.5 - i / 24)
                pts.append((X - sgn * R * math.cos(t) * (2 * k - 1), Y + R * math.sin(t)))
            if k > 0.02:
                col = (244, 240, 220) if not day else tuple(int(c + (255 - c) * 0.55) for c in sky_at(my))
                d.polygon(pts, fill=col)
            if s_alt < NIGHT_ALT: keep = mx
        sx, sy = sky_xy(s_alt, s_az, lat, w)
        if sy - SUN_R < horizon:
            low_k = max(0.0, min(1.0, (12 - s_alt) / 12))        # (low down: oranger)
            col = (255, int(236 - 70 * low_k), int(150 - 70 * low_k))
            X, Y, R = sx * 2, sy * 2, SUN_R * 2
            halo = tuple(int(a + (b - a) * 0.45) for a, b in zip(sky_at(sy), col))
            d.ellipse((X - R - 7, Y - R - 7, X + R + 7, Y + R + 7), fill=halo)
            d.ellipse((X - R, Y - R, X + R, Y + R), fill=col)
            keep = sx
        return keep

    # -- the bar along the bottom: the time, big, left; the day, the ants and who's who, right

    def draw_bar(self, to_screen=True, force=False):
        f = self.farm
        lt = time.localtime(self.clock.wall())
        days = int((self.clock.wall() - f.created) // 86400) + 1
        clock = "%d:%02d %s" % (lt.tm_hour % 12 or 12, lt.tm_min, "PM" if lt.tm_hour >= 12 else "AM")
        status = "Day %d  ·  %d ants" % (days, f.workers + 1)
        if f.brood: status += "  ·  %d babies" % len(f.brood)
        key = self.colors_on()
        if not force and (clock, status, key) == self.bar_shown: return
        self.bar_shown = (clock, status, key)
        img = self.bar_bg.copy(); d = ImageDraw.Draw(img)
        ink, edge = (255, 240, 212), (24, 14, 6)
        def words(x, y, t, fnt, anchor="ls"):
            d.text((x, y + 2), t, font=fnt, fill=edge, anchor=anchor); d.text((x, y), t, font=fnt, fill=ink, anchor=anchor)
            return int(d.textlength(t, font=fnt))
        words(14, BAR_H - 9, clock, font(48, True))
        words(W - 14, 21, status, font(14, True), "rs")
        if key:
            fk, y = font(11, True), 41
            width = sum(14 + int(d.textlength(label, font=fk)) + 14 for _, label in facts.KEY) + 17 + int(d.textlength("Queen", font=fk))
            x = W - 14 - width
            for role, label in facts.KEY:
                d.ellipse((x, y - 9, x + 10, y + 1), fill=facts.ROLE_COLORS[role], outline=edge)
                x += 14 + words(x + 14, y, label, fk) + 14
            d.polygon([(x, y + 1), (x - 1, y - 8), (x + 3, y - 4), (x + 6, y - 10), (x + 9, y - 4), (x + 13, y - 8), (x + 12, y + 1)], fill=(255, 200, 60), outline=edge)
            words(x + 17, y, "Queen", fk)
        self.fx.blit(img, 0, GY1, to_screen)

    # -- the ants

    def walk_to(self, a, node, then, extra=()):
        p = self.farm.path(a.node, node)
        if p is None: a.node = node; a.x, a.y = self.farm.nx[node], self.farm.ny[node]; p = [node]
        a.way = [(self.farm.nx[n], self.farm.ny[n]) for n in p[1:]] + list(extra)
        a.node = node; a.then = then

    def room_point(self, r, spread=0.7):
        f = self.farm; n = r["node"]; k = max(0.3, r["k"])
        return (f.nx[n] + self.rng.uniform(-1, 1) * r["rx"] * k * spread, f.ny[n] + r["ry"] * k * 0.45)

    def outside(self, a): return a.y < SURF + 2

    def come_in(self, a):
        """An ant on the ground: its walk from where it is now (not from where it was going)."""
        if self.outside(a): a.node = self.farm.surface_node(a.x)

    def live(self, c): return c is not None and c["left"] > 0 and any(c is x for x in self.farm.crumbs)

    def raining(self): return bool(self.event) and self.event["kind"] == "rain"

    def sky(self):
        """The sun and the moon now (worked out again each half minute): sun (alt, az), moon (alt, az),
        the moon's lit fraction, and whether it's waxing."""
        t = self.clock.wall()
        if self.sky_at is None or abs(t - self.sky_at) >= 30:
            lat, lon = self.where
            s = astro.Sky(t, lat, lon)
            ra, dec, _ = astro.sun(t); sun = s.altaz(ra, dec)
            ra, dec, _ = astro.moon(t); moon = s.altaz(ra, dec)
            lit, waxing, _ = astro.moon_phase(t)
            self.sky_at, self.sky_now = t, (sun, moon, lit, waxing)
        return self.sky_now

    def daypart(self): return daypart(self.sky()[0][0])

    def night(self): return self.daypart() == "night"

    def decide(self, a):
        """What an ant does next."""
        f = self.farm
        night = self.night()
        hour = time.localtime(self.clock.wall()).tm_hour
        if night and a.role != "nurse" and self.rng.random() < 0.7 or night and self.rng.random() < 0.35:
            q = f.room("queen")                                   # (they sleep together, near the queen)
            a.busy = "Asleep, snuggled up near the queen"
            self.walk_to(a, q["node"], ("rest", self.rng.uniform(15, 40)), extra=[self.room_point(q, 0.85)]); return
        if a.helping is not None:                                 # (a digger called to help carry food)
            if self.live(a.helping) and not self.raining(): self.fetch(a, a.helping, "Helping to carry %s home" % food(a.helping["kind"])[0]); return
            a.helping = None
        if a.role == "digger":
            ev = self.event
            if self.raining():
                if self.rng.random() < 0.4:
                    s_, e = self.rng.choice(f.entrances)
                    a.busy = "Closing the door with a plug of sand"
                    self.walk_to(a, e, ("rest", self.rng.uniform(3, 6)))
                else: self.wander(a, "Waiting inside for the rain to stop")
                return
            if ev and ev["kind"] == "cavein" and ev["left"] > 0 and self.rng.random() < 0.8:
                a.busy = "Hurrying to clear the fallen sand"
                self.walk_to(a, ev["node"], ("clear", ev)); return
            if not f.tips: self.new_tip()
            if f.tips and self.dig_tokens >= 1 and self.rng.random() < 0.85:
                self.dig_tokens -= 1
                t = self.rng.choice(f.tips)
                a.busy = "Off to dig a new tunnel" if "room" not in t else "Off to dig out a room"
                self.walk_to(a, t["node"], ("dig", t))
            elif self.rng.random() < 0.4 and f.entrances:
                s_, _ = self.rng.choice(f.entrances)
                a.busy = "Tidying the hill"
                self.walk_to(a, s_, ("rest", self.rng.uniform(2, 6)), extra=[(f.nx[s_] + self.rng.uniform(-20, 20), f.surface_y(f.nx[s_]) - LIFT)])
            else:
                self.wander(a, "Checking the tunnels")
        elif a.role == "forager":
            if self.raining(): self.wander(a, "Waiting inside for the rain to stop"); return
            # food it knows of: what it found itself, or what there's a scent trail to
            known = [c for c in f.crumbs if c["left"] > 0 and c.get("found", True) and (c.get("trail", True) or c.get("finder") == a.name)]
            if known:
                c = min(known, key=lambda c: abs(c["x"] - f.nx[a.node]))
                self.fetch(a, c, ("Fetching more of %s" if c.get("finder") == a.name else "Following the scent trail to %s") % food(c["kind"])[0])
            elif self.rng.random() < (0.85 if 7 <= hour < 9 else 0.55):
                hidden = [c for c in f.crumbs if c["left"] > 0 and not c.get("found", True)]
                x = (self.rng.choice(hidden)["x"] + self.rng.uniform(-120, 120)) if hidden and self.rng.random() < 0.6 else self.rng.uniform(GX0 + 20, GX1 - 20)
                a.busy = "Off to look for breakfast" if 7 <= hour < 9 else "Scouting for food outside"
                self.walk_to(a, f.surface_node(x), ("rest", 1.5))
            else:
                self.wander(a, "Waiting for news of food")
        elif a.role == "nurse":
            r = f.room("nursery") or f.room("queen")
            nursery = f.room("nursery")
            loose = [b for b in f.brood if nursery and b[2] == "egg" and id(b) not in self.claimed and not self.in_room(b, nursery)]
            if loose and self.rng.random() < 0.7:
                b = loose[0]; self.claimed.add(id(b))
                a.busy = "Fetching an egg from the queen's room"
                self.walk_to(a, self.nearest_node(b[0], b[1], r["node"]), ("pick_egg", b), extra=[(b[0] + 8, b[1] - 3)])
            elif f.pantry and self.rng.random() < 0.35:
                p = f.room("pantry") or f.room("queen")
                a.busy = "Fetching food from the pantry"
                self.walk_to(a, p["node"], ("pick_food",), extra=[(f.pantry[-1][0], f.pantry[-1][1] - 3)])
            elif f.brood and self.rng.random() < 0.6:
                b = self.rng.choice(f.brood)
                if id(b) in self.carried: return
                a.busy = "Cleaning %s" % {"egg": "an egg", "larva": "a larva", "pupa": "a pupa"}[b[2]]
                self.walk_to(a, self.nearest_node(b[0], b[1], r["node"]), ("rest", self.rng.uniform(2, 5)), extra=[(b[0] + self.rng.uniform(-6, 6), b[1] - 3)])
            else:
                a.busy = "Tidying the nursery"
                self.walk_to(a, r["node"], ("rest", self.rng.uniform(1, 4)), extra=[self.room_point(r)])

    def nearest_node(self, x, y, default):
        near = self.farm.near(x, y, 60) or [default]
        return min(near, key=lambda i: (self.farm.nx[i] - x) ** 2 + (self.farm.ny[i] - y) ** 2)

    def in_room(self, b, r):
        f = self.farm; n = r["node"]; k = max(0.3, r["k"])
        return ((b[0] - f.nx[n]) / (r["rx"] * k + 6)) ** 2 + ((b[1] - f.ny[n]) / (r["ry"] * k + 8)) ** 2 < 1.4

    def fetch(self, a, c, words):
        """Off to the food on the ground, to bring a piece home."""
        f = self.farm
        self.come_in(a)
        a.busy = words
        self.walk_to(a, f.surface_node(c["x"]), ("take", c), extra=[(c["x"], f.surface_y(c["x"]) - LIFT)])

    def wander(self, a, words):
        f = self.farm
        nodes = [n for n in range(NS, len(f.nx))]
        n = self.rng.choice(nodes) if nodes else a.node
        a.busy = words
        self.walk_to(a, n, ("rest", self.rng.uniform(1, 3)))

    def new_tip(self):
        """Somewhere new to dig: a branch off a tunnel, or (rarely) a new way in."""
        f = self.farm
        dug = sum(1 for i in range(NS, len(f.nx)))
        if dug > FULL: return                                     # (the farm's full: they just keep it tidy)
        if len(f.entrances) < 3 and dug > 400 * len(f.entrances) and self.rng.random() < 0.15:
            xs = [f.nx[s] for s, _ in f.entrances]
            for _ in range(10):
                x = self.rng.uniform(GX0 + 120, GX1 - 120)
                if all(abs(x - e) > 160 for e in xs): f.start_entrance(x, self.fx); self.strip_dirty = True; return
        cands = [i for i in range(NS, len(f.nx)) if len(f.adj[i]) == 2 and f.nr[i] <= TUNNEL_R + 0.1]
        if not cands: return
        for _ in range(12):
            n = self.rng.choice(cands)
            if f.ny[n] > GY1 - 50: continue
            a, b = f.adj[n][0], f.adj[n][1]
            along = math.atan2(f.ny[b] - f.ny[a], f.nx[b] - f.nx[a])
            h = along + (math.pi / 2) * self.rng.choice((-1, 1)) + self.rng.uniform(-0.4, 0.4)
            if math.sin(h) < -0.2: h = -h                         # (branches go down or sideways)
            nx, ny = f.nx[n] + 14 * math.cos(h), f.ny[n] + 14 * math.sin(h)
            if f.near(nx, ny, 12, {n}) or f.near(f.nx[n] + 34 * math.cos(h), f.ny[n] + 34 * math.sin(h), 24): continue
            f.tips.append({"node": n, "heading": h, "aim": h, "left": self.rng.uniform(70, 260),
                           "then": "room" if self.rng.random() < 0.55 else "end", "chain": [n]})
            return

    def haul_sand(self, a, words="Carrying sand up to the hill"):
        """A load of sand in its jaws, up to the hill by the nearest way out."""
        f = self.farm
        a.carry, a.carry_rgb = 1, rgb32((200, 164, 112))
        s, e = min(f.entrances, key=lambda se: len(f.path(a.node, se[1]) or range(9999)))
        if self.raining():                                        # (not out in the rain: left by the door for now)
            a.busy = "Leaving its sand by the door until the rain stops"
            self.walk_to(a, e, ("drop_in",)); return
        a.busy = words
        spot = f.nx[s] + self.rng.uniform(-18, 18)
        self.walk_to(a, s, ("drop", spot), extra=[(spot, f.surface_y(spot) - LIFT)])

    def arrive(self, a):
        f = self.farm
        what = a.then; a.then = None
        if not what: return
        if what[0] == "dig":
            t = what[1]
            if t not in f.tips: return
            a.wait = 1.2; a.then = ("dug", t)
            a.busy = "Digging a new tunnel" if "room" not in t else "Digging out the %s" % {"queen": "queen's room", "nursery": "nursery", "pantry": "pantry"}.get(t["room"]["purpose"], "room")
        elif what[0] == "dug":
            t = what[1]
            if t in f.tips:
                old_node = t["node"]
                if not f.dig(t, self.fx):
                    f.tips.remove(t)
                if t["node"] != old_node:
                    node = t["node"]
                    f.fresh.append((f.nx[node], f.ny[node], self.clock.now()))
                if "room" not in t: a.node = t["node"]
                a.x, a.y = f.nx[a.node], f.ny[a.node]
            self.haul_sand(a)
        elif what[0] == "clear":
            ev = what[1]
            if ev is not self.event or ev["left"] <= 0: return
            a.wait = 1.4; a.then = ("cleared", ev); a.busy = "Scooping up the fallen sand"
        elif what[0] == "cleared":
            ev = what[1]
            if ev is self.event and ev["left"] > 0:
                ev["left"] -= 1
                f.fresh.append((ev["x"], ev["y"] - 4, self.clock.now()))
                self.haul_sand(a, "Carrying the fallen sand up to the hill")
                if ev["left"] <= 0:
                    self.say("ALL CLEAR!", "The diggers carried away all the fallen sand. The tunnel is open again.", a)
                    self.end_event()
        elif what[0] == "drop_in":
            a.carry = 0; a.wait = 0.6
        elif what[0] == "drop":
            f.pile(what[1]); a.carry = 0; f.settle_surface(); self.strip_dirty = True
            a.node = f.surface_node(a.x); a.wait = 0.6
        elif what[0] == "take":
            c = what[1]
            a.node = f.surface_node(a.x)
            if self.live(c):
                c["left"] -= 1
                a.greeted = False
                a.carry, a.carry_rgb = 2, rgb32(food(c["kind"])[1])
                a.crumb, a.laid = c, None
                if c["left"] <= 0: f.crumbs.remove(c)
                self.strip_dirty = True
                r = f.room("pantry") or f.room("queen")
                a.busy = "Carrying %s home to the pantry" % food(c["kind"])[0].replace("a ", "a piece of ", 1).replace("a piece of bit", "a bit")
                spot = self.pantry_spot()
                self.walk_to(a, r["node"], ("store", spot), extra=[(spot[0], spot[1] - 3)])
        elif what[0] == "store":
            if a.carry == 2 and len(f.pantry) < 40:
                sx, sy = what[1]
                rgb = ((a.carry_rgb >> 16) & 255, (a.carry_rgb >> 8) & 255, a.carry_rgb & 255)
                f.pantry.append([sx, sy, list(rgb)])
            a.carry = 0; a.wait = 0.8
            c, a.crumb = a.crumb, None
            if self.live(c) and not c.get("trail", True):
                c["trail"] = True
                self.recruit(a, c)
        elif what[0] == "pick_egg":
            b = what[1]; nursery = f.room("nursery")
            if nursery and any(b is x for x in f.brood):
                self.carried.add(id(b))
                a.carry, a.carry_rgb, a.brood = 3, 0xf4f0e2, b
                spot = self.nursery_spot(nursery)
                a.busy = "Carrying an egg to the nursery"
                self.walk_to(a, nursery["node"], ("put_egg", b, spot), extra=[(spot[0], spot[1] - 3)])
            else: self.claimed.discard(id(b))
        elif what[0] == "put_egg":
            b, spot = what[1], what[2]
            b[0], b[1] = spot
            self.carried.discard(id(b)); self.claimed.discard(id(b))
            a.carry, a.brood, a.wait = 0, None, 1.0
            a.busy = "Tucking an egg in, in the nursery"
        elif what[0] == "pick_food":
            if not f.pantry: a.wait = 1; return
            a.carry, a.carry_rgb = 2, rgb32(f.pantry[-1][2])
            larvae = [b for b in f.brood if b[2] == "larva"]
            if larvae and self.rng.random() < 0.6:
                b = self.rng.choice(larvae)
                r = f.room("nursery") or f.room("queen")
                a.busy = "Taking food to a hungry larva"
                self.walk_to(a, self.nearest_node(b[0], b[1], r["node"]), ("feed", "Feeding a larva"), extra=[(b[0] + 7, b[1] - 3)])
            else:
                q = f.room("queen")
                a.busy = "Taking food to the queen"
                self.walk_to(a, q["node"], ("feed", "Feeding the queen"), extra=[(self.queen.x + 20, self.queen.y)])
        elif what[0] == "feed":
            a.carry = 0; a.wait = 2.5; a.busy = what[1]
        elif what[0] == "rest":
            a.wait = what[1]

    def recruit(self, finder, c):
        """The first ant home with food: its scent trail brings the others (and, for something big, the diggers)."""
        big = c["kind"] == "strawberry"
        for b in self.ants:
            if b is finder or b.carry or b.role != "forager" or b.way or (b.then and b.then[0] == "take"): continue
            b.wait = 0; b.then = None                             # (resting: up and off now; walking: when it gets there)
        helpers = [b for b in self.ants if b.role == "digger" and not b.carry and b.helping is None]
        self.rng.shuffle(helpers)
        for b in helpers[:4 if big else 1]: b.helping = c
        words = food(c["kind"])[0]
        if big:
            self.say("TEAMWORK!", "%s is home with a piece of %s. The others follow its scent trail, and some diggers come to help too." % (finder.name, words.replace("a ", "the ", 1)), finder)
        else:
            self.say("FOLLOW THE TRAIL!", "%s is home with %s. Now the others follow its scent trail out to get the rest." % (finder.name, words), finder)

    def found(self, a, c):
        c["found"], c["finder"], c["trail"] = True, a.name, False
        a.way, a.wait, a.then = [], 0, None
        self.fetch(a, c, "Found %s! Taking a piece home" % food(c["kind"])[0])
        self.say("%s FOUND FOOD!" % a.name.upper(), "%s the scout found %s. It takes a piece home, leaving a scent trail behind it." % (a.name, food(c["kind"])[0]), a)

    def step_guard(self, guard, dt, speed):
        f = self.farm
        s, inside = f.entrances[0]
        entrance = f.nx[s]
        now = self.clock.now()
        if now < guard.greeting_until:
            guard.phase += dt * 8
            return
        if self.raining():                                        # (just inside the door, out of the rain)
            tx, ty = f.nx[inside], f.ny[inside] + 2
            dx, dy = tx - guard.x, ty - guard.y; d = math.hypot(dx, dy); go = min(d, dt * speed)
            if d > 0.5: guard.x += dx / d * go; guard.y += dy / d * go; guard.ang = math.atan2(dy, dx); guard.phase += go * 0.55
            else: guard.ang = -math.pi / 2; guard.phase += dt
            guard.busy = "Guarding the door from inside, out of the rain"
            return
        beetle = self.event if self.event and self.event["kind"] == "beetle" else None
        chase = beetle and (beetle["state"] == "coming" and abs(beetle["x"] - entrance) < 190 or beetle["state"] == "leaving" and now - beetle["turned"] < 2.5)
        if chase:
            target = beetle["x"] + beetle["dir"] * 20 * (1 if beetle["state"] == "coming" else -1)
            fast = 1.8
            guard.busy = "Chasing the beetle away from the nest!"
        else:
            for visitor in self.ants:
                if visitor.carry != 2 or visitor.greeted:
                    continue
                dx, dy = visitor.x - guard.x, visitor.y - guard.y
                if 12 <= math.hypot(dx, dy) <= 22 and abs(dy) < 8:
                    guard.ang = math.atan2(dy, dx)
                    visitor.ang = guard.ang + math.pi
                    visitor.greeted = True
                    guard.greeting_until = visitor.greeting_until = now + 0.8
                    guard.busy = "Greeting a returning forager"
                    guard.home = entrance + (-16 if dx > 0 else 16)
                    return
            if guard.home is None:
                guard.home = entrance + 12
            target, fast = guard.home, 1.0
            guard.busy = "Keeping watch at the entrance"
        distance = target - guard.x
        step = min(abs(distance), dt * speed * fast)
        if step:
            guard.x += math.copysign(step, distance)
            guard.ang = 0 if distance > 0 else math.pi
            guard.phase += step * 0.55
        elif chase:
            guard.ang = 0 if beetle["x"] > guard.x else math.pi
            guard.phase += dt * 6
        else:
            guard.ang = math.pi if guard.x > entrance else 0
            guard.phase += dt
        y = f.surface_y(guard.x) - LIFT                          # (back up from inside after rain: a step at a time)
        guard.y += max(-dt * speed, min(dt * speed, y - guard.y)) if abs(y - guard.y) > 3 else y - guard.y

    def step_ant(self, a, dt, speed):
        if a.role == "guard":
            self.step_guard(a, dt, speed)
            return
        now = self.clock.now()
        if now < a.greeting_until:
            a.phase += dt * 8
            return
        if a.role == "forager" and not a.carry and self.outside(a) and not self.raining():
            for c in self.farm.crumbs:                            # (a scout passing hidden food: found!)
                if c["left"] > 0 and not c.get("found", True) and abs(c["x"] - a.x) < 26:
                    self.found(a, c); break
        if a.wait > 0:
            a.wait -= dt
            if a.wait <= 0 and a.then: self.arrive(a)
            return
        if not a.way:
            if a.then: self.arrive(a)
            else: self.decide(a)
            return
        tx, ty = a.way[0]
        dx, dy = tx - a.x, ty - a.y
        dist = math.hypot(dx, dy)
        go = speed * dt
        if dist <= go:
            a.x, a.y = tx, ty; a.way.pop(0)
        else:
            a.x += dx / dist * go; a.y += dy / dist * go
        if dist > 0.5:
            target = math.atan2(dy, dx)
            diff = (target - a.ang + math.pi) % (2 * math.pi) - math.pi
            a.ang += diff * min(1.0, dt * 10)
        a.phase += go * 0.55
        if a.carry == 2 and a.crumb is not None and (a.laid is None or math.hypot(a.x - a.laid[0], a.y - a.laid[1]) > 9):
            self.trail.append((a.x, a.y, now)); a.laid = (a.x, a.y)     # (a scent trail home, behind food being carried)

    def nursery_spot(self, nursery):
        f = self.farm
        x, y = self.room_point(nursery, 0.45)
        if nursery["purpose"] == "nursery":
            pocket = self.rng.choice((-1, 0, 1))
            x = f.nx[nursery["node"]] + pocket * (nursery["rx"] - nursery["ry"]) * nursery["k"] + self.rng.uniform(-2, 2)
        return [x, y + 1]

    def brood_tick(self, dt):
        """The queen lays (in her room: the nurses carry the eggs to the nursery); eggs become larvae, pupae,
        ants (with food from the pantry)."""
        f = self.farm
        now = self.clock.now()
        f.lay_at += dt
        q = f.room("queen")
        if f.lay_at >= LAY_SECS and len(f.brood) < 10 and len(self.ants) + len(f.brood) < MAX_ANTS:
            f.lay_at = 0
            side = self.rng.choice((-1, 1))
            x = self.queen.x + side * self.rng.uniform(16, max(18, q["rx"] * q["k"] * 0.7))
            f.brood.append([x, self.room_point(q, 0.3)[1] + 1, "egg", 0.0]); self.strip_dirty = True
            self.say("A NEW EGG", "%s laid an egg. Soon a nurse will carry it to the nursery." % facts.QUEEN, self.queen, low=True)
        for b in list(f.brood):
            b[3] += dt
            if b[3] >= BROOD_SECS[b[2]]:
                if b[2] == "egg":
                    b[2], b[3] = "larva", 0.0
                    self.sparkles.append([b[0], b[1], now, 0.6])
                    self.say("AN EGG HATCHED", "A tiny larva came out of an egg. The nurses will feed it.", low=True)
                elif b[2] == "larva":
                    b[2], b[3] = "pupa", 0.0
                    self.sparkles.append([b[0], b[1], now, 0.6])
                    self.say("A COCOON", "A larva spun itself a cocoon. Now it's a pupa, changing into an ant inside.", low=True)
                elif f.pantry and len(self.ants) < MAX_ANTS and id(b) not in self.carried:
                    f.pantry.pop(); f.brood.remove(b); f.workers += 1
                    roles = [x.role for x in self.ants]
                    role = min(("digger", "forager", "nurse"), key=lambda r: roles.count(r) / {"digger": 0.4, "forager": 0.4, "nurse": 0.2}[r])
                    name = self.new_name(); f.crew.append([name, role])
                    home = (f.room("nursery") or q)["node"]
                    a = Ant(role, self.nearest_node(b[0], b[1], home), b[0], b[1] - 3, self.rng, name)
                    a.born = now; a.busy = "Just born! Stretching its legs"; a.wait = 3
                    self.ants.append(a)
                    self.sparkles.append([b[0], b[1], now, 1.5])
                    self.say("A NEW ANT!", "Say hello to %s the %s, just out of its cocoon! New ants are pale, and get darker." % (name, facts.ROLES[role][0].lower()), a)
                    self.strip_dirty = True

    # -- food: turns up by itself

    def add_crumb(self, x, kind=None, left=5):
        if kind is None: kind = facts.FOODS[self.food_kind % len(facts.FOODS)][0]; self.food_kind += 1
        c = {"x": x, "kind": kind, "left": left, "found": False}
        self.farm.crumbs.append(c)
        self.strip_dirty = True; self.strip_at = -1e9
        return c

    def drop_food(self):
        """Now and then a bit of food on the ground (sooner when the pantry's empty or babies wait)."""
        f = self.farm
        if self.clock.now() < self.food_at or self.raining(): return
        hungry = not f.pantry or any(b[2] == "pupa" for b in f.brood) and len(f.pantry) < 2
        self.food_at = self.clock.now() + self.rng.uniform(*(FOOD_SOON if hungry else FOOD_EVERY))
        if len(f.crumbs) >= 3: return
        self.add_crumb(self.rng.uniform(GX0 + 40, GX1 - 40))

    def say(self, head, body, ant=None, low=False):
        """Something happening, told top right for a while (and the ant it's about, ringed). low: not over other news."""
        now = self.clock.now()
        if low and self.news and now < self.news_until: return
        self.news, self.news_until = (head, body, ant), now + NEWS_SECS
        self.strip_dirty = True

    def panel_text(self):
        """What's told top right now: news, else a fact."""
        now = self.clock.now()
        if self.news and now < self.news_until: return self.news[0], self.news[1]
        if self.facts_on() and now - self.fact_at < 10: return "ANT FACT", facts.FACTS[self.fact_i % len(facts.FACTS)]
        return None

    # -- now and then, something happens: rain, a beetle, a cave-in, a strawberry

    def start_event(self):
        f = self.farm; now = self.clock.now()
        night = self.night()
        caves = [n for n in range(NS, len(f.nx)) if len(f.adj[n]) == 2 and f.nr[n] <= TUNNEL_R + 0.1 and f.ny[n] > SURF + 40
                 and not any(n == e for _, e in f.entrances)]
        caves = [n for n in caves if not any(math.hypot(f.nx[n] - f.nx[r["node"]], f.ny[n] - f.ny[r["node"]]) < r["rx"] + 16 for r in f.rooms)]
        kinds = ["rain"] + ([] if night else ["beetle", "strawberry"]) + (["cavein"] if caves else [])
        if self.event_order:
            kind = self.event_order.pop(0)
            if kind not in kinds: kind = kinds[0]
        else: kind = self.rng.choice(kinds)
        if kind == "rain":
            self.event = {"kind": "rain", "until": now + RAIN_SECS}
            for a in self.ants:                                   # (everyone outside hurries in)
                if a.role == "guard" or not self.outside(a) or a.carry: continue
                self.come_in(a); a.wait = 0
                s, e = min(f.entrances, key=lambda se: abs(f.nx[se[0]] - a.x))
                a.busy = "Hurrying inside: it's raining!"
                self.walk_to(a, e, ("rest", 2))
            self.say("IT'S RAINING!", "The ants hurry inside and close the doors with little plugs of sand, to keep the water out.")
        elif kind == "beetle":
            ex = f.nx[f.entrances[0][0]]
            x = GX0 + 20 if ex - GX0 > GX1 - ex else GX1 - 20
            self.event = {"kind": "beetle", "x": x, "dir": 1 if x < ex else -1, "state": "coming", "phase": 0.0, "turned": 0.0}
            guard = next((a for a in self.ants if a.role == "guard"), None)
            self.say("A BEETLE!", "A beetle is creeping towards the nest. Watch %s the guard!" % (guard.name if guard else "the guard"), guard)
        elif kind == "cavein":
            n = self.rng.choice(caves)
            self.event = {"kind": "cavein", "node": n, "x": f.nx[n], "y": f.ny[n] + TUNNEL_R - 1, "left": 6, "total": 6}
            for i in range(3): f.fresh.append((f.nx[n] + (i - 1) * 6, f.ny[n], now))
            self.sparkles.append([f.nx[n], f.ny[n], now, 0.8])
            self.say("OH NO, A CAVE-IN!", "Some sand fell into a tunnel. The diggers rush over to clear it, one load at a time.")
        else:
            ex = f.nx[f.entrances[0][0]]
            x = self.rng.uniform(GX0 + 60, GX1 - 60)
            if abs(x - ex) < 120: x = ex + math.copysign(160, (GX0 + GX1) / 2 - ex)
            c = self.add_crumb(x, "strawberry", 14)
            self.event = {"kind": "strawberry", "crumb": c}
            self.say("A STRAWBERRY!", "A big strawberry fell in the grass. It's far too big for one ant: can the scouts find it?")
        self.strip_dirty = True; self.strip_at = -1e9

    def end_event(self):
        self.event = None
        self.event_at = self.clock.now() + self.rng.uniform(*EVENT_EVERY)
        self.strip_dirty = True; self.strip_at = -1e9

    def event_tick(self, dt):
        now = self.clock.now(); ev = self.event
        if ev is None:
            if now >= self.event_at: self.start_event()
            return
        if ev["kind"] == "rain" and now >= ev["until"]:
            self.say("THE RAIN STOPPED", "The diggers take the plugs out of the doors, and the ants go back outside.")
            self.end_event()
        elif ev["kind"] == "beetle":
            guard = next((a for a in self.ants if a.role == "guard"), None)
            if ev["state"] == "coming":
                ev["x"] += ev["dir"] * 14 * dt; ev["phase"] += dt * 7
                if guard and abs(guard.x - ev["x"]) < 24:
                    ev["state"], ev["dir"], ev["turned"] = "leaving", -ev["dir"], now
                    self.say("GO AWAY, BEETLE!", "%s the guard opens its big jaws, and the beetle turns round." % guard.name, guard)
                elif not guard and abs(ev["x"] - self.farm.nx[self.farm.entrances[0][0]]) < 30:
                    ev["state"], ev["dir"], ev["turned"] = "leaving", -ev["dir"], now
            else:
                ev["x"] += ev["dir"] * 34 * dt; ev["phase"] += dt * 14
                if not GX0 + 14 < ev["x"] < GX1 - 14:
                    self.say("PHEW!", "%s chased the beetle away. The nest is safe!" % (guard.name if guard else "The guard"), guard)
                    self.end_event()
        elif ev["kind"] == "strawberry" and not self.live(ev["crumb"]):
            self.say("ALL GONE!", "The whole strawberry is in the pantry now. Lots of ants working together carried it all.")
            self.end_event()

    def settings(self):
        def show(img): self.fx.blit(img, 0, 0)
        def speed_tap():
            v = "busy" if self.conf.get("SPEED", "calm") == "calm" else "calm"; self.conf["SPEED"] = v; appkit.write_conf_value(CONF, "SPEED", v)
        def facts_tap():
            v = "0" if self.facts_on() else "1"; self.conf["FACTS"] = v; appkit.write_conf_value(CONF, "FACTS", v)
        def colors_tap():
            v = "0" if self.colors_on() else "1"; self.conf["COLORS"] = v; appkit.write_conf_value(CONF, "COLORS", v)
        restart = []
        def new_tap():
            k = appkit.choose(show, self.touch, self.clock, "Start a new farm?", "The tunnels, the hill and every ant but ten go",
                              [("new", "Yes: a new farm"), ("close", "No, keep this one")], GOLD, GOLD_TEXT)
            if k == "new": restart.append(1)
        options = [("speed", lambda: "Speed: %s" % SPEED_LABELS[self.conf.get("SPEED", "calm") if self.conf.get("SPEED") in SPEEDS else "calm"], speed_tap),
                   ("facts", lambda: "Ant facts: %s" % ("On" if self.facts_on() else "Off"), facts_tap),
                   ("colors", lambda: "Colour-coded ants: %s" % ("On" if self.colors_on() else "Off"), colors_tap),
                   ("new", lambda: "Start a new farm…", new_tap)]
        self.farm.save(SAVE)
        farm_picture = self.fx.read((0, 0, W, H))                # (the pages draw over the background: put it back after)
        appkit.settings_loop(show, self.touch, self.clock, options, PICKER, DEVICE, GOLD, GOLD_TEXT)
        if restart:
            self.new_farm()
        else:
            self.fx.blit(farm_picture, 0, 0); self.fx.fx.afx_forget(); self.strip_dirty = True; self.draw_strip(force=True)

    def draw_hold(self, k):
        box = (GX0 + 12, GY0 + 96, GX0 + 172, GY0 + 99)
        fill = int(round((box[2] - box[0]) * k)) if k > 0 else -1
        if fill == self.hold_shown: return
        self.hold_shown = fill
        self.fx.blit(appkit.hold_bar(self.strip_crop(box), (0, 0, box[2] - box[0], box[3] - box[1]), k), box[0], box[1])

    def strip_crop(self, box):
        if not hasattr(self, "_hold_bg") or self.strip_at != getattr(self, "_hold_at", None):
            self._hold_bg, self._hold_at = self.fx.read(box), self.strip_at
        return self._hold_bg

    # -- running

    def run(self):
        frame = 1.0 / FPS
        last_min = None
        while True:
            t0 = self.clock.now()
            if SIM and self.clock.t >= SIM: break
            for ev in self.presses.poll():
                if ev[0] == "hold": self.draw_hold(0); self.settings()        # (taps: nothing; it runs on its own)
            self.draw_hold(self.presses.hold_frac())
            lt = time.localtime(self.clock.wall())
            part = self.daypart()
            night = part == "night"
            speed = self.speed() * (0.6 if night else 1.0)
            if self.set_dirt(night): self.draw_all()                     # (night falls, or day breaks: the dirt too)
            if part != self.part:
                if part == "day": self.say("GOOD MORNING!", "The sun is up. The ants wake up, and the foragers go out to look for breakfast.")
                elif part == "dusk" and self.part == "day": self.say("GOOD EVENING", "It's getting dark. Soon the ants will snuggle up together for the night.")
                elif night: self.say("NIGHT-NIGHT", "Most of the ants sleep close to the queen. A few nurses stay up to look after the babies.", self.queen)
                self.part = part
            self.dig_tokens = min(3.0, self.dig_tokens + frame * DIGS_PER_HOUR / 3600 * (0.3 if night else 1.0) * (1.6 if self.conf.get("SPEED") == "busy" else 1.0))
            for a in self.ants: self.step_ant(a, frame, speed)
            self.queen.ang = 0.25 * math.sin(self.clock.now() * 0.3); self.queen.phase += frame * 0.4
            self.drop_food()
            self.event_tick(frame)
            self.brood_tick(frame * (1 if not SIM else BROOD_X))
            if self.clock.now() - self.fact_at > FACT_SECS: self.fact_i += 1; self.fact_at = self.clock.now(); self.strip_dirty = True
            m = (lt.tm_hour, lt.tm_min)
            if m != last_min: last_min = m; self.strip_dirty = True
            if self.panel_text() != self.shown: self.strip_dirty = True
            self.draw_strip()
            self.draw_frame()
            if self.clock.now() - self.saved_at > 60 and not SIM: self.farm.save(SAVE); self.saved_at = self.clock.now()
            if not SIM: self.backlight.update(self.clock.now())
            if SIM: self.clock.advance(frame)
            else:
                dt = frame - (time.monotonic() - t0)
                if dt > 0: time.sleep(dt)
        self.farm.save(SAVE)

    def draw_frame(self):
        fx = self.fx.fx; f = self.farm
        fx.afx_ants_clear()
        now = self.clock.now()
        colors = self.colors_on()
        while self.trail and now - self.trail[0][2] > TRAIL_SECS: self.trail.popleft()
        for x, y, t in self.trail: fx.afx_ant(x, y, 0, 1 - (now - t) / TRAIL_SECS, 1, 0, 0, 9)
        while f.fresh and now - f.fresh[0][2] >= 60:
            f.fresh.pop(0)
        for x, y, born in f.fresh:
            age = now - born
            fx.afx_ant(x, y + 3, 0, age, 1, 0, 0, 6)
        for x, y, rgb in f.pantry: fx.afx_ant(x, y, 0.3 * ((int(x) % 5) - 2), 0, 1.0, 0, rgb32(rgb), 5)
        ev = self.event
        if ev and ev["kind"] == "cavein": fx.afx_ant(ev["x"], ev["y"], 0, 0, ev["left"] / ev["total"], 0, 0, 13)
        for b in f.brood:
            if id(b) in self.carried: continue
            x, y, stage = b[0], b[1], b[2]
            fx.afx_ant(x, y, 0.2 * ((int(x * 7) % 5) - 2), 0, 1.0, 0, 0, {"egg": 2, "larva": 3, "pupa": 4}[stage])
        q = self.queen
        top = self.news[2] if self.news and now < self.news_until else None
        fx.afx_ant(q.x, q.y, q.ang, q.phase, ANT_SIZE, 0, 0, 1)
        if q is top: fx.afx_style(0, 0, 1)                      # (the ant that's ringed, and its ring: over the words in the sky)
        for a in sorted(self.ants, key=lambda a: a is top):     # (the one ringed on top)
            fx.afx_ant(a.x + 0.8 * math.sin(now * 3 + a.seed) * (1 if a.way else 0), a.y, a.ang, a.phase, ANT_SIZE, a.carry, a.carry_rgb, a.kind)
            fx.afx_style(rgb32(facts.ROLE_COLORS[a.role]) if colors else 0, 1 - (now - a.born) / CALLOW_SECS if a.born else 0, int(a is top))
            if a.role == "guard" and now < a.greeting_until:
                # A brief pair of glints just above the touching antennae.
                x = a.x + math.cos(a.ang) * 9 * ANT_SIZE / 1.25
                y = a.y + math.sin(a.ang) * 9 * ANT_SIZE / 1.25 - 6
                fx.afx_ant(x, y, 0, (a.greeting_until - now) / 0.8, 1, 0, 0, 7)
        if ev and ev["kind"] == "beetle":
            fx.afx_ant(ev["x"], f.surface_y(ev["x"]) - LIFT - 1, 0 if ev["dir"] > 0 else math.pi, ev["phase"], 1.4, 0, 0, 12)
        if ev and ev["kind"] == "rain":
            for i in range(48):
                x = GX0 + 8 + (i * 157.3) % (GX1 - GX0 - 16)
                y = GY0 + 4 + (now * 230 + i * 53.7) % (SURF - GY0 - 12)
                fx.afx_ant(x + 0.2 * (y - GY0), y, 0, 0, 1, 0, 0, 11)
        self.sparkles = [s for s in self.sparkles if now - s[2] < SPARKLE_SECS]
        for x, y, t, size in self.sparkles: fx.afx_ant(x, y, 0, (now - t) / SPARKLE_SECS, size, 0, 0, 10)
        if top is not None and (top is q or any(top is b for b in self.ants)):      # (the ant the news is about, ringed)
            fx.afx_ant(top.x, top.y, 0, now, (19 if top is q else 13) * ANT_SIZE, 0, rgb32(GOLD), 8); fx.afx_style(0, 0, 1)
        fx.afx_frame()


def main():
    import signal
    app = None
    def stop(*a):
        if app and app.farm:
            try: app.farm.save(SAVE)
            except OSError: pass
        sys.exit(0)
    signal.signal(signal.SIGTERM, stop)
    app = App()
    app.run()


if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: sys.exit(0)
