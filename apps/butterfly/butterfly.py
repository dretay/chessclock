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
import ctypes, json, math, os, random, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import appkit                                                   # noqa: E402
from appkit import W, H, SIM, font, wrap                        # noqa: E402
SYSTEM, DATA, PICKER, DEVICE = appkit.paths(HERE)

from PIL import Image, ImageDraw                    # noqa: E402

CONF = os.path.join(DATA, "butterfly.conf")
SAVE = os.path.join(DATA, "garden.json")
DEVICE_CONF = os.path.join(os.path.dirname(os.path.abspath(DATA)), "device.conf")

FPS = 30
GROUND = 400
CARD = (456, 13, 785, 126)
HEAD = (12, 7, 450, 101)
HOLD_BAR = (22, 94, 182, 97)
GREEN, GREEN_TEXT = (120, 200, 110), (14, 30, 12)
EVENT_SECS, FACT_SECS = 16, 30

# how long each stage lasts, "normal" speed (seconds while the app runs); Settings' speed divides them
STAGE = {"egg": 2 * 3600, "cat": 10 * 3600, "chrys": 8 * 3600, "adult": 20 * 3600}
SPEEDS = {"quick": 8.0, "normal": 1.0, "slow": 0.3}
SPEED_LABELS = {"quick": "Quick (a few hours)", "normal": "Normal (a day or two)", "slow": "Slow (about a week)"}
MAX_ADULTS, MAX_YOUNG = 12, 12
DRY_SECS = 150                                   # (a new butterfly drying its wings)
KINDS = {"monarch": "Monarch", "swallowtail": "Swallowtail", "painted": "Painted lady",
         "white": "Cabbage white", "admiral": "Red admiral", "blue": "Common blue"}
STATES = ("fly", "leave", "dry", "sip", "lay", "roost")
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


class Garden:
    """Textures, anchors and articulated models shared with the native app."""
    def __init__(self, lib):
        self.lib = lib
        F, I = ctypes.c_float, ctypes.c_int
        P = ctypes.POINTER(F)
        lib.bf_assets.argtypes = [ctypes.c_char_p, I]
        lib.bf_scene.argtypes = [ctypes.c_void_p, F]
        for name, args in {"leaf": [I, F, F, P, P], "flower": [I, P, P], "egg": [I,F],
                           "larva": [I,I,F,F,F], "pupa": [I,I,F,F], "adult": [I,I]+[F]*8,
                           "air": [F], "glow": [F,F,F], "motion": [P,I]+[F]*6}.items():
            fn = getattr(lib, "bf_" + name)
            fn.argtypes, fn.restype = args, None
        with open(os.path.join(HERE, "fx", "garden.bin"), "rb") as f:
            self.pack = f.read()
        if lib.bf_assets(self.pack, len(self.pack)): raise RuntimeError("Cannot load garden textures")
        self.leaves = range(42)
        self.flowers = []
        x, y = F(), F()
        for i in range(12):
            lib.bf_flower(i, x, y)
            self.flowers.append((x.value, y.value))

    def leaf_point(self, i, t, up):
        x, y = ctypes.c_float(), ctypes.c_float()
        self.lib.bf_leaf(i, t, up, x, y)
        return x.value, y.value

    def picture(self, k):
        pixels = ctypes.create_string_buffer(W * H * 4)
        if self.lib.bf_scene(pixels, k): raise RuntimeError("Cannot draw garden")
        return Image.frombytes("RGB", (W,H), pixels.raw, "raw", "BGRX")


class Fly:
    __slots__ = ("kind", "age", "life", "wild", "x", "y", "vx", "vy", "heading", "phase", "state", "timer", "tx", "ty",
                 "goal", "dry", "seed", "eggs", "bank", "land", "air")

    def __init__(self, kind, x, y, wild=False, life=None, age=0.0):
        self.kind, self.age, self.wild = kind, age, wild
        self.life = life
        self.x, self.y, self.vx, self.vy = x, y, 0.0, 0.0
        self.heading = -math.pi / 2; self.phase = 0.0
        self.state, self.timer, self.tx, self.ty, self.goal = "fly", 0.0, x, y, None
        self.dry = 0.0
        self.seed = self.bank = self.land = self.air = 0.0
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
        self.garden = Garden(self.fx.f)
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
            for kind in ("monarch", "blue", "swallowtail", "white"):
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
        index = len(self.flies)
        if at: x, y = at
        elif edge: x, y = self.rng.choice((-30, W + 30)), self.rng.uniform(150, 300)
        else:
            x, y = ((358,175), (156,337), (584,182), (701,311))[index % 4]
            x += self.rng.uniform(-14,14)
            y += self.rng.uniform(-9,9) + (index // 4)*32
        f = Fly(kind, x, y, wild, life if life is not None else (self.rng.uniform(900, 2400) if wild else 1.0), age)
        f.seed = self.rng.uniform(0, 100)
        f.phase = self.rng.uniform(0, 6)
        if not edge and not at and index < 4:
            f.tx, f.ty = self.garden.flowers[(0,8,2,3)[index]]
            f.goal = ("flower",)
            f.phase = (1.14, .5, 2.33, 1.85)[index]
            f.heading = (-2.27, -.75, -2.15, -1.02)[index]
        else: self.pick_flower(f)
        return f

    def say(self, head, body):
        self.event, self.event_at = (head, body), self.clock.now(); self.shown = None

    # -- the light, the top of the screen

    def set_light(self, force=False):
        k = appkit.daylight(self.clock.wall())
        k = round(k * 20) / 20
        if not force and k == self.light_k: return
        self.light_k = k
        self.bg = self.garden.picture(k)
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
        img = self.bg.crop(HEAD)
        d = ImageDraw.Draw(img, "RGBA")
        clock = "%d:%02d" % (lt.tm_hour % 12 or 12, lt.tm_min)
        edge = d.textlength(clock, font=font(55, True)) + 15
        d.text((6,-8), clock, font=font(55, True), fill="#fffdf4")
        d.text((edge,23), "PM" if lt.tm_hour >= 12 else "AM", font=font(21, True), fill="#fffdf4")
        day = int((self.clock.wall() - self.created) // 86400) + 1
        d.text((edge+59,28), "DAY %d" % day, font=font(14, True), fill="#ffdf94")
        e, c, p, b = self.counts()
        tally = "%d egg%s  ·  %d caterpillar%s  ·  %d chrysalis%s  ·  %d butterfl%s" % (
            e, "" if e == 1 else "s", c, "" if c == 1 else "s", p, "" if p == 1 else "es", b, "y" if b == 1 else "ies")
        pt = 14
        while pt > 11 and d.textlength(tally, font=font(pt, True)) > img.width - 14: pt -= 1
        d.text((10,59), tally, font=font(pt, True), fill="#142d20")
        d.text((10,58), tally, font=font(pt, True), fill="#faf8ed")
        self.head_img = img
        self.fx.blit(img, HEAD[0], HEAD[1])
        img = self.bg.crop(CARD); d = ImageDraw.Draw(img, "RGBA")
        head, body = self.event if self.event else ("BUTTERFLY FACT", FACTS[self.fact_i % len(FACTS)]) if self.facts_on() else (None, None)
        if head:
            w, h = img.size
            lines = wrap(d, body, font(13), w - 34)[:4]
            d.rounded_rectangle((0, 0, w - 1, 38 + 18 * len(lines)), radius=15, fill=(6, 30, 27, 187))
            d.text((16, 10), head.upper(), font=font(12, True), fill="#ffda87")
            for i, l in enumerate(lines): d.text((16, 29 + i * 18), l, font=font(13), fill=(240, 248, 240))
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
        def score(point):
            x, y = point
            room = min([132] + [math.hypot(g.tx-x, g.ty-y) for g in self.flies if g is not f and g.state != "leave"])
            return room + min(260, math.hypot(x-f.x, y-f.y))*.15 + self.rng.uniform(0,58)
        f.tx, f.ty = max(self.garden.flowers, key=score)
        f.goal = ("flower",)

    def life_step(self, dt):
        sp = self.speed() * dt
        for e in list(self.eggs):
            e[2] += sp / STAGE["egg"]
            if e[2] >= 1:
                self.eggs.remove(e); self.cats.append([e[0], e[1], 0.0, 0.3])
                self.say("Hatched!", "A tiny %s caterpillar came out of its egg. Its first meal: the eggshell." % KINDS[e[1]].lower())
        for c in list(self.cats):
            c[2] += sp / STAGE["cat"]
            c[3] = max(0.15, min(0.85, c[3] + math.sin(self.clock.now() * 0.05 + c[0]) * dt * 0.004))
            if c[2] >= 1:
                self.cats.remove(c); self.chrys.append([c[0], c[1], 0.0])
                self.say("A chrysalis!", "The %s caterpillar has hung itself up and made a chrysalis. Inside, it's turning into a butterfly." % KINDS[c[1]].lower())
        for p in list(self.chrys):
            p[2] += sp / STAGE["chrys"]
            if p[2] >= 1:
                self.chrys.remove(p)
                x, y = self.garden.leaf_point(p[0], 0.5, -14)
                f = self.new_fly(p[1], wild=False, at=(x, y + 10))
                f.state, f.dry, f.heading = "dry", 0.0, math.pi / 2
                self.flies.append(f)
                self.say("A new butterfly!", "A %s came out of its chrysalis. Its wings are crumpled and wet: it hangs still until they dry." % KINDS[p[1]].lower())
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
                self.say("A visitor", "A wild %s flew in for the flowers." % KINDS[kind].lower())

    def fly_step(self, f, dt):
        if f.state not in ("fly", "leave"): self.motion(f, dt)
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
                    self.eggs.append([i, f.kind, 0.0]); f.eggs += 1
                    self.say("An egg!", "A %s laid an egg on a milkweed leaf. It's as small as a pinhead." % KINDS[f.kind].lower())
                f.state = "fly"; f.goal = None; self.pick_flower(f)
            return
        if f.state == "fly" and light < 0.3 and (not f.goal or f.goal[0] != "roost"):
            f.goal = ("roost",)
        dx, dy = f.tx - f.x, f.ty - f.y; dist = math.hypot(dx, dy)
        if dist < 4 and f.state == "fly":
            g = f.goal[0] if f.goal else "flower"
            f.x, f.y = f.tx, f.ty; f.vx = f.vy = 0
            if g == "leaf": f.state, f.timer = "lay", self.rng.uniform(5, 9)
            elif g == "roost": f.state, f.timer = "roost", 1e9
            else: f.state, f.timer = "sip", self.rng.uniform(5, 15)
            return
        if f.state == "leave" and (f.x < -50 or f.x > W + 50):
            self.flies.remove(f); return
        px = py = 0
        for other in self.flies:
            if f is other: continue
            dx, dy = f.x-other.x, f.y-other.y
            d = math.hypot(dx,dy)
            if 0 < d < 102:
                a = (102-d)*.89/d
                px += dx*a
                py += dy*a
        self.motion(f, dt, px, py)

    def motion(self, f, dt, px=0, py=0):
        m = (ctypes.c_float*9)(f.x,f.y,f.vx,f.vy,f.heading,f.phase,f.bank,f.land,f.air)
        self.fx.f.bf_motion(m, STATES.index(f.state), f.seed, f.tx, f.ty, dt, px, py)
        f.x,f.y,f.vx,f.vy,f.heading,f.phase,f.bank,f.land,f.air = m

    def draw(self):
        fx = self.fx.f
        now = self.clock.now()
        self.fx.clear()
        fx.bf_air(now)
        species = tuple(KINDS)
        for leaf, kind, prog in self.eggs: fx.bf_egg(leaf, prog)
        for leaf, kind, grow, pos in self.cats: fx.bf_larva(leaf, species.index(kind), grow, pos, now)
        for leaf, kind, prog in self.chrys: fx.bf_pupa(leaf, species.index(kind), prog, now)
        for f in sorted(self.flies, key=lambda f: f.state in ("fly", "leave")):
            fx.bf_adult(species.index(f.kind), STATES.index(f.state), f.x, f.y, f.heading, f.phase,
                        f.bank, f.land, f.dry, f.seed)
        if self.light_k < .4:
            for i, (x, y, phase, _) in enumerate(self.fireflies):
                glow = max(0, math.sin(now*(.82+.04*i) + phase))
                fx.bf_glow(x, y, glow*math.sqrt(glow)*(1-self.light_k/.4))
        self.fx.frame()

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
