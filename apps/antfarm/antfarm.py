"""Ant farm: a colony in a glass farm that digs, forages and grows, day after day.

The ants dig tunnels and rooms (a royal room for the queen, a nursery, a pantry, more as they go),
carrying each load of sand up to the hill by the entrance, which grows. The queen lays eggs; nurses
look after them; eggs become larvae, then pupae, then new ants, as long as there's food in the
pantry. The farm is kept (APP_DATA/farm.json), so it's a little further on each day; at night the sky
goes dark and the ants slow down.

It runs on its own, nothing to do but watch: now and then a bit of food turns up on the ground
(sooner when the pantry's empty), and the foragers find it and carry it down. Taps do nothing; press
and hold two seconds for Settings (speed, facts, a new farm; Device settings, Apps).

On a desktop (tools/snap.py):
  ANT_FB      the screen: /dev/fb0, or a plain file (800x480 XRGB)
  ANT_LIB     fx/libantfx.so (.dylib on a Mac)
  and appkit's APP_FONTS, APP_SIM, APP_NOW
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

CONF = os.path.join(DATA, "antfarm.conf")
SAVE = os.path.join(DATA, "farm.json")
DEVICE_CONF = os.path.join(os.path.dirname(os.path.abspath(DATA)), "device.conf")

# the farm: glass inside a wooden frame; sky above the ground, sand below
GX0, GY0, GX1, GY1 = 18, 18, 782, 462
SURF = 100                                       # the ground's level (the sand's top)
SAND = (GX0, SURF, GX1, GY1)
MARGIN = 14                                      # tunnels keep this far from the glass's edges
STEP = 4.0                                       # a dig: the tunnel this much longer
TUNNEL_R = 5.5                                   # a tunnel's half-width
SURF_STEP = 10                                   # the ground's walking points, this far apart
NS = (GX1 - GX0 - 16) // SURF_STEP + 1           # how many
MOUND_CELL = 4
FPS = 15
ANT_SIZE = 1.25                                  # (1: 12 px long)
MAX_ANTS = 36
BROOD_SECS = {"egg": 15 * 60, "larva": 15 * 60, "pupa": 15 * 60}     # (a new ant 45 minutes after its egg)
LAY_SECS = 6 * 60
SPEEDS = {"calm": 20.0, "busy": 34.0}            # walking, px a second (by day)
SPEED_LABELS = {"calm": "Calm", "busy": "Busy"}
FACT_SECS = 40
FOOD_EVERY = (180, 480)                          # (seconds between bits of food turning up; a hungry colony: FOOD_SOON)
FOOD_SOON = (30, 90)
DIGS_PER_HOUR = 150                              # the colony's digging, by day: 600 px of tunnel an hour (the farm full in a day or two)
FULL = 1800                                      # points dug when the farm's full (then they keep it tidy)
INFO_SECS = 8
WOOD, WOOD_DARK = (150, 100, 58), (96, 60, 32)
SAND_TOP, SAND_LOW = (226, 192, 140), (176, 132, 86)
TUNNEL, RIM = (150, 112, 74), (176, 136, 90)
DARK, DARK_K = (16, 20, 38), 0.36    # night: the dirt and the hill this much of the way to DARK (the sky's already dark)
TEXT = (255, 255, 255)
GOLD, GOLD_TEXT = (255, 200, 80), (30, 20, 8)


def rgb32(c): return (c[0] << 16) | (c[1] << 8) | c[2]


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

def frame_picture():
    """The wooden frame, and the glass's edge."""
    img = Image.new("RGB", (W, H), WOOD); d = ImageDraw.Draw(img)
    for i in range(GX0):
        k = i / GX0
        c = tuple(int(WOOD_DARK[j] + (WOOD[j] - WOOD_DARK[j]) * (1 - abs(0.5 - k) * 2) ** 0.6) for j in range(3))
        d.rectangle((i, i, W - 1 - i, H - 1 - i), outline=c)
    rng = random.Random(3)
    for _ in range(40):                                          # (the wood's grain, along the frame)
        y = rng.randrange(2, GY0 - 2); x = rng.randrange(0, W - 120)
        d.line((x, y, x + rng.randrange(40, 160), y), fill=(132, 86, 48))
        d.line((x, H - 1 - y, x + rng.randrange(40, 160), H - 1 - y), fill=(132, 86, 48))
    screw = Image.new("RGBA", (24, 24))
    detail = ImageDraw.Draw(screw)
    detail.ellipse((4, 4, 20, 20), fill=(186, 186, 180), outline=(90, 90, 86), width=2)
    detail.line((6, 12, 18, 12), fill=(90, 90, 86), width=2)
    screw = screw.resize((12, 12), Image.Resampling.LANCZOS)
    for s in range(4):                                           # screws in the corners
        x = 9 if s % 2 == 0 else W - 10; y = 9 if s < 2 else H - 10
        img.paste(screw, (x - 6, y - 6), screw)
    return img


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


def daypart(hour):
    if 7 <= hour < 18: return "day"
    if hour in (6, 18, 19): return "dusk"
    return "night"


# ---------------------------------------------------------------------- the colony

class Ant:
    __slots__ = ("x", "y", "ang", "phase", "role", "node", "way", "then", "carry", "carry_rgb", "wait", "busy", "seed", "kind", "home", "greeted", "greeting_until")

    def __init__(self, role, node, x, y, rng):
        self.role, self.node, self.x, self.y = role, node, x, y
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
        for i in range(NS): self.ny[i] = self.surface_y(self.nx[i]) - 3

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
        data = {"v": 2, "surface": SURF, "created": self.created, "sand": self.sand_seed, "stone": self.stone, "nodes": nodes, "edges": edges, "entrances": self.entrances,
                "tips": tips, "rooms": self.rooms, "mound": [round(m, 2) for m in self.mound], "crumbs": self.crumbs,
                "pantry": self.pantry, "brood": self.brood, "workers": self.workers}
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
        if f.stone: f.stone[1] += dy
        for x, y, r in d["nodes"]: f.add_node(x, y + dy, r)
        for a, b in d["edges"]: f.link(a, b)
        f.entrances = [tuple(e) for e in d["entrances"]]
        f.rooms = d["rooms"]
        f.tips = []
        for t in d["tips"]:
            if "room" in t: t["room"] = f.rooms[t["room"]]
            f.tips.append(t)
        f.mound = d["mound"][:len(f.mound)] + [0.0] * max(0, len(f.mound) - len(d["mound"]))
        f.crumbs, f.pantry, f.brood, f.workers = d["crumbs"], d["pantry"], d["brood"], d["workers"]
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
        self.info = None; self.info_at = -1e9
        self.strip_dirty, self.strip_at = True, -1e9
        self.hold_shown = -1
        self.dirt_night = None; self.set_dirt(daypart(time.localtime(self.clock.wall()).tm_hour) == "night")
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
        self.queen = Ant("queen", q["node"], f.nx[q["node"]], f.ny[q["node"]] + 2, self.rng)
        self.queen.ang = 0.0
        self.ants = []
        roles = ["digger", "digger", "forager", "digger", "nurse", "forager", "digger", "nurse", "forager", "digger"]
        for i in range(f.workers):
            role = "guard" if i == 0 else roles[i % len(roles)]
            n = self.rng.choice([e[1] for e in f.entrances] + [q["node"]])
            if role == "guard": n = f.entrances[0][0]
            a = Ant(role, n, f.nx[n], f.ny[n], self.rng)
            a.wait = self.rng.uniform(0, 3)
            self.ants.append(a)

    def draw_all(self):
        """The whole screen: frame, sand (every tunnel carved again), sky."""
        f = self.farm
        frame = frame_picture()
        self.fx.blit(frame, 0, 0, to_screen=False)
        self.fx.blit(self.sand(f.sand_seed), SAND[0], SAND[1], to_screen=False)
        f.carve_all(self.fx)
        f.settle_surface()
        self.strip_dirty = True; self.draw_strip(force=True)
        self.fx.fx.afx_show(0, 0, 0, 0)
        self.fx.fx.afx_forget()

    # -- the sky strip: the sky, the hill, food on the ground, the time, a fact

    def draw_strip(self, force=False):
        now = self.clock.now()
        if not force and (not self.strip_dirty or now - self.strip_at < 1.0): return
        self.strip_dirty, self.strip_at = False, now
        f = self.farm
        w, h = GX1 - GX0, SURF + 2 - GY0
        lt = time.localtime(self.clock.wall()); part = daypart(lt.tm_hour)
        top, low = SKY[part]
        g = Image.new("RGB", (1, 32))
        for y in range(32): g.putpixel((0, y), tuple(int(top[j] + (low[j] - top[j]) * y / 31) for j in range(3)))
        img = g.resize((w * 2, h * 2), Image.BILINEAR); d = ImageDraw.Draw(img)
        if part == "night":
            rng = random.Random(9)
            for _ in range(50):
                x, y = rng.randrange(w), rng.randrange(h - 30); b = rng.randrange(120, 255)
                d.rectangle((x * 2, y * 2, x * 2 + 1, y * 2 + 1), fill=(b, b, b))
            d.ellipse((793, 29, 831, 67), fill=(244, 240, 220))
        elif part == "day":
            d.ellipse((789, 27, 835, 73), fill=(255, 236, 150))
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
        for s, n in f.entrances:                                 # the way in: a dark hole in the hill's top
            x = f.nx[s] - GX0; y = f.surface_y(f.nx[s]) - GY0
            d.ellipse((x * 2 - 12, y * 2 - 4, x * 2 + 12, y * 2 + 6), fill=(70, 48, 28))
        for c in f.crumbs:
            x = c["x"] - GX0; y = f.surface_y(c["x"]) - GY0 - 3
            col = dict((k, rgb) for k, _, rgb in facts.FOODS).get(c["kind"], (200, 160, 100))
            r = 3 + min(4, c["left"] * 0.6)
            x, y, r = 2*x, 2*y, 2*r
            if c["kind"] == "sugar":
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
        d = ImageDraw.Draw(img)
        # the time and the colony, top left
        txt = (255, 255, 255) if part != "day" else (24, 40, 70)
        sub = (220, 226, 240) if part != "day" else (40, 64, 100)
        days = int((self.clock.wall() - f.created) // 86400) + 1
        clock = "%d:%02d %s" % (lt.tm_hour % 12 or 12, lt.tm_min, "PM" if lt.tm_hour >= 12 else "AM")
        status = "%s    ·    Day %d    ·    %d ants" % (clock, days, f.workers + 1)
        if f.brood: status += "    ·    %d babies" % len(f.brood)
        d.text((12, 5), status, font=font(14, True), fill=txt)
        hungry = not f.pantry and any(b[2] == "pupa" and b[3] >= BROOD_SECS["pupa"] for b in f.brood)
        hint = "Food! Watch the foragers" if f.crumbs else ("The babies are hungry: the foragers are out looking" if hungry else "")
        d.text((12, 25), hint, font=font(12, hungry), fill=(255, 220, 140) if hungry and part != "day" else ((150, 60, 20) if hungry else sub))
        # an ant fact, top right
        if self.info and self.clock.now() - self.info_at < INFO_SECS: head, body = self.info
        elif self.facts_on() and now - self.fact_at < 10: head, body = "ANT FACT", facts.FACTS[self.fact_i % len(facts.FACTS)]
        else: head = body = None
        if head:
            bx0, bw = w - 330, 318
            lines = wrap(d, body, font(13), bw - 20)[:4]
            bh = 26 + 17 * len(lines)
            panel = Image.new("RGBA", (bw, bh), (0, 0, 0, 0))
            ImageDraw.Draw(panel).rounded_rectangle((0, 0, bw - 1, bh - 1), radius=10, fill=(20, 24, 40, 170))
            img.paste(panel, (bx0, 6), panel)
            d.text((bx0 + 10, 12), head, font=font(12, True), fill=GOLD)
            for i, l in enumerate(lines): d.text((bx0 + 10, 29 + i * 17), l, font=font(13), fill=(240, 240, 250))
        self.fx.blit(img.crop((0, 0, w, SURF - GY0)), GX0, GY0)

    # -- the ants

    def walk_to(self, a, node, then, extra=()):
        p = self.farm.path(a.node, node)
        if p is None: a.node = node; a.x, a.y = self.farm.nx[node], self.farm.ny[node]; p = [node]
        a.way = [(self.farm.nx[n], self.farm.ny[n]) for n in p[1:]] + list(extra)
        a.node = node; a.then = then

    def room_point(self, r, spread=0.7):
        f = self.farm; n = r["node"]; k = max(0.3, r["k"])
        return (f.nx[n] + self.rng.uniform(-1, 1) * r["rx"] * k * spread, f.ny[n] + r["ry"] * k * 0.45)

    def decide(self, a):
        """What an ant does next."""
        f = self.farm
        night = daypart(time.localtime(self.clock.wall()).tm_hour) == "night"
        if night and self.rng.random() < 0.5:
            a.wait = self.rng.uniform(4, 12); a.busy = "Resting: ants slow down at night"; return
        if a.role == "digger":
            if not f.tips: self.new_tip()
            if f.tips and self.dig_tokens >= 1 and self.rng.random() < 0.85:
                self.dig_tokens -= 1
                t = self.rng.choice(f.tips)
                a.busy = "Digging a new tunnel" if "room" not in t else "Digging out a room"
                self.walk_to(a, t["node"], ("dig", t))
            elif self.rng.random() < 0.4 and f.entrances:
                s_, _ = self.rng.choice(f.entrances)
                a.busy = "Tidying the hill"
                self.walk_to(a, s_, ("rest", self.rng.uniform(2, 6)), extra=[(f.nx[s_] + self.rng.uniform(-20, 20), f.surface_y(f.nx[s_]) - 3)])
            else:
                self.wander(a, "Checking the tunnels")
        elif a.role == "forager":
            live = [c for c in f.crumbs if c["left"] > 0]
            if live:
                c = min(live, key=lambda c: abs(c["x"] - f.nx[a.node]))
                a.busy = "Fetching %s" % dict((k, w) for k, w, _ in facts.FOODS).get(c["kind"], "food")
                s = f.surface_node(c["x"])
                self.walk_to(a, s, ("take", c), extra=[(c["x"], f.surface_y(c["x"]) - 3)])
            elif self.rng.random() < 0.45:
                s = self.rng.randrange(NS)
                a.busy = "Looking for food outside"
                self.walk_to(a, s, ("rest", 1.5))
            else:
                self.wander(a, "Waiting for news of food")
        elif a.role == "nurse":
            r = f.room("nursery") or f.room("queen")
            if f.brood and self.rng.random() < 0.6:
                b = self.rng.choice(f.brood)
                a.busy = "Cleaning %s" % {"egg": "an egg", "larva": "a larva", "pupa": "a pupa"}[b[2]]
                near = f.near(b[0], b[1], 60) or [r["node"]]          # (the room it's in: eggs laid before the nursery was dug are in the queen's)
                n = min(near, key=lambda i: (f.nx[i] - b[0]) ** 2 + (f.ny[i] - b[1]) ** 2)
                self.walk_to(a, n, ("rest", self.rng.uniform(2, 5)), extra=[(b[0] + self.rng.uniform(-6, 6), b[1] - 3)])
            elif self.rng.random() < 0.3:
                q = f.room("queen")
                a.busy = "Feeding the queen"
                self.walk_to(a, q["node"], ("rest", 3), extra=[(self.queen.x + 14, self.queen.y)])
            else:
                a.busy = "Tidying the nursery"
                self.walk_to(a, r["node"], ("rest", self.rng.uniform(1, 4)), extra=[self.room_point(r)])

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

    def arrive(self, a):
        f = self.farm
        what = a.then; a.then = None
        if not what: return
        if what[0] == "dig":
            t = what[1]
            if t not in f.tips: return
            a.wait = 1.2; a.then = ("dug", t)
            a.busy = "Digging" if "room" not in t else "Digging out the %s" % {"queen": "queen's room", "nursery": "nursery", "pantry": "pantry"}.get(t["room"]["purpose"], "room")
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
            a.carry, a.carry_rgb = 1, rgb32((200, 164, 112))
            s, e = min(f.entrances, key=lambda se: len(f.path(a.node, se[1]) or range(9999)))
            a.busy = "Carrying sand up to the hill"
            spot = f.nx[s] + self.rng.uniform(-18, 18)
            self.walk_to(a, s, ("drop", spot), extra=[(spot, f.surface_y(spot) - 3)])
        elif what[0] == "drop":
            f.pile(what[1]); a.carry = 0; f.settle_surface(); self.strip_dirty = True
            a.node = f.surface_node(a.x); a.wait = 0.6
        elif what[0] == "take":
            c = what[1]
            if c in f.crumbs and c["left"] > 0:
                c["left"] -= 1
                a.greeted = False
                a.carry, a.carry_rgb = 2, rgb32(dict((k, rgb) for k, _, rgb in facts.FOODS).get(c["kind"], (200, 160, 100)))
                if c["left"] <= 0: f.crumbs.remove(c)
                self.strip_dirty = True
                a.node = f.surface_node(a.x)
                r = f.room("pantry") or f.room("queen")
                a.busy = "Carrying food to the pantry"
                spot = self.pantry_spot()
                self.walk_to(a, r["node"], ("store", spot), extra=[(spot[0], spot[1] - 3)])
            else:
                a.node = f.surface_node(a.x)
        elif what[0] == "store":
            if a.carry == 2 and len(f.pantry) < 40:
                sx, sy = what[1]
                rgb = ((a.carry_rgb >> 16) & 255, (a.carry_rgb >> 8) & 255, a.carry_rgb & 255)
                f.pantry.append([sx, sy, list(rgb)])
            a.carry = 0; a.wait = 0.8
        elif what[0] == "rest":
            a.wait = what[1]

    def step_guard(self, guard, dt, speed):
        f = self.farm
        entrance = f.nx[guard.node]
        now = self.clock.now()
        if now < guard.greeting_until:
            guard.phase += dt * 8
            return
        for visitor in self.ants:
            if visitor.carry != 2 or visitor.greeted:
                continue
            dx, dy = visitor.x - guard.x, visitor.y - guard.y
            if 12 <= math.hypot(dx, dy) <= 18 and abs(dy) < 8:
                guard.ang = math.atan2(dy, dx)
                visitor.ang = guard.ang + math.pi
                visitor.greeted = True
                guard.greeting_until = visitor.greeting_until = now + 0.8
                guard.busy = "Greeting a returning forager"
                guard.home = entrance + (-13 if dx > 0 else 13)
                return
        if guard.home is None:
            guard.home = entrance + 9
        distance = guard.home - guard.x
        step = min(abs(distance), dt * speed)
        if step:
            guard.x += math.copysign(step, distance)
            guard.ang = 0 if distance > 0 else math.pi
            guard.phase += step * 0.55
        else:
            guard.ang = math.pi if guard.x > entrance else 0
            guard.phase += dt
        guard.y = f.surface_y(guard.x) - 3
        guard.busy = "Keeping watch at the entrance"

    def step_ant(self, a, dt, speed):
        if a.role == "guard":
            self.step_guard(a, dt, speed)
            return
        if self.clock.now() < a.greeting_until:
            a.phase += dt * 8
            return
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

    def brood_tick(self, dt):
        """The queen lays; eggs become larvae, pupae, ants (with food from the pantry)."""
        f = self.farm
        f.lay_at += dt
        nursery = f.room("nursery") or f.room("queen")
        if f.lay_at >= LAY_SECS and len(f.brood) < 10 and len(self.ants) + len(f.brood) < MAX_ANTS:
            f.lay_at = 0
            x, y = self.room_point(nursery, 0.45)
            if nursery["purpose"] == "nursery":
                pocket = self.rng.choice((-1, 0, 1))
                x = f.nx[nursery["node"]] + pocket * (nursery["rx"] - nursery["ry"]) * nursery["k"] + self.rng.uniform(-2, 2)
            f.brood.append([x, y + 1, "egg", 0.0]); self.strip_dirty = True
        for b in list(f.brood):
            b[3] += dt
            if b[3] >= BROOD_SECS[b[2]]:
                if b[2] == "egg": b[2], b[3] = "larva", 0.0
                elif b[2] == "larva": b[2], b[3] = "pupa", 0.0
                elif f.pantry and len(self.ants) < MAX_ANTS:
                    f.pantry.pop(); f.brood.remove(b); f.workers += 1
                    roles = [x.role for x in self.ants]
                    role = min(("digger", "forager", "nurse"), key=lambda r: roles.count(r) / {"digger": 0.5, "forager": 0.3, "nurse": 0.2}[r])
                    self.ants.append(Ant(role, nursery["node"], b[0], b[1] - 3, self.rng))
                    self.strip_dirty = True

    # -- food: turns up by itself

    def drop_food(self):
        """Now and then a bit of food on the ground (sooner when the pantry's empty or babies wait)."""
        f = self.farm
        if self.clock.now() < self.food_at: return
        hungry = not f.pantry or any(b[2] == "pupa" for b in f.brood) and len(f.pantry) < 2
        self.food_at = self.clock.now() + self.rng.uniform(*(FOOD_SOON if hungry else FOOD_EVERY))
        if len(f.crumbs) >= 3: return
        kind = facts.FOODS[self.food_kind % len(facts.FOODS)]; self.food_kind += 1
        f.crumbs.append({"x": self.rng.uniform(GX0 + 40, GX1 - 40), "kind": kind[0], "left": 5})
        self.strip_dirty = True; self.strip_at = -1e9

    def settings(self):
        def show(img): self.fx.blit(img, 0, 0)
        def speed_tap():
            v = "busy" if self.conf.get("SPEED", "calm") == "calm" else "calm"; self.conf["SPEED"] = v; appkit.write_conf_value(CONF, "SPEED", v)
        def facts_tap():
            v = "0" if self.facts_on() else "1"; self.conf["FACTS"] = v; appkit.write_conf_value(CONF, "FACTS", v)
        restart = []
        def new_tap():
            k = appkit.choose(show, self.touch, self.clock, "Start a new farm?", "The tunnels, the hill and every ant but ten go",
                              [("new", "Yes: a new farm"), ("close", "No, keep this one")], GOLD, GOLD_TEXT)
            if k == "new": restart.append(1)
        options = [("speed", lambda: "Speed: %s" % SPEED_LABELS[self.conf.get("SPEED", "calm") if self.conf.get("SPEED") in SPEEDS else "calm"], speed_tap),
                   ("facts", lambda: "Ant facts: %s" % ("On" if self.facts_on() else "Off"), facts_tap),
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
            speed = self.speed() * (0.6 if daypart(lt.tm_hour) == "night" else 1.0)
            night = daypart(lt.tm_hour) == "night"
            if self.set_dirt(night): self.draw_all()                     # (night falls, or day breaks: the dirt too)
            self.dig_tokens = min(3.0, self.dig_tokens + frame * DIGS_PER_HOUR / 3600 * (0.3 if night else 1.0) * (1.6 if self.conf.get("SPEED") == "busy" else 1.0))
            for a in self.ants: self.step_ant(a, frame, speed)
            self.queen.ang = 0.25 * math.sin(self.clock.now() * 0.3); self.queen.phase += frame * 0.4
            self.drop_food()
            self.brood_tick(frame * (1 if not SIM else float(os.environ.get("ANT_BROOD_X", "1"))))
            if self.strip_at < self.fact_at + 10 <= t0: self.strip_dirty = True
            if self.clock.now() - self.fact_at > FACT_SECS: self.fact_i += 1; self.fact_at = self.clock.now(); self.strip_dirty = True
            m = (lt.tm_hour, lt.tm_min)
            if m != last_min: last_min = m; self.strip_dirty = True
            if self.info and self.clock.now() - self.info_at > INFO_SECS: self.info = None; self.strip_dirty = True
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
        while f.fresh and now - f.fresh[0][2] >= 60:
            f.fresh.pop(0)
        for x, y, born in f.fresh:
            age = now - born
            fx.afx_ant(x, y + 3, 0, age, 1, 0, 0, 6)
        for x, y, rgb in f.pantry: fx.afx_ant(x, y, 0.3 * ((int(x) % 5) - 2), 0, 1.0, 0, rgb32(rgb), 5)
        for x, y, stage, age in f.brood:
            fx.afx_ant(x, y, 0.2 * ((int(x * 7) % 5) - 2), 0, 1.0, 0, 0, {"egg": 2, "larva": 3, "pupa": 4}[stage])
        q = self.queen
        fx.afx_ant(q.x, q.y, q.ang, q.phase, ANT_SIZE, 0, 0, 1)
        for a in self.ants:
            fx.afx_ant(a.x + 0.8 * math.sin(self.clock.now() * 3 + a.seed) * (1 if a.way else 0), a.y, a.ang, a.phase, ANT_SIZE, a.carry, a.carry_rgb, a.kind)
            if a.role == "guard" and now < a.greeting_until:
                # A brief pair of glints just above the touching antennae.
                x = a.x + math.cos(a.ang) * 9
                y = a.y + math.sin(a.ang) * 9 - 6
                fx.afx_ant(x, y, 0, (a.greeting_until - now) / 0.8, 1, 0, 0, 7)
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
