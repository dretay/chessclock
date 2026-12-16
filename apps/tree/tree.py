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
import ctypes as ct
import json, math, os, random, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import appkit                                                   # noqa: E402
from appkit import W, H, SIM, font, wrap                        # noqa: E402
SYSTEM, DATA, PICKER, DEVICE = appkit.paths(HERE)

from PIL import Image, ImageDraw                   # noqa: E402

CONF = os.path.join(DATA, "tree.conf")
SAVE = os.path.join(DATA, "tree.json")
DEVICE_CONF = os.path.join(os.path.dirname(os.path.abspath(DATA)), "device.conf")

FPS = 15
GROUND = 285
TX = 400
HEAD = (10, 6, 322, 96)
CARD = (472, 7, 790, 117)
CLOUD_Y0, CLOUD_Y1 = 77, 102
HOLD_BAR = (18, 90, 178, 93)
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
KINDS = {"apple": "Apple tree", "cherry": "Cherry tree", "oak": "Oak tree"}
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


def stage_at(g):
    i = 0
    for k, (start, _, _) in enumerate(STAGES):
        if g >= start: i = k
    return i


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
        self.render = self.fx.f
        self.render.tree_scene.argtypes = [ct.c_void_p, ct.c_char_p, ct.c_int, ct.c_int,
                                            ct.c_uint32, ct.c_float, ct.c_float, ct.c_float]
        self.render.tree_air.argtypes = [ct.c_float, ct.POINTER(ct.c_float), ct.c_int]
        self.render.tree_bee.argtypes = [ct.c_float] * 3
        self.render.tree_worm.argtypes = [ct.c_float] * 4
        self.render.tree_drop.argtypes = [ct.c_int, ct.c_float, ct.c_float, ct.c_int]
        for func in (self.render.tree_air, self.render.tree_bee, self.render.tree_worm, self.render.tree_drop):
            func.restype = None
        with open(os.path.join(HERE, "fx", "meadow.bin"), "rb") as f:
            self.plate = f.read()
        self.clouds = [[self.rng.uniform(-100, W), self.rng.uniform(CLOUD_Y0, CLOUD_Y1),
                        self.rng.uniform(4, 9), self.rng.uniform(90, 150)] for _ in range(3)]
        self.worm = [self.rng.uniform(100, 700), self.rng.uniform(368, 434), 0.0, 1]
        self.bees = [[TX + self.rng.uniform(-80, 80), 180 + self.rng.uniform(-40, 40), self.rng.uniform(0, 6)] for _ in range(3)]
        self.rain_at, self.rain_end = self.clock.now() + self.rng.uniform(600, 1800), 0.0
        self.drops = []
        self.falling = []                       # [x, y, vy, ground y]
        self.fallen = []
        self.light_k = None; self.plant_g = -1; self.plant_at = -1e9; self.plant_stage = -1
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
        self.save()
        self.fallen = []; self.falling = []
        self.event, self.event_at = ("A new seed", "A seed from the last tree's fruit is in the soil. This time it's %s." % ("an " if k == "oak" else "a ") + KINDS[k].lower()), self.clock.now()
        self.update_plant(force=True)

    # -- pictures

    def update_plant(self, force=False):
        g = self.g()
        if g >= 1.0 and not SIM: self.next_tree(); return
        st = stage_at(g)
        if not force and st == self.plant_stage and self.clock.now() - self.plant_at < REDRAW_SECS: return
        if st != self.plant_stage and self.plant_stage >= 0:
            self.event, self.event_at = (STAGES[st][1], STAGES[st][2]), self.clock.now()
        self.plant_stage, self.plant_g, self.plant_at = st, g, self.clock.now()
        self.compose(force=True)

    def compose(self, force=False):
        k = round(appkit.daylight(self.clock.wall()) * 20) / 20
        if not force and k == self.light_k: return
        self.light_k = k
        lt = time.localtime(self.clock.wall())
        pixels = ct.create_string_buffer(W * H * 4)
        if self.render.tree_scene(pixels, self.plate, len(self.plate), ORDER.index(self.state["kind"]),
                                  self.state["seed"], self.plant_g, k, lt.tm_hour + lt.tm_min / 60):
            raise ValueError("Invalid meadow texture")
        bg = Image.frombytes("RGB", (W, H), pixels.raw, "raw", "BGRX")
        d = ImageDraw.Draw(bg)
        for i, (_, stage, _) in enumerate(STAGES):
            x = 68 + 83 * i
            on = i == self.plant_stage
            d.rounded_rectangle((x - 37, 446, x + 37, 448), radius=1,
                                fill="#ffd674" if on else "#9fb97c" if i < self.plant_stage else "#67574a")
            d.text((x, 453), stage, font=font(13, on), fill="#ffda86" if on else "#f2eade", anchor="ma")
        self.bg = bg
        self.fx.light(0.35 + 0.65 * k, night=(12, 20, 44))
        self.fx.blit(bg, 0, 0)
        self.shown = None

    # Time, day and the fact card. The stage strip is part of the garden.

    def draw_top(self):
        lt = time.localtime(self.clock.wall()); now = self.clock.now(); g = self.g()
        if self.event and now - self.event_at > 20: self.event = None
        if not self.event and now - self.fact_at > FACT_SECS: self.fact_i += 1; self.fact_at = now
        day = int((self.clock.wall() - self.state["planted"]) // 86400) + 1
        total = DAYS.get(self.conf.get("DAYS", "fortnight"), 14)
        key = (lt.tm_hour, lt.tm_min, day, self.plant_stage, self.event, self.fact_i, self.light_k, int(now / 20) % 2)
        if key == self.shown: return
        self.shown = key
        img = self.bg.crop(HEAD); d = ImageDraw.Draw(img, "RGBA")
        ink, sub = "#fffdf5", "#fff5dc"
        d.text((6, -6), "%d:%02d %s" % (lt.tm_hour % 12 or 12, lt.tm_min, "PM" if lt.tm_hour >= 12 else "AM"), font=font(54, True), fill=ink)
        d.text((9, 60), "%s  ·  day %d of %d" % (KINDS[self.state["kind"]], min(day, total), total), font=font(13, True), fill=sub)
        self.head_img = img
        self.fx.blit(img, HEAD[0], HEAD[1])
        img = self.bg.crop(CARD); d = ImageDraw.Draw(img, "RGBA")
        if self.event: head, body = self.event
        elif self.facts_on() and (now // 20) % 2: head, body = "TREE FACT", FACTS[self.fact_i % len(FACTS)]
        else: head, body = STAGES[self.plant_stage][1], STAGES[self.plant_stage][2]
        w, h = img.size
        lines = wrap(d, body, font(13), w - 24)[:5]
        d.rounded_rectangle((0, 0, w - 1, 30 + 17 * len(lines)), radius=10, fill=(12, 34, 48, 172))
        d.text((12, 7), head.upper(), font=font(13, True), fill=(255, 218, 134))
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
        w[1] = max(360, min(434, w[1] + math.sin(w[2] * 0.3) * dt * 2))
        bloom = 0.67 < g < 0.79
        for b in self.bees:
            b[2] += dt
            if bloom and self.light_k > 0.5:
                b[0] += math.cos(b[2] * 1.3) * dt * 60 + math.sin(b[2] * 5.1) * dt * 30
                b[1] += math.sin(b[2] * 1.7) * dt * 40 + math.cos(b[2] * 4.3) * dt * 25
                b[0] = max(TX - 170, min(TX + 170, b[0])); b[1] = max(110, min(250, b[1]))
        # (ripe fruit falling, near the end)
        if 0.93 < g < 1.0 and self.rng.random() < dt / 90 and len(self.fallen) < 12:
            x = TX + self.rng.uniform(-120, 120)
            self.falling.append([x, self.rng.uniform(140, 220), 0.0, GROUND + self.rng.uniform(-7, -3)])
        for f in self.falling:
            f[2] += 400 * dt; f[1] += f[2] * dt
            if f[1] >= f[3]: f[1] = f[3]; self.fallen.append(f)
        self.falling = [f for f in self.falling if f[1] < f[3]]
        self.draw(raining, bloom)

    def draw(self, raining, bloom):
        fx = self.fx; now = self.clock.now()
        fx.clear()
        clouds = (ct.c_float * 12)(*(x for c in self.clouds for x in c))
        self.render.tree_air(now, clouds, raining)
        if raining:
            fx.alpha(136)
            fx.group()
            for dr in self.drops: fx.line(dr[0], dr[1], dr[0] - 1.5, dr[1] + 9, 1.5, (150, 190, 236))
        fx.alpha(256)
        if bloom and self.light_k > 0.5:
            for i, b in enumerate(self.bees):
                self.render.tree_bee(b[0], b[1], now + i)
        for i, f in enumerate(self.falling + self.fallen):
            self.render.tree_drop(ORDER.index(self.state["kind"]), f[0], f[1], i >= len(self.falling))
        self.render.tree_worm(*self.worm)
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
