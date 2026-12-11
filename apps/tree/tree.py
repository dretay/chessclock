"""Seed to tree: one tree growing from a seed, in real time, over two weeks (or one, or a month): the seed
swells and puts down a root, a shoot breaks through the soil, seed leaves, a seedling, a sapling, a tree
with branches, blossom (bees come), fruit that ripens and falls; then one of its seeds starts the next
tree (an apple tree, then a cherry, then an oak, and round again). The screen is half sky, half soil, so
the roots grow too.

Around it: the sun and the moon cross the sky with the time of day, clouds drift, now and then it rains
(and the tree drinks), a worm wanders in the soil. The tree is kept (APP_DATA/tree.json).

It's hands off: taps do nothing. Press and hold two seconds for Settings (how long a tree takes, facts,
plant a new seed; Device settings, Apps).

On a desktop (tools/snap.py):
  TREE_FB     the screen: /dev/fb0, or a plain file (800x480 XRGB)
  TREE_LIB    fx/libtreefx.so (.dylib on a Mac)
  TREE_AGE    (with APP_SIM) start the tree this far through its life (0..1), to see a stage
  and appkit's APP_FONTS, APP_SIM, APP_NOW, APP_SEED
"""
import json, math, os, random, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import appkit                                                   # noqa: E402
from appkit import W, H, SIM, font, wrap                        # noqa: E402
SYSTEM, DATA, PICKER, DEVICE = appkit.paths(HERE)

from PIL import Image, ImageDraw, ImageEnhance                   # noqa: E402

CONF = os.path.join(DATA, "tree.conf")
SAVE = os.path.join(DATA, "tree.json")
DEVICE_CONF = os.path.join(os.path.dirname(os.path.abspath(DATA)), "device.conf")

FPS = 15
GROUND = 300
TX = 400                                         # (where the seed is planted)
SEED_Y = 330
HEAD = (10, 6, 446, 114)
CARD = (450, 10, 790, 124)
CLOUD_Y0, CLOUD_Y1 = 128, 176                    # (the clouds' tops: below the header and the card, never over their words)
HOLD_BAR = (18, 108, 178, 111)
LEAF_GREEN, LEAF_TEXT = (110, 190, 90), (12, 30, 10)
DAYS = {"week": 7, "fortnight": 14, "month": 30}
DAYS_LABELS = {"week": "A week", "fortnight": "Two weeks", "month": "A month"}
REDRAW_SECS = 300                                # (the tree's picture again: at most this often, unless the stage changes)
FACT_SECS = 40

# the stages: (from, name, what's happening)
STAGES = [
    (0.00, "Seed", "The seed is in the soil, soaking up water. It swells, and its skin splits."),
    (0.03, "Root", "First a root comes out and grows down, to find water and hold the plant in place."),
    (0.07, "Sprout", "A shoot pushes up through the soil towards the light, bent like a hook to protect its tip."),
    (0.11, "Seedling", "Two seed leaves open first: they carry food from the seed. Then the first real leaves come."),
    (0.24, "Sapling", "The stem gets woody and tall. The leaves make food from sunlight, air and water."),
    (0.42, "Tree", "Branches spread out to catch as much light as they can. Underground the roots spread just as far."),
    (0.66, "Blossom", "Flowers open, and bees come for their nectar, carrying pollen from flower to flower."),
    (0.76, "Fruit", "Where each flower was, a fruit grows, with seeds inside. It ripens as it grows."),
    (0.93, "Seeds", "The ripe fruit falls. The seeds inside could grow into new trees: one of them will."),
]
RIBBON = ["Seed", "Root", "Sprout", "Seedling", "Sapling", "Tree", "Blossom", "Fruit"]

# the kinds of tree: name, seed (colour, size), leaf colour, leaf shape (w, h), blossom colour, fruit colour (ripe), fruit size, bark
KINDS = {
    "apple": ("Apple tree", (110, 70, 40), 7, (80, 160, 70), (12, 7), (250, 210, 222), (214, 40, 40), 7, (120, 84, 56)),
    "cherry": ("Cherry tree", (220, 200, 160), 5, (70, 150, 80), (11, 6), (250, 180, 205), (170, 20, 40), 4, (110, 62, 52)),
    "oak": ("Oak tree", (150, 104, 50), 8, (90, 140, 60), (10, 8), (200, 210, 120), (160, 120, 60), 6, (104, 84, 64)),
}
ORDER = ["apple", "cherry", "oak"]
FACTS = [
    "A tree's roots can spread out further than its branches do.",
    "Trees breathe in the air we breathe out, and breathe out the air we breathe in.",
    "You can tell how old a tree is by counting the rings inside its trunk: one ring for each year.",
    "The tallest trees in the world are redwoods: taller than a 30-storey building.",
    "An apple seed takes about 6 to 10 years to grow into a tree that has apples.",
    "An oak tree can make 2,000 acorns in a single year.",
    "Leaves are green because of chlorophyll, which they use to turn sunlight into food.",
    "A big tree drinks hundreds of litres of water on a hot day, through its roots.",
    "Some trees talk to each other underground, through tiny threads of fungus between their roots.",
    "The oldest trees in the world are bristlecone pines: some are nearly 5,000 years old.",
    "Earthworms help trees: their tunnels let air and water into the soil.",
    "Bees carry pollen from flower to flower. Without it, there would be no fruit.",
]


def lerp(a, b, k): return a + (b - a) * k
def mix(c, d, k): return tuple(int(lerp(c[i], d[i], k)) for i in range(3))
def clamp(v, a=0.0, b=1.0): return a if v < a else b if v > b else v
def smooth(v): v = clamp(v); return v * v * (3 - 2 * v)


def stage_at(g):
    i = 0
    for k, (start, _, _) in enumerate(STAGES):
        if g >= start: i = k
    return i


# ---------------------------------------------------------------------- the tree's shape

class Shape:
    """The tree (and its roots) as branches that appear and grow as g (0..1 of its life) goes on."""

    def __init__(self, kind, seed):
        self.kind = kind
        rng = random.Random(seed)
        self.branches = []                        # [parent, t on parent, angle (relative), length, start g, depth]
        self.leaves = []                          # [branch, t, side angle, start g]
        self.flowers = []                         # [branch, t, start g]
        self.roots = []
        def grow(parent, t, ang, length, start, depth, into, leafy):
            i = len(into); into.append([parent, t, ang, length, start, depth])
            if leafy and depth >= 2:
                for k in range(5 if depth >= 3 else 3):
                    self.leaves.append([i, rng.uniform(0.35, 1.0), rng.choice((-1, 1)) * rng.uniform(0.5, 1.1), start + rng.uniform(0.03, 0.08)])
                if depth >= 3 and rng.random() < 0.8:
                    self.flowers.append([i, rng.uniform(0.6, 1.0), 0.0])
            if depth >= (5 if leafy else 4): return
            n = 2 if depth == 0 else rng.choice((2, 3, 3))
            for k in range(n):
                tt = rng.uniform(0.55, 0.95) if depth else rng.uniform(0.5, 0.75) + k * 0.1
                spread = (rng.uniform(0.45, 0.95) if leafy else rng.uniform(0.5, 1.1)) * (1 if k % 2 else -1)
                grow(i, min(1.0, tt), spread + rng.uniform(-0.12, 0.12), length * rng.uniform(0.68, 0.82),
                     start + (0.08 if leafy else 0.05) + rng.uniform(0, 0.05) + depth * 0.035, depth + 1, into, leafy)
        # the trunk: from the seed up; its first branches start when it's a sapling
        grow(None, 0, 0.0, 100, 0.07, 0, self.branches, True)
        grow(None, 0, 0.0, 40, 0.03, 0, self.roots, False)
        self.leaves.sort(key=lambda l: l[3])
        # (sized to fill the space when grown: the tree up to below the card, the roots down to the bottom)
        self.fit, self.root_fit = 1.0, 1.0
        self.fit = self.fit_to(self.geometry(1.0), up=SEED_Y - 118, wide=360)
        self.root_fit = self.fit_to(self.geometry(1.0, roots=True), up=H - 8 - SEED_Y, wide=520)

    @staticmethod
    def fit_to(geo, up, wide):
        xs = [v for b in geo if b for v in (b[0], b[2])]; ys = [v for b in geo if b for v in (b[1], b[3])]
        h = max(abs(y - SEED_Y) for y in ys) + 12; w = max(xs) - min(xs) + 24
        return min(up / h, wide / w)

    def geometry(self, g, roots=False):
        """Every branch as (x0, y0, x1, y1, width, depth) at g, and a function: a point t along branch i."""
        into = self.roots if roots else self.branches
        size = 0.25 + 0.75 * smooth((g - 0.1) / 0.6) if not roots else 0.35 + 0.65 * smooth(g / 0.6)
        ends = []
        for i, (parent, t, ang, length, start, depth) in enumerate(into):
            grown = smooth((g - start) / (0.12 + 0.06 * depth)) if g > start else 0.0
            if parent is None:
                x0, y0, base = TX, SEED_Y if not roots else SEED_Y + 4, (-math.pi / 2 if not roots else math.pi / 2)
            else:
                px0, py0, px1, py1, _, _, pang = ends[parent]
                x0, y0 = lerp(px0, px1, t), lerp(py0, py1, t)
                base = pang
            a = base + ang
            if roots: a = a * 0.85 + (math.pi / 2) * 0.15           # (roots go down, mostly)
            else:
                if depth: a = a * 0.9 + (-math.pi / 2) * 0.1        # (branches up, mostly)
            L = length * size * grown * (self.root_fit if roots else self.fit)
            x1, y1 = x0 + math.cos(a) * L, y0 + math.sin(a) * L
            ends.append((x0, y0, x1, y1, grown, depth, a))
        out = []
        for i, (x0, y0, x1, y1, grown, depth, a) in enumerate(ends):
            if grown <= 0: out.append(None); continue
            w = (14 if not roots else 6) * size * (0.62 ** depth) * (0.4 + 0.6 * grown) + (0.8 if roots else 1.0)
            out.append((x0, y0, x1, y1, w, depth, a))
        return out


# ---------------------------------------------------------------------- the app

class App:
    def __init__(self):
        self.conf = appkit.read_conf(CONF)
        self.clock = appkit.Clock()
        self.rng = random.Random(int(os.environ["APP_SEED"])) if os.environ.get("APP_SEED") else random.Random()
        appkit.stop_splash()
        self.fx = appkit.KFx(HERE, "treefx", "TREE")
        self.touch = appkit.open_touch(DEVICE_CONF, "tree")
        self.presses = appkit.Presses(self.touch, self.clock)
        self.backlight = appkit.Backlight(DEVICE_CONF)
        self.load()
        self.scene_day, self.scene_night = self.scene(False), self.scene(True)
        self.clouds = []
        for i in range(3):
            img = self.cloud_picture(self.rng.uniform(90, 150)); self.fx.sprite(i, img)
            self.clouds.append([self.rng.uniform(-100, W), self.rng.uniform(CLOUD_Y0, CLOUD_Y1), self.rng.uniform(4, 9), img.width])
        self.fx.sprite(10, self.cloud_picture(170, grey=True)); self.fx.sprite(11, self.cloud_picture(140, grey=True))
        self.worm = [self.rng.uniform(100, 700), self.rng.uniform(380, 450), 0.0, 1]
        self.bees = [[TX + self.rng.uniform(-80, 80), 180 + self.rng.uniform(-40, 40), self.rng.uniform(0, 6)] for _ in range(3)]
        self.rain_at, self.rain_end = self.clock.now() + self.rng.uniform(600, 1800), 0.0
        self.drops = []
        self.falling = []                       # [x, y, vy, rgb, r, ground y]
        self.fallen = []
        self.light_k = None; self.plant = None; self.plant_g = -1; self.plant_at = -1e9; self.plant_stage = -1
        self.shown = None; self.hold_shown = -1
        self.fact_i, self.fact_at = self.rng.randrange(len(FACTS)), self.clock.now()
        self.event, self.event_at = None, -1e9
        self.update_plant(force=True)

    # -- keeping it

    def load(self):
        try: s = json.load(open(SAVE))
        except (OSError, ValueError): s = None
        if not s or s.get("kind") not in KINDS:
            s = {"kind": "apple", "planted": self.clock.wall(), "seed": self.rng.randrange(1 << 30), "trees": 0}
        if SIM and os.environ.get("TREE_AGE"):
            s["planted"] = self.clock.wall() - float(os.environ["TREE_AGE"]) * self.cycle_secs()
        self.state = s
        self.shape = Shape(s["kind"], s["seed"])
        self.save()

    def save(self):
        if SIM: return
        try:
            tmp = SAVE + ".new"
            with open(tmp, "w") as fh: json.dump(self.state, fh)
            os.replace(tmp, SAVE)
        except OSError: pass

    def cycle_secs(self): return DAYS.get(self.conf.get("DAYS", "fortnight"), 14) * 86400

    def g(self): return (self.clock.wall() - self.state["planted"]) / self.cycle_secs()

    def next_tree(self):
        k = ORDER[(ORDER.index(self.state["kind"]) + 1) % len(ORDER)]
        self.state = {"kind": k, "planted": self.clock.wall(), "seed": self.rng.randrange(1 << 30), "trees": self.state.get("trees", 0) + 1}
        self.shape = Shape(k, self.state["seed"]); self.save()
        self.fallen = []; self.falling = []
        self.event, self.event_at = ("A new seed", "A seed from the last tree's fruit is in the soil. This time it's %s." % ("an " if k == "oak" else "a ") + KINDS[k][0].lower()), self.clock.now()
        self.update_plant(force=True)

    # -- pictures

    def scene(self, night):
        """Sky and soil, without the plant."""
        img = Image.new("RGB", (W, H)); d = ImageDraw.Draw(img)
        top, low = ((110, 180, 236), (200, 230, 246)) if not night else ((8, 14, 36), (30, 44, 80))
        for y in range(0, GROUND, 3): d.rectangle((0, y, W, y + 3), fill=mix(top, low, y / GROUND))
        rng = random.Random(5)
        if night:
            for _ in range(90):
                x, y = rng.uniform(0, W), rng.uniform(0, GROUND - 40); r = rng.uniform(0.5, 1.3)
                d.ellipse((x - r, y - r, x + r, y + r), fill=(220, 224, 246))
        hill = (130, 190, 110) if not night else (24, 42, 46)
        d.polygon([(x, GROUND - 26 - 18 * math.sin(x / 120.0 + 1) - 8 * math.sin(x / 41.0)) for x in range(0, W + 10, 10)] + [(W, GROUND), (0, GROUND)], fill=hill)
        grass = (96, 168, 72) if not night else (22, 44, 32)
        d.rectangle((0, GROUND - 6, W, GROUND + 4), fill=grass)
        for x in range(0, W, 3):
            h = 6 + 5 * ((x * 37) % 7) / 6
            d.line((x, GROUND + 2, x + ((x * 13) % 5) - 2, GROUND - h), fill=mix(grass, (40, 100, 40) if not night else (10, 24, 18), ((x * 7) % 5) / 8))
        soil = [(132, 94, 62), (116, 80, 52), (98, 68, 46), (84, 58, 40)]
        if night: soil = [mix(c, (10, 12, 22), 0.55) for c in soil]
        for i, c in enumerate(soil):
            y0 = GROUND + 4 + i * 44
            d.polygon([(x, y0 + 6 * math.sin(x / 60.0 + i * 2)) for x in range(0, W + 10, 10)] + [(W, H), (0, H)], fill=c)
        for _ in range(260):
            x, y = rng.uniform(0, W), rng.uniform(GROUND + 10, H); r = rng.uniform(1, 4.5)
            c = mix(soil[min(3, int((y - GROUND) / 45))], (200, 190, 170) if rng.random() < 0.5 else (40, 30, 20), rng.uniform(0.2, 0.5))
            d.ellipse((x - r, y - r * 0.7, x + r, y + r * 0.7), fill=c)
        return img

    def cloud_picture(self, w, grey=False):
        h = int(w * 0.5); S = 2
        img = Image.new("RGBA", (int(w) * S, h * S), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
        col = (250, 252, 255, 255) if not grey else (150, 156, 170, 255)
        for k in range(5):
            cx = (0.2 + k * 0.15) * w; r = w * (0.2 - abs(k - 2) * 0.03)
            cy = h * 0.62 - (r * 0.5 if 0 < k < 4 else 0)
            d.ellipse(((cx - r) * S, (cy - r * 0.8) * S, (cx + r) * S, (cy + r * 0.8) * S), fill=col)
        d.rectangle((0.2 * w * S, h * 0.62 * S, 0.8 * w * S, h * 0.85 * S), fill=col)
        return img.resize((int(w), h), Image.LANCZOS)

    def plant_picture(self, g):
        """The plant at g: an RGBA layer (stem, branches, leaves, flowers, fruit, roots, the seed)."""
        name, seed_c, seed_r, leaf_c, (lw, lh), bloom_c, fruit_c, fruit_r, bark = KINDS[self.state["kind"]]
        lw, lh = lw * 1.35, lh * 1.35
        S = 2
        img = Image.new("RGBA", (W * S, H * S), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
        rng = random.Random(self.state["seed"])
        def P(x, y): return (x * S, y * S)
        # roots (behind the soil line: underground only)
        root_c = (236, 222, 196)
        for b in self.shape.geometry(g, roots=True):
            if b: d.line(P(b[0], b[1]) + P(b[2], b[3]), fill=root_c, width=max(1, int(b[4] * S)))
        # the seed: whole, then split, then a husk, then gone
        if g < 0.3:
            k = clamp(g / 0.03); r = seed_r * 1.5 * (1 + 0.35 * k)
            c = mix(seed_c, (70, 50, 40), clamp((g - 0.1) / 0.2) * 0.6)
            d.ellipse(P(TX - r * 1.3, SEED_Y - r) + P(TX + r * 1.3, SEED_Y + r), fill=c)
            if g > 0.02: d.line(P(TX - r * 0.8, SEED_Y - r * 0.2) + P(TX + r * 0.9, SEED_Y + r * 0.1), fill=(60, 40, 30), width=S)
        geo = self.shape.geometry(g)
        # the stem and branches (a hook while it's coming up through the soil)
        for b in geo:
            if not b: continue
            x0, y0, x1, y1, w, depth, a = b
            col = mix((120, 180, 90), bark, clamp((g - 0.2) / 0.25)) if depth == 0 else mix((110, 170, 90), bark, clamp((g - 0.35) / 0.25))
            d.line(P(x0, y0) + P(x1, y1), fill=col, width=max(1, int(w * S)))
            r = w / 2; d.ellipse(P(x1 - r, y1 - r) + P(x1 + r, y1 + r), fill=col)
        trunk = geo[0]
        # seed leaves, on top of the first shoot, while it's young
        if trunk and 0.08 < g < 0.4:
            x, y = trunk[2], trunk[3]; k = smooth((g - 0.08) / 0.04) * (1 - smooth((g - 0.3) / 0.1))
            for s in (-1, 1):
                d.ellipse(P(x + s * 13 * k - 10 * k, y - 6 * k) + P(x + s * 13 * k + 10 * k, y + 5 * k), fill=(140, 200, 100))
        # leaves; then blossom; then fruit
        leaf_dark = mix(leaf_c, (30, 70, 30), 0.35)
        bloom = smooth((g - 0.66) / 0.04) * (1 - smooth((g - 0.78) / 0.04))
        fruit = smooth((g - 0.76) / 0.04)
        ripe = smooth((g - 0.8) / 0.12)
        fall = clamp((g - 0.93) / 0.06)
        for i, (bi, t, side, start) in enumerate(self.shape.leaves):
            b = geo[bi] if bi < len(geo) else None
            if not b or g < start: continue
            x0, y0, x1, y1, w, depth, a = b
            x, y = lerp(x0, x1, t), lerp(y0, y1, t)
            k = smooth((g - start) / 0.06)
            la = a + side
            cx, cy = x + math.cos(la) * lw * 0.9 * k, y + math.sin(la) * lw * 0.9 * k
            pts = []
            for j in range(10):
                u = j / 9 * 2 - 1; ang = la
                px, py = cx + math.cos(ang) * u * lw * k, cy + math.sin(ang) * u * lw * k
                v = math.sqrt(max(0, 1 - u * u)) * lh * k * 0.5
                pts.append(P(px - math.sin(ang) * v, py + math.cos(ang) * v))
            for j in range(9, -1, -1):
                u = j / 9 * 2 - 1; ang = la
                px, py = cx + math.cos(ang) * u * lw * k, cy + math.sin(ang) * u * lw * k
                v = math.sqrt(max(0, 1 - u * u)) * lh * k * 0.5
                pts.append(P(px + math.sin(ang) * v, py - math.cos(ang) * v))
            d.polygon(pts, fill=leaf_c if i % 3 else leaf_dark)
        for fi, (bi, t, _) in enumerate(self.shape.flowers):
            b = geo[bi] if bi < len(geo) else None
            if not b: continue
            x0, y0, x1, y1, w, depth, a = b
            x, y = lerp(x0, x1, t), lerp(y0, y1, t)
            if bloom > 0.02:
                r = 5 * bloom
                for j in range(5):
                    pa = j * 2 * math.pi / 5; px, py = x + math.cos(pa) * r, y + math.sin(pa) * r
                    d.ellipse(P(px - r * 0.75, py - r * 0.75) + P(px + r * 0.75, py + r * 0.75), fill=bloom_c)
                d.ellipse(P(x - 1.8, y - 1.8) + P(x + 1.8, y + 1.8), fill=(240, 200, 60))
            if fruit > 0.02 and fall < 0.98 and fi % 2 == 0 and rng.random() > fall:
                r = fruit_r * (0.35 + 0.65 * fruit)
                c = mix((150, 190, 70), fruit_c, ripe)
                if self.state["kind"] == "oak":
                    d.ellipse(P(x - r * 0.7, y - r * 0.2) + P(x + r * 0.7, y + r * 1.3), fill=c)
                    d.ellipse(P(x - r * 0.8, y - r * 0.4) + P(x + r * 0.8, y + r * 0.3), fill=(110, 84, 50))
                else:
                    d.line(P(x, y - r) + P(x + 1, y - r - 4), fill=(90, 70, 40), width=S)
                    d.ellipse(P(x - r, y - r) + P(x + r, y + r), fill=c)
                    d.ellipse(P(x - r * 0.5, y - r * 0.6) + P(x - r * 0.1, y - r * 0.2), fill=mix(c, (255, 255, 255), 0.4))
        return img.resize((W, H), Image.LANCZOS)

    def update_plant(self, force=False):
        g = self.g()
        if g >= 1.0 and not SIM: self.next_tree(); return
        st = stage_at(g)
        if not force and st == self.plant_stage and self.clock.now() - self.plant_at < REDRAW_SECS: return
        if st != self.plant_stage and self.plant_stage >= 0:
            self.event, self.event_at = (STAGES[st][1], STAGES[st][2]), self.clock.now()
        self.plant_stage, self.plant_g, self.plant_at = st, g, self.clock.now()
        self.plant = self.plant_picture(g)
        self.compose(force=True)

    def compose(self, force=False):
        k = round(appkit.daylight(self.clock.wall()) * 20) / 20
        if not force and k == self.light_k: return
        self.light_k = k
        bg = Image.blend(self.scene_night, self.scene_day, k)
        plant = self.plant
        if k < 1:
            a = plant.getchannel("A")
            plant = ImageEnhance.Brightness(plant.convert("RGB")).enhance(0.35 + 0.65 * k).convert("RGBA"); plant.putalpha(a)
        bg.paste(plant, (0, 0), plant)
        self.bg = bg
        self.fx.light(0.35 + 0.65 * k, night=(12, 20, 44))
        self.fx.blit(bg, 0, 0)
        self.shown = None

    # -- the top: time, day, the stages; the card

    def draw_top(self):
        lt = time.localtime(self.clock.wall()); now = self.clock.now(); g = self.g()
        if self.event and now - self.event_at > 20: self.event = None
        if not self.event and now - self.fact_at > FACT_SECS: self.fact_i += 1; self.fact_at = now
        day = int((self.clock.wall() - self.state["planted"]) // 86400) + 1
        total = DAYS.get(self.conf.get("DAYS", "fortnight"), 14)
        key = (lt.tm_hour, lt.tm_min, day, self.plant_stage, self.event, self.fact_i, self.light_k)
        if key == self.shown: return
        self.shown = key
        dark = self.light_k < 0.5
        img = self.bg.crop(HEAD); d = ImageDraw.Draw(img, "RGBA")
        ink, sub = ((20, 36, 60), (40, 60, 80)) if not dark else ((230, 236, 250), (180, 190, 220))
        d.text((6, -6), "%d:%02d %s" % (lt.tm_hour % 12 or 12, lt.tm_min, "PM" if lt.tm_hour >= 12 else "AM"), font=font(54, True), fill=ink)
        d.text((9, 60), "%s  ·  day %d of %d" % (KINDS[self.state["kind"]][0], min(day, total), total), font=font(13, True), fill=sub)
        x = 9; cur = STAGES[self.plant_stage][1] if self.plant_stage < len(RIBBON) else "Fruit"
        if cur == "Seeds": cur = "Fruit"
        for i, name in enumerate(RIBBON):
            on = name == cur
            f = font(11, on); w = d.textlength(name, font=f)
            if on: d.rounded_rectangle((x - 4, 82, x + w + 4, 98), radius=8, fill=(250, 214, 90, 255))
            d.text((x, 84), name, font=f, fill=(30, 26, 10) if on else sub)
            x += w + 9
            if i < len(RIBBON) - 1: d.text((x - 6, 84), "›", font=font(11), fill=sub); x += 4
        self.head_img = img
        self.fx.blit(img, HEAD[0], HEAD[1])
        img = self.bg.crop(CARD); d = ImageDraw.Draw(img, "RGBA")
        if self.event: head, body = self.event
        elif self.facts_on() and (now // 20) % 2: head, body = "TREE FACT", FACTS[self.fact_i % len(FACTS)]
        else: head, body = STAGES[self.plant_stage][1], STAGES[self.plant_stage][2]
        w, h = img.size
        lines = wrap(d, body, font(13), w - 24)[:5]
        d.rounded_rectangle((0, 0, w - 1, 30 + 17 * len(lines)), radius=10, fill=(20, 40, 24, 200))
        d.text((12, 7), head.upper(), font=font(13, True), fill=(250, 214, 90))
        for i, l in enumerate(lines): d.text((12, 26 + i * 17), l, font=font(13), fill=(240, 248, 240))
        self.fx.blit(img, CARD[0], CARD[1])

    def facts_on(self): return self.conf.get("FACTS", "1") != "0"

    def draw_hold(self, k):
        fill = int(round((HOLD_BAR[2] - HOLD_BAR[0]) * k)) if k > 0 else -1
        if fill == self.hold_shown: return
        self.hold_shown = fill
        box = (HOLD_BAR[0] - HEAD[0], HOLD_BAR[1] - HEAD[1], HOLD_BAR[2] - HEAD[0], HOLD_BAR[3] - HEAD[1])
        self.fx.blit(appkit.hold_bar(self.head_img, box, k), HOLD_BAR[0], HOLD_BAR[1])

    # -- what moves

    def step(self, dt):
        now = self.clock.now(); g = self.g()
        self.update_plant(); self.compose(); self.draw_top()
        for c in self.clouds:
            c[0] += c[2] * dt
            if c[0] > W + 10: c[0] = -c[3] - self.rng.uniform(0, 200); c[1] = self.rng.uniform(CLOUD_Y0, CLOUD_Y1)
        raining = now < self.rain_end
        if now >= self.rain_at:
            self.rain_end = now + self.rng.uniform(60, 150); self.rain_at = self.rain_end + self.rng.uniform(1800, 4800)
            self.event, self.event_at = ("Rain!", "The roots drink the rain soaking into the soil, and carry it all the way up to the leaves."), now
        if raining:
            for _ in range(int(dt * 90)):
                self.drops.append([self.rng.uniform(170, 660), self.rng.uniform(168, 190), self.rng.uniform(320, 420)])
        for dr in self.drops: dr[1] += dr[2] * dt
        self.drops = [dr for dr in self.drops if dr[1] < GROUND + 2]
        w = self.worm
        w[2] += dt * 0.8
        w[0] += w[3] * dt * 4
        if w[0] < 40 or w[0] > W - 40 or self.rng.random() < dt / 60: w[3] = -w[3]
        w[1] = max(360, min(460, w[1] + math.sin(w[2] * 0.3) * dt * 2))
        bloom = 0.67 < g < 0.79
        for b in self.bees:
            b[2] += dt
            if bloom and self.light_k > 0.5:
                b[0] += math.cos(b[2] * 1.3) * dt * 60 + math.sin(b[2] * 5.1) * dt * 30
                b[1] += math.sin(b[2] * 1.7) * dt * 40 + math.cos(b[2] * 4.3) * dt * 25
                b[0] = max(TX - 170, min(TX + 170, b[0])); b[1] = max(110, min(250, b[1]))
        # (ripe fruit falling, near the end)
        if 0.93 < g < 1.0 and self.rng.random() < dt / 90 and len(self.fallen) < 12:
            k = KINDS[self.state["kind"]]
            x = TX + self.rng.uniform(-120, 120)
            self.falling.append([x, self.rng.uniform(140, 220), 0.0, k[6], k[7], GROUND + self.rng.uniform(-2, 6)])
        for f in self.falling:
            f[2] += 400 * dt; f[1] += f[2] * dt
            if f[1] >= f[5]: f[1] = f[5]; self.fallen.append(f)
        self.falling = [f for f in self.falling if f[1] < f[5]]
        self.draw(raining, bloom)

    def draw(self, raining, bloom):
        fx = self.fx; now = self.clock.now()
        fx.clear()
        # the sun or the moon, crossing the sky with the time of day
        lt = time.localtime(self.clock.wall()); h = lt.tm_hour + lt.tm_min / 60
        fx.group()
        if 6 <= h <= 20:
            k = (h - 6) / 14; x = 60 + k * (W - 120); y = 250 - math.sin(k * math.pi) * 105
            fx.shade(512); fx.alpha(70); fx.dot(x, y, 34, (255, 236, 150)); fx.alpha(256); fx.dot(x, y, 22, (255, 220, 90)); fx.shade(256)
        else:
            k = ((h - 20) % 24) / 10; x = 60 + k * (W - 120); y = 250 - math.sin(clamp(k) * math.pi) * 105
            fx.shade(512); fx.dot(x, y, 16, (240, 238, 220)); fx.shade(256)
        for i, c in enumerate(self.clouds):
            fx.group(); fx.spr(i, c[0], c[1])
        if raining:
            fx.group(); fx.spr(10, 160, 132); fx.group(); fx.spr(11, 470, 140)
            fx.group()
            for dr in self.drops: fx.line(dr[0], dr[1], dr[0] - 1.5, dr[1] + 9, 1.5, (150, 190, 236))
        if bloom and self.light_k > 0.5:
            for b in self.bees:
                fx.group()
                wing = 2.6 + 1.2 * math.sin(now * 40)
                fx.ell(b[0] - 1, b[1] - 3.5, 2.6, wing, (236, 244, 250))
                fx.ell(b[0], b[1], 4.6, 3.2, (240, 190, 40)); fx.line(b[0] - 0.5, b[1] - 3, b[0] - 0.5, b[1] + 3, 1.6, (40, 30, 20)); fx.dot(b[0] + 4, b[1], 1.8, (40, 30, 20))
        for f in self.falling + self.fallen:
            fx.group(); fx.dot(f[0], f[1], f[4], f[3]); fx.dot(f[0] - f[4] * 0.3, f[1] - f[4] * 0.3, f[4] * 0.3, mix(f[3], (255, 255, 255), 0.4))
        w = self.worm
        fx.group()
        for i in range(9):
            x = w[0] - w[3] * i * 4.2; y = w[1] + math.sin(w[2] * 3 - i * 0.7) * 2.2
            fx.dot(x, y, 3.6 - i * 0.12, (214, 130, 130) if i != 2 else (230, 150, 150))
        fx.frame()

    # -- settings, running

    def settings(self):
        def days_tap():
            order = list(DAYS); cur = self.conf.get("DAYS", "fortnight"); g = self.g()
            v = order[(order.index(cur) + 1) % len(order)] if cur in order else "fortnight"
            self.conf["DAYS"] = v; appkit.write_conf_value(CONF, "DAYS", v)
            self.state["planted"] = self.clock.wall() - g * self.cycle_secs(); self.save()      # (the tree stays as grown)
        def facts_tap():
            v = "0" if self.facts_on() else "1"; self.conf["FACTS"] = v; appkit.write_conf_value(CONF, "FACTS", v)
        def new_tap():
            self.state["kind"] = ORDER[(ORDER.index(self.state["kind"]) - 1) % len(ORDER)]; self.next_tree()
        appkit.settings_loop(self.fx.page, self.touch, self.clock,
                             [("days", lambda: "A tree takes: %s" % DAYS_LABELS[self.conf.get("DAYS", "fortnight") if self.conf.get("DAYS") in DAYS else "fortnight"], days_tap),
                              ("facts", lambda: "Tree facts: %s" % ("On" if self.facts_on() else "Off"), facts_tap),
                              ("new", lambda: "Plant a new seed…", new_tap)],
                             PICKER, DEVICE, LEAF_GREEN, LEAF_TEXT)
        self.update_plant(force=True)
        self.fx.blit(self.bg, 0, 0, to_screen=True); self.fx.forget(); self.shown = None

    def run(self):
        appkit.hands_off_loop(self.clock, self.presses, self.backlight, FPS, self.step, self.settings, self.draw_hold)


def main():
    import signal
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(0))
    App().run()


if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: sys.exit(0)
