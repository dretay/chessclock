"""Butterfly garden: a garden where butterflies live their lives, to watch.

Butterflies lay eggs on the milkweed's leaves; each egg hatches into a caterpillar that eats and grows,
hangs up as a chrysalis, and comes out a butterfly that dries its wings and flies off to the flowers
(then, one day, away). Six kinds: monarchs, swallowtails, painted ladies, cabbage whites, red admirals
and little blues. Wild ones visit when the garden is quiet, so there's always something about. At night
the butterflies roost and fireflies come out. The garden is kept (APP_DATA/garden.json), so it carries
on where it was.

It's hands off: taps do nothing. Press and hold two seconds for Settings (how fast life goes, facts;
Device settings, Apps).

On a desktop (tools/snap.py):
  BUTTERFLY_FB    the screen: /dev/fb0, or a plain file (800x480 XRGB)
  BUTTERFLY_LIB   fx/libbutterflyfx.so (.dylib on a Mac)
  BUTTERFLY_X     (with APP_SIM) life this many times faster, to see it through
  and appkit's APP_FONTS, APP_SIM, APP_NOW, APP_SEED
"""
import json, math, os, random, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import appkit                                                   # noqa: E402
from appkit import W, H, SIM, font, wrap                        # noqa: E402
SYSTEM, DATA, PICKER, DEVICE = appkit.paths(HERE)

from PIL import Image, ImageDraw, ImageFilter                    # noqa: E402

CONF = os.path.join(DATA, "butterfly.conf")
SAVE = os.path.join(DATA, "garden.json")
DEVICE_CONF = os.path.join(os.path.dirname(os.path.abspath(DATA)), "device.conf")

FPS = 20
GROUND = 400
CARD = (450, 10, 790, 112)
HEAD = (10, 6, 446, 92)
HOLD_BAR = (18, 86, 178, 89)
GREEN, GREEN_TEXT = (120, 200, 110), (14, 30, 12)
EVENT_SECS, FACT_SECS = 16, 30

# how long each stage lasts, "normal" speed (seconds while the app runs); Settings' speed divides them
STAGE = {"egg": 2 * 3600, "cat": 10 * 3600, "chrys": 8 * 3600, "adult": 20 * 3600}
SPEEDS = {"quick": 8.0, "normal": 1.0, "slow": 0.3}
SPEED_LABELS = {"quick": "Quick (a few hours)", "normal": "Normal (a day or two)", "slow": "Slow (about a week)"}
MAX_ADULTS, MAX_YOUNG = 12, 12
DRY_SECS = 150                                   # (a new butterfly drying its wings)
SCALE = 1.7                                      # (the sizes below, for the screen: big enough to see from across a room)

# kind: name, wing, edge, spot, size (px), caterpillar stripes, chrysalis colour, fact
KINDS = {
    "monarch": ("Monarch", (236, 122, 24), (34, 22, 16), (250, 250, 240), 19, [(250, 250, 235), (30, 26, 24), (250, 210, 40), (30, 26, 24)], (110, 190, 120),
                "Monarchs fly up to 4,000 km south to Mexico for the winter, to the same forests their great-grandparents went to."),
    "swallowtail": ("Swallowtail", (250, 214, 64), (30, 26, 24), (90, 130, 230), 21, [(120, 190, 80), (30, 30, 30), (120, 190, 80), (250, 180, 40)], (150, 140, 90),
                    "Swallowtails are named for the long tails on their back wings, like a swallow's."),
    "painted": ("Painted lady", (238, 148, 88), (40, 28, 24), (250, 250, 245), 16, [(60, 50, 50), (210, 190, 140)], (170, 150, 120),
                "Painted ladies live on every continent except Antarctica: the most travelled butterfly in the world."),
    "white": ("Cabbage white", (246, 246, 236), (120, 120, 120), (40, 40, 40), 15, [(140, 200, 90), (230, 210, 80)], (170, 200, 140),
              "Cabbage whites are one of the first butterflies out in spring, and one of the commonest."),
    "admiral": ("Red admiral", (48, 36, 36), (24, 18, 18), (250, 250, 250), 17, [(50, 40, 40), (220, 200, 120)], (140, 120, 100),
                "Red admirals are fast fliers, and they like rotten fruit even more than flowers."),
    "blue": ("Common blue", (120, 160, 236), (250, 250, 250), (60, 80, 160), 12, [(130, 190, 100), (100, 160, 80)], (150, 190, 130),
             "Little blue butterflies have a deal with ants: the ants guard their caterpillars, and get a sweet drink from them."),
}
ADMIRAL_BAND = (220, 60, 40)
FACTS = [
    "A butterfly tastes with its feet. When it lands on a leaf it can tell if it's the right plant for its eggs.",
    "A caterpillar grows so fast it splits its skin and wriggles out of it four or five times.",
    "Inside the chrysalis the caterpillar turns almost to soup, then builds itself again as a butterfly.",
    "Butterflies drink through a long tongue that stays curled up like a garden hose when they're not using it.",
    "Butterflies can't fly when they're cold: they sit in the sun with their wings open to warm up.",
    "Butterfly wings are covered in thousands of tiny scales, like the tiles on a roof. That's where the colours are.",
    "A butterfly's eyes are made of thousands of tiny eyes. They can see colours we can't.",
    "Monarch caterpillars eat only milkweed. It makes them taste nasty, so birds leave them alone.",
    "Fireflies make their light with a chemical in their tails. They flash to find each other in the dark.",
    "A caterpillar has twelve eyes, but it can only tell light from dark with them.",
    "Some butterflies live only a week or two; monarchs that fly south can live eight months.",
    "Moths and butterflies are cousins. Most moths fly at night; most butterflies fly by day.",
]


def lerp(a, b, k): return a + (b - a) * k
def mix(c, d, k): return tuple(int(lerp(c[i], d[i], k)) for i in range(3))


# ---------------------------------------------------------------------- the garden's picture

class Garden:
    """The plants (where leaves and flowers are) and the pictures of the garden by day and by night."""

    def __init__(self, seed=7):
        rng = random.Random(seed)
        self.leaves = []                         # (x, y: base on the stem, angle (radians, base to tip), length, width)
        self.flowers = []                        # (x, y: where a butterfly sits, colour)
        self.plants = []
        for px in (150, 425, 690):
            top = rng.uniform(170, 200); lean = rng.uniform(-14, 14)
            self.plants.append((px, top, lean))
            n = 7
            for i in range(n):
                k = (i + 1) / (n + 1); x = px + lean * (1 - k) * 0 + lean * k; y = GROUND - (GROUND - top) * k
                for side in (-1, 1):
                    a = (-math.pi / 2 + side * (0.95 - 0.35 * k)) + rng.uniform(-0.1, 0.1)
                    self.leaves.append((x, y, a, rng.uniform(40, 52) * (1 - 0.3 * k), rng.uniform(15, 19) * (1 - 0.25 * k)))
        kinds = [("cone", (232, 110, 160)), ("zinnia", (250, 120, 50)), ("daisy", (250, 250, 245)), ("zinnia", (230, 60, 70)),
                 ("cone", (190, 110, 220)), ("daisy", (250, 220, 70)), ("zinnia", (250, 170, 40)), ("cone", (240, 140, 170))]
        xs = [55, 255, 300, 345, 535, 580, 790 - 30, 620]
        for i, x in enumerate(xs):
            kind, col = kinds[i % len(kinds)]
            y = rng.uniform(230, 330)
            self.flowers.append((x + rng.uniform(-10, 10), y, col, kind))
        self.flowers.sort(key=lambda f: f[0])
        self.day = self.picture(night=False, seed=seed)
        self.night = self.picture(night=True, seed=seed)

    def picture(self, night, seed):
        rng = random.Random(seed + 1)
        S = 2                                            # (drawn twice the size, then shrunk: smooth edges)
        img = Image.new("RGB", (W * S, H * S)); d = ImageDraw.Draw(img)
        top, low = ((120, 186, 236), (214, 236, 248)) if not night else ((8, 14, 34), (26, 40, 72))
        for y in range(0, H * S, 4):
            d.rectangle((0, y, W * S, y + 4), fill=mix(top, low, y / (H * S)))
        if night:
            for _ in range(140):
                x, y = rng.uniform(0, W * S), rng.uniform(0, 300 * S); r = rng.uniform(0.8, 2.2)
                d.ellipse((x - r, y - r, x + r, y + r), fill=(230, 230, 250))
            d.ellipse((370 * S, 96 * S, 410 * S, 136 * S), fill=(246, 242, 220))
            d.ellipse((382 * S, 92 * S, 422 * S, 132 * S), fill=mix(top, low, 0.24))
        else:
            for cx, cy, w in ((120, 120, 90), (360, 80, 70), (640, 140, 110)):
                for k in range(5):
                    ox, oy, r = (k - 2) * w * 0.3, (abs(k - 2) * 9), w * (0.45 - abs(k - 2) * 0.08)
                    d.ellipse(((cx + ox - r) * S, (cy + oy - r * 0.7) * S, (cx + ox + r) * S, (cy + oy + r * 0.7) * S), fill=(250, 252, 255))
        hill = (150, 196, 120) if not night else (28, 44, 50)
        pts = [(x * S, (330 + 26 * math.sin(x / 140.0) + 14 * math.sin(x / 47.0 + 2)) * S) for x in range(0, W + 10, 10)] + [(W * S, H * S), (0, H * S)]
        d.polygon(pts, fill=hill)
        # the fence
        wood = (196, 160, 116) if not night else (54, 52, 60)
        d.rectangle((0, 316 * S, W * S, 324 * S), fill=wood); d.rectangle((0, 350 * S, W * S, 358 * S), fill=wood)
        for x in range(10, W, 46):
            d.polygon([(x * S, 380 * S), (x * S, 300 * S), ((x + 9) * S, 290 * S), ((x + 18) * S, 300 * S), ((x + 18) * S, 380 * S)], fill=mix(wood, (255, 255, 255), 0.12))
        grass = (96, 164, 72) if not night else (22, 42, 34)
        d.rectangle((0, GROUND * S, W * S, H * S), fill=grass)
        for _ in range(900):
            x = rng.uniform(0, W); y = rng.uniform(GROUND - 6, H); h = rng.uniform(6, 16)
            c = mix(grass, (40, 90, 30) if not night else (10, 22, 18), rng.uniform(0, 0.6))
            d.line((x * S, y * S, (x + rng.uniform(-4, 4)) * S, (y - h) * S), fill=c, width=S)
        # flowers (stems, leaves, heads)
        stem = (70, 140, 60) if not night else (24, 50, 36)
        for x, y, col, kind in self.flowers:
            col = col if not night else mix(col, (20, 30, 60), 0.72)
            d.line((x * S, (GROUND + 8) * S, x * S, y * S), fill=stem, width=3 * S)
            for ly in (y + 40, y + 80):
                if ly < GROUND: d.ellipse(((x - 16) * S, (ly - 4) * S, x * S, (ly + 4) * S), fill=stem); d.ellipse((x * S, (ly + 8) * S, (x + 16) * S, (ly + 16) * S), fill=stem)
            n, r = (14, 17) if kind == "daisy" else (12, 18) if kind == "cone" else (16, 15)
            for i in range(n):
                a = i * 2 * math.pi / n
                ex, ey = x + math.cos(a) * r * 0.6, y + math.sin(a) * r * 0.45
                d.ellipse(((ex - r * 0.45) * S, (ey - r * 0.22) * S, (ex + r * 0.45) * S, (ey + r * 0.22) * S), fill=mix(col, (0, 0, 0), 0.12 * (i % 2)))
            centre = {"daisy": (240, 190, 40), "cone": (130, 70, 30), "zinnia": (200, 160, 40)}[kind]
            centre = centre if not night else mix(centre, (20, 30, 60), 0.72)
            d.ellipse(((x - 6) * S, (y - 5) * S, (x + 6) * S, (y + 5) * S), fill=centre)
        # the milkweed: stems and leaves
        leaf_c = (88, 158, 92) if not night else (24, 52, 42)
        vein = mix(leaf_c, (220, 240, 200), 0.35)
        for px, top, lean in self.plants:
            d.line((px * S, (GROUND + 8) * S, (px + lean) * S, top * S), fill=mix(leaf_c, (40, 80, 40), 0.3), width=5 * S)
            # (a cluster of pink milkweed flowers on top)
            fc = (230, 150, 180) if not night else (60, 52, 80)
            for k in range(9):
                a = k * 0.7; r = 5 + k * 1.2
                fx, fy = px + lean + math.cos(a) * r, top - 6 + math.sin(a) * r * 0.5
                d.ellipse(((fx - 4) * S, (fy - 4) * S, (fx + 4) * S, (fy + 4) * S), fill=fc)
        for x, y, a, l, w in self.leaves:
            pts = []
            for i in range(17):
                t = i / 16; u = t * l; v = math.sin(t * math.pi) * w * 0.5
                pts.append((x + u * math.cos(a) - v * math.sin(a), y + u * math.sin(a) + v * math.cos(a)))
            for i in range(16, -1, -1):
                t = i / 16; u = t * l; v = -math.sin(t * math.pi) * w * 0.5
                pts.append((x + u * math.cos(a) - v * math.sin(a), y + u * math.sin(a) + v * math.cos(a)))
            d.polygon([(px * S, py * S) for px, py in pts], fill=leaf_c)
            d.line((x * S, y * S, (x + l * math.cos(a)) * S, (y + l * math.sin(a)) * S), fill=vein, width=S)
        return img.resize((W, H), Image.LANCZOS)

    def leaf_point(self, i, t, up=0.0):
        """A point along leaf i (t 0 base .. 1 tip), up px above its middle line (negative: below)."""
        x, y, a, l, w = self.leaves[i]
        u = t * l
        # ("above": the side away from the ground)
        nx, ny = -math.sin(a), math.cos(a)
        if ny > 0: nx, ny = -nx, -ny
        return x + u * math.cos(a) + nx * up, y + u * math.sin(a) + ny * up


# ---------------------------------------------------------------------- the butterflies

class Fly:
    __slots__ = ("kind", "age", "life", "wild", "x", "y", "vx", "vy", "heading", "phase", "state", "timer", "tx", "ty",
                 "goal", "dry", "seed", "eggs")

    def __init__(self, kind, x, y, wild=False, life=None, age=0.0):
        self.kind, self.age, self.wild = kind, age, wild
        self.life = life
        self.x, self.y, self.vx, self.vy = x, y, 0.0, 0.0
        self.heading = -math.pi / 2; self.phase = random.uniform(0, 6)
        self.state, self.timer, self.tx, self.ty, self.goal = "fly", 0.0, x, y, None
        self.dry = 0.0
        self.seed = random.uniform(0, 100)
        self.eggs = 0


class App:
    def __init__(self):
        self.conf = appkit.read_conf(CONF)
        self.clock = appkit.Clock()
        self.rng = random.Random(int(os.environ["APP_SEED"])) if os.environ.get("APP_SEED") else random.Random()
        appkit.stop_splash()
        self.fx = appkit.KFx(HERE, "butterflyfx", "BUTTERFLY")
        self.touch = appkit.open_touch(DEVICE_CONF, "butterfly")
        self.presses = appkit.Presses(self.touch, self.clock)
        self.backlight = appkit.Backlight(DEVICE_CONF)
        self.garden = Garden()
        self.load()
        self.fireflies = [[self.rng.uniform(40, W - 40), self.rng.uniform(200, GROUND), self.rng.uniform(0, 6), self.rng.uniform(0, 6)] for _ in range(9)]
        self.event, self.event_at = None, -1e9
        self.fact_i, self.fact_at = self.rng.randrange(len(FACTS)), self.clock.now()
        self.light_k = None; self.shown = None; self.hold_shown = -1
        self.saved_at = self.clock.now(); self.visit_at = self.clock.now() + 20
        self.set_light(force=True)

    # -- keeping it

    def load(self):
        try: s = json.load(open(SAVE))
        except (OSError, ValueError): s = None
        if not s:
            self.created = self.clock.wall()
            self.eggs = []; self.cats = []; self.chrys = []; self.flies = []
            # (a garden to start with: something at every stage)
            free = list(range(len(self.garden.leaves))); self.rng.shuffle(free)
            for kind, p in (("monarch", 0.5), ("blue", 0.2)): self.eggs.append([free.pop(), kind, p])
            for kind, p in (("monarch", 0.35), ("swallowtail", 0.7)): self.cats.append([free.pop(), kind, p, self.rng.uniform(0.2, 0.8)])
            self.chrys.append([free.pop(), "painted", 0.8])
            for kind in ("monarch", "white"):
                self.flies.append(self.new_fly(kind, wild=True, edge=False))
            return
        self.created = s.get("created", self.clock.wall())
        self.eggs, self.cats, self.chrys = s.get("eggs", []), s.get("cats", []), s.get("chrys", [])
        self.flies = []
        for kind, age, wild, life in s.get("flies", []):
            if kind in KINDS: self.flies.append(self.new_fly(kind, wild=wild, edge=False, age=age, life=life))

    def save(self):
        s = {"created": self.created, "eggs": self.eggs, "cats": self.cats, "chrys": self.chrys,
             "flies": [[f.kind, f.age, f.wild, f.life] for f in self.flies if f.state != "leave"]}
        try:
            tmp = SAVE + ".new"
            with open(tmp, "w") as fh: json.dump(s, fh)
            os.replace(tmp, SAVE)
        except OSError: pass

    def speed(self):
        x = float(os.environ.get("BUTTERFLY_X", "1")) if SIM else 1.0          # (tools/snap.py: life faster, to test it)
        return SPEEDS.get(self.conf.get("SPEED", "normal"), 1.0) * x

    def facts_on(self): return self.conf.get("FACTS", "1") != "0"

    def new_fly(self, kind, wild, edge=True, age=0.0, life=None, at=None):
        if at: x, y = at
        elif edge: x, y = self.rng.choice((-30, W + 30)), self.rng.uniform(150, 300)
        else: x, y = self.rng.uniform(100, W - 100), self.rng.uniform(160, 300)
        f = Fly(kind, x, y, wild, life if life is not None else (self.rng.uniform(900, 2400) if wild else 1.0), age)
        f.phase = self.rng.uniform(0, 6)
        self.pick_flower(f)
        return f

    def say(self, head, body):
        self.event, self.event_at = (head, body), self.clock.now(); self.shown = None

    # -- the light, the top of the screen

    def set_light(self, force=False):
        k = appkit.daylight(self.clock.wall())
        k = round(k * 20) / 20
        if not force and k == self.light_k: return
        self.light_k = k
        self.bg = Image.blend(self.garden.night, self.garden.day, k)
        self.fx.light(0.35 + 0.65 * k, night=(14, 22, 46))
        self.fx.blit(self.bg, 0, 0)
        self.shown = None

    def counts(self):
        return len(self.eggs), len(self.cats), len(self.chrys), sum(1 for f in self.flies if f.state != "leave" and f.x > -20 and f.x < W + 20)

    def draw_top(self):
        lt = time.localtime(self.clock.wall())
        now = self.clock.now()
        if self.event and now - self.event_at > EVENT_SECS: self.event = None
        if not self.event and now - self.fact_at > FACT_SECS: self.fact_i += 1; self.fact_at = now
        key = (lt.tm_hour, lt.tm_min, self.counts(), self.event, self.fact_i, self.light_k)
        if key == self.shown: return
        self.shown = key
        dark = self.light_k < 0.5
        img = self.bg.crop(HEAD); d = ImageDraw.Draw(img, "RGBA")
        ink, sub = ((20, 36, 60), (40, 60, 80)) if not dark else ((230, 236, 250), (180, 190, 220))
        d.text((6, -6), "%d:%02d %s" % (lt.tm_hour % 12 or 12, lt.tm_min, "PM" if lt.tm_hour >= 12 else "AM"), font=font(54, True), fill=ink)
        e, c, p, b = self.counts()
        day = int((self.clock.wall() - self.created) // 86400) + 1
        d.text((9, 62), "Day %d  ·  %d egg%s · %d caterpillar%s · %d chrysalis%s · %d butterfl%s" % (
            day, e, "" if e == 1 else "s", c, "" if c == 1 else "s", p, "" if p == 1 else "es", b, "y" if b == 1 else "ies"), font=font(12, True), fill=sub)
        self.head_img = img
        self.fx.blit(img, HEAD[0], HEAD[1])
        img = self.bg.crop(CARD); d = ImageDraw.Draw(img, "RGBA")
        head, body = self.event if self.event else ("BUTTERFLY FACT", FACTS[self.fact_i % len(FACTS)]) if self.facts_on() else (None, None)
        if head:
            w, h = img.size
            lines = wrap(d, body, font(13), w - 24)[:4]
            d.rounded_rectangle((0, 0, w - 1, 30 + 17 * len(lines)), radius=10, fill=(16, 34, 22, 200))
            d.text((12, 7), head.upper(), font=font(13, True), fill=(250, 214, 90))
            for i, l in enumerate(lines): d.text((12, 26 + i * 17), l, font=font(13), fill=(240, 248, 240))
        self.fx.blit(img, CARD[0], CARD[1])

    def draw_hold(self, k):
        fill = int(round((HOLD_BAR[2] - HOLD_BAR[0]) * k)) if k > 0 else -1
        if fill == self.hold_shown: return
        self.hold_shown = fill
        box = (HOLD_BAR[0] - HEAD[0], HOLD_BAR[1] - HEAD[1], HOLD_BAR[2] - HEAD[0], HOLD_BAR[3] - HEAD[1])
        self.fx.blit(appkit.hold_bar(self.head_img, box, k), HOLD_BAR[0], HOLD_BAR[1])

    # -- life

    def free_leaves(self):
        used = set(e[0] for e in self.eggs) | set(c[0] for c in self.cats) | set(p[0] for p in self.chrys)
        used |= set(f.goal[1] for f in self.flies if f.goal and f.goal[0] == "leaf")
        return [i for i in range(len(self.garden.leaves)) if i not in used]

    def pick_flower(self, f):
        x, y, _, _ = self.rng.choice(self.garden.flowers + [(p[0] + p[2], p[1] - 6, None, None) for p in self.garden.plants])
        f.tx, f.ty, f.goal = x, y - 4, ("flower",)

    def life_step(self, dt):
        sp = self.speed() * dt
        for e in list(self.eggs):
            e[2] += sp / STAGE["egg"]
            if e[2] >= 1:
                self.eggs.remove(e); self.cats.append([e[0], e[1], 0.0, 0.3])
                self.say("Hatched!", "A tiny %s caterpillar came out of its egg. Its first meal: the eggshell." % KINDS[e[1]][0].lower())
        for c in list(self.cats):
            c[2] += sp / STAGE["cat"]
            c[3] = max(0.15, min(0.85, c[3] + math.sin(self.clock.now() * 0.05 + c[0]) * dt * 0.004))
            if c[2] >= 1:
                self.cats.remove(c); self.chrys.append([c[0], c[1], 0.0])
                self.say("A chrysalis!", "The %s caterpillar has hung itself up and made a chrysalis. Inside, it's turning into a butterfly." % KINDS[c[1]][0].lower())
        for p in list(self.chrys):
            p[2] += sp / STAGE["chrys"]
            if p[2] >= 1:
                self.chrys.remove(p)
                x, y = self.garden.leaf_point(p[0], 0.5, -14)
                f = self.new_fly(p[1], wild=False, at=(x, y + 10))
                f.state, f.dry, f.heading = "dry", 0.0, math.pi / 2
                self.flies.append(f)
                self.say("A new butterfly!", "A %s came out of its chrysalis. Its wings are crumpled and wet: it hangs still until they dry." % KINDS[p[1]][0].lower())
        light = self.light_k
        for f in list(self.flies):
            if f.wild: f.age += dt
            else: f.age += sp / STAGE["adult"]
            done = f.age >= f.life if f.wild else f.age >= 1
            if done and f.state not in ("leave", "dry"):
                f.state = "leave"; f.tx = self.rng.choice((-60, W + 60)); f.ty = self.rng.uniform(60, 200); f.goal = None
            # (a grown-up one lays an egg now and then, by day)
            if f.state == "fly" and light > 0.6 and f.eggs < 3 and (f.wild or f.age > 0.1) and self.rng.random() < dt / 240:
                if len(self.eggs) + len(self.cats) + len(self.chrys) < MAX_YOUNG:
                    free = self.free_leaves()
                    if free:
                        i = self.rng.choice(free); x, y = self.garden.leaf_point(i, 0.55, 3)
                        f.tx, f.ty, f.goal = x, y, ("leaf", i)
        # visitors
        adults = sum(1 for f in self.flies if f.state != "leave")
        if light > 0.6 and self.clock.now() >= self.visit_at:
            self.visit_at = self.clock.now() + self.rng.uniform(120, 360)
            if adults < 3 or (adults < MAX_ADULTS and self.rng.random() < 0.3):
                kind = self.rng.choice(list(KINDS))
                self.flies.append(self.new_fly(kind, wild=True))
                self.say("A visitor", "A wild %s flew in for the flowers." % KINDS[kind][0].lower())

    def fly_step(self, f, dt):
        f.phase += dt * (16 if f.state in ("fly", "leave") else 1.2)
        light = self.light_k
        if f.state == "dry":
            f.dry += dt / DRY_SECS
            if f.dry >= 1: f.state = "fly"; self.pick_flower(f)
            return
        if f.state in ("sip", "lay", "roost"):
            f.timer -= dt
            if f.state == "roost" and light > 0.5: f.timer = min(f.timer, self.rng.uniform(0, 20))
            if f.timer <= 0:
                if f.state == "lay" and f.goal and f.goal[0] == "leaf":
                    i = f.goal[1]
                    if i in self.free_leaves() or True:
                        self.eggs.append([i, f.kind, 0.0]); f.eggs += 1
                        self.say("An egg!", "A %s laid an egg on a milkweed leaf. It's as small as a pinhead." % KINDS[f.kind][0].lower())
                f.state = "fly"; f.goal = None; self.pick_flower(f)
            return
        if f.state == "fly" and light < 0.3 and (not f.goal or f.goal[0] != "roost"):
            x, y, _, _ = self.rng.choice(self.garden.flowers); f.tx, f.ty, f.goal = x, y - 4, ("roost",)
        dx, dy = f.tx - f.x, f.ty - f.y; dist = math.hypot(dx, dy)
        if dist < 4 and f.state == "fly":
            g = f.goal[0] if f.goal else "flower"
            f.x, f.y = f.tx, f.ty; f.vx = f.vy = 0
            if g == "leaf": f.state, f.timer = "lay", self.rng.uniform(5, 9)
            elif g == "roost": f.state, f.timer = "roost", 1e9
            else: f.state, f.timer = "sip", self.rng.uniform(8, 30)
            f.heading = -math.pi / 2 + self.rng.uniform(-0.6, 0.6)
            return
        if f.state == "leave" and (f.x < -50 or f.x > W + 50):
            self.flies.remove(f); return
        sp = 70 if f.state == "leave" else 52
        t = self.clock.now() + f.seed
        wx, wy = math.sin(t * 1.7) * 40 + math.sin(t * 4.3) * 18, math.cos(t * 2.1) * 30 + math.sin(t * 6.1) * 22
        if dist > 0.1:
            k = min(1.0, dist / 30)
            want_x, want_y = dx / dist * sp * k + wx * k, dy / dist * sp * k + wy * k - 0
        else: want_x, want_y = 0, 0
        f.vx += (want_x - f.vx) * min(1, dt * 3); f.vy += (want_y - f.vy) * min(1, dt * 3)
        f.x += f.vx * dt; f.y += f.vy * dt
        f.y = min(f.y, GROUND - 6)
        if abs(f.vx) + abs(f.vy) > 5:
            h = math.atan2(f.vy, f.vx)
            dh = (h - f.heading + math.pi) % (2 * math.pi) - math.pi
            f.heading += dh * min(1, dt * 5)

    # -- drawing

    def draw_fly(self, f):
        fx = self.fx
        name, wing, edge, spot, L, _, _, _ = KINDS[f.kind]
        if f.state in ("fly", "leave"): open_k = 0.25 + 0.75 * abs(math.sin(f.phase))
        elif f.state == "dry": open_k = 0.12 + 0.3 * f.dry
        elif f.state == "roost": open_k = 0.1
        else: open_k = 0.55 + 0.4 * math.sin(f.phase)
        size = L * SCALE * (0.55 + 0.45 * f.dry if f.state == "dry" else 1.0)
        th = f.heading; c, s = math.cos(th), math.sin(th)
        def at(u, v): return f.x + u * c - v * s, f.y + u * s + v * c
        fx.group()
        for side in (-1, 1):
            # (hind wing, then fore wing; an edge round each)
            for (u, vv, a, b, col) in ((-0.22, 0.42, 0.44, 0.32, wing), (0.14, 0.55, 0.58, 0.38, wing)):
                cx, cy = at(u * size, side * vv * size * open_k)
                ang = th + math.pi / 2 + side * 0.25
                fx.ell(cx, cy, a * size * open_k + 1.6, b * size + 1.6, edge, ang)
                fx.ell(cx, cy, a * size * open_k, b * size, col, ang)
            if open_k > 0.3:
                if f.kind == "admiral":
                    cx, cy = at(0.2 * size, side * 0.62 * size * open_k)
                    fx.ell(cx, cy, 0.12 * size * open_k + 1, 0.3 * size, ADMIRAL_BAND, th + math.pi / 2 + side * 1.1)
                cx, cy = at(0.3 * size, side * 0.92 * size * open_k)
                fx.dot(cx, cy, max(1.2, 0.07 * size), spot)
                if f.kind == "monarch":
                    for k in (0.75, 0.5):
                        cx, cy = at((0.3 - k * 0.2) * size, side * k * 1.1 * size * open_k)
                        fx.dot(cx, cy, 1.1, spot)
                if f.kind == "swallowtail":
                    a0 = at(-0.5 * size, side * 0.3 * size * open_k); a1 = at(-0.85 * size, side * 0.38 * size * open_k)
                    fx.line(a0[0], a0[1], a1[0], a1[1], 2.2, edge)
                    cx, cy = at(-0.42 * size, side * 0.35 * size * open_k); fx.dot(cx, cy, 1.6, spot)
        bx, by = at(0, 0)
        fx.ell(bx, by, 0.5 * size, 0.1 * size + 0.6, (36, 28, 24), th)
        hx, hy = at(0.46 * size, 0)
        for side in (-1, 1):
            ex, ey = at(0.85 * size, side * 0.22 * size)
            fx.line(hx, hy, ex, ey, 1.0, (40, 32, 28)); fx.dot(ex, ey, 1.3, (40, 32, 28))

    def draw_cat(self, c):
        fx = self.fx; g = self.garden
        i, kind, grow, pos = c
        stripes = KINDS[kind][5]
        n = 8; seg = 2.4 + 4.4 * grow; r = 2.4 + 4.2 * grow
        t = self.clock.now() * 1.3 + i
        fx.group()
        for k in range(n):
            tt = pos - (k - n / 2) * seg / g.leaves[i][3] * 0.9
            hump = max(0.0, math.sin(t - k * 0.7)) * r * 0.5
            x, y = g.leaf_point(i, max(0.05, min(0.98, tt)), r + 1 + hump)
            fx.dot(x, y, r, stripes[k % len(stripes)])
        hx, hy = g.leaf_point(i, max(0.05, min(0.98, pos + n / 2 * seg / g.leaves[i][3] * 0.9)), r + 1)
        fx.dot(hx, hy, r * 1.05, (34, 30, 30))

    def draw_egg(self, e):
        x, y = self.garden.leaf_point(e[0], 0.6, 2.5)
        self.fx.group()
        self.fx.ell(x, y, 3.0, 3.8, (250, 246, 220)); self.fx.dot(x - 0.8, y - 1.2, 1.0, (255, 255, 255))

    def draw_chrys(self, p):
        fx = self.fx
        i, kind, prog = p
        x, y = self.garden.leaf_point(i, 0.5, -3)
        z = 1.35
        col = KINDS[kind][6]
        if prog > 0.8: col = mix(col, KINDS[kind][1] if kind != "white" else (230, 230, 220), (prog - 0.8) / 0.2 * 0.8)
        sway = math.sin(self.clock.now() * 0.8 + i) * 1.5
        fx.group()
        fx.line(x, y, x + sway * 0.3, y + 6 * z, 1.2, (60, 60, 50))
        fx.ell(x + sway, y + 15 * z, 6.5 * z, 10 * z, col)
        fx.ell(x + sway - 1.8 * z, y + 12 * z, 1.8 * z, 5 * z, mix(col, (255, 255, 255), 0.35))
        for k in range(3): fx.dot(x + sway + (k - 1) * 3 * z, y + 8 * z, 1.1, (220, 180, 60))

    def draw(self):
        fx = self.fx
        fx.clear()
        for e in self.eggs: self.draw_egg(e)
        for c in self.cats: self.draw_cat(c)
        for p in self.chrys: self.draw_chrys(p)
        for f in sorted(self.flies, key=lambda f: f.state in ("fly", "leave")): self.draw_fly(f)
        if self.light_k < 0.4:
            fx.shade(512)
            t = self.clock.now()
            for ff in self.fireflies:
                glow = max(0.0, math.sin(t * 0.9 + ff[2])) ** 3
                fx.group()
                if glow > 0.05:
                    fx.alpha(int(110 * glow)); fx.dot(ff[0], ff[1], 7, (220, 255, 120))
                    fx.alpha(256); fx.dot(ff[0], ff[1], 1.8, mix((60, 70, 40), (250, 255, 190), glow))
            fx.shade(256); fx.alpha(256)
        fx.frame()

    def step(self, dt):
        self.set_light()
        self.life_step(dt)
        for f in list(self.flies): self.fly_step(f, dt)
        if self.light_k < 0.4:
            for ff in self.fireflies:
                ff[3] += dt * 0.4
                ff[0] = min(W - 20, max(20, ff[0] + math.cos(ff[3]) * dt * 14)); ff[1] = min(GROUND + 20, max(180, ff[1] + math.sin(ff[3] * 1.3) * dt * 9))
        self.draw_top()
        self.draw()
        if self.clock.now() - self.saved_at > 60 and not SIM: self.save(); self.saved_at = self.clock.now()

    def settings(self):
        self.save()
        def speed_tap():
            order = list(SPEEDS); v = order[(order.index(self.conf.get("SPEED", "normal")) + 1) % len(order)] if self.conf.get("SPEED", "normal") in order else "normal"
            self.conf["SPEED"] = v; appkit.write_conf_value(CONF, "SPEED", v)
        def facts_tap():
            v = "0" if self.facts_on() else "1"; self.conf["FACTS"] = v; appkit.write_conf_value(CONF, "FACTS", v)
        def new_tap():
            try: os.remove(SAVE)
            except OSError: pass
            self.load()
        appkit.settings_loop(self.fx.page, self.touch, self.clock,
                             [("speed", lambda: "Life goes: %s" % SPEED_LABELS[self.conf.get("SPEED", "normal") if self.conf.get("SPEED") in SPEEDS else "normal"], speed_tap),
                              ("facts", lambda: "Butterfly facts: %s" % ("On" if self.facts_on() else "Off"), facts_tap),
                              ("new", lambda: "Start a new garden…", new_tap)],
                             PICKER, DEVICE, GREEN, GREEN_TEXT)
        self.fx.blit(self.bg, 0, 0, to_screen=True); self.fx.forget(); self.shown = None

    def run(self):
        appkit.hands_off_loop(self.clock, self.presses, self.backlight, FPS, self.step, self.settings, self.draw_hold)
        if not SIM: self.save()


def main():
    import signal
    app = [None]
    def stop(*a):
        if app[0]: app[0].save()
        sys.exit(0)
    signal.signal(signal.SIGTERM, stop)
    app[0] = App(); app[0].run()


if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: sys.exit(0)
