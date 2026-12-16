"""Construction site: a building site to watch. A long-armed digger knocks the last building down, floor by
floor, and loads the rubble into dump trucks; the digger digs the hole for the foundations; a cement mixer
backs up and pours them; then the tower crane lifts the steel beams, the walls, the roof and the sign into
place one at a time, and the workers cheer. Then the next building: a house, a school, a fire station,
flats, an office tower, and round again.

By default a building goes up about every hour (Settings: or one a day, built between 8:00 and 17:00).
Where it's at goes by the clock, so after a restart (or a night) the site catches up at once; the
finished building's windows light up at night.

It's hands off: taps do nothing. Press and hold two seconds for Settings (how often, facts; Device
settings, Apps).

On a desktop (tools/snap.py):
  BUILD_FB     the screen: /dev/fb0, or a plain file (800x480 XRGB)
  BUILD_LIB    fx/libbuildfx.so (.dylib on a Mac)
  BUILD_AT=0.4 BUILD_KIND=3   (with APP_SIM) start that far through building kind 0..4 (its work)
  and appkit's APP_FONTS, APP_SIM, APP_NOW, APP_SEED
"""
import ctypes, math, os, random, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import appkit                                                   # noqa: E402
from appkit import W, H, SIM, font, wrap                        # noqa: E402
SYSTEM, DATA, PICKER, DEVICE = appkit.paths(HERE)

from PIL import Image, ImageDraw                   # noqa: E402

CONF = os.path.join(DATA, "build.conf")
DEVICE_CONF = os.path.join(os.path.dirname(os.path.abspath(DATA)), "device.conf")

FPS = 20
DT = 1.0 / FPS
GROUND = 410
BX0, UW, FH = 256, 50, 36                        # the building: its left, a bay's width, a floor's height
PILE = (588, 668)                                # the stack of parts the crane takes from
JY = 112                                         # the crane's jib
EXC_HOME, TRUCK_PARK, MIXER_PARK = 200, 18, 112
HEAD = (10, 6, 312, 104)
CARD = (322, 10, 661, 94)
HOLD_BAR = (18, 100, 178, 103)
YELLOW, YELLOW_TEXT = (250, 196, 40), (30, 22, 4)
SHOW_SECS = 240                                  # (a finished building stands this long before the next, quick mode)
DAY_START, DAY_END = 8.0, 17.0

# the buildings: name, floors, bays, roof ("pitched", "flat"), sign, the way it's said
KINDS = [
    ("house", 2, 4, "pitched", "HOME", "a house"),
    ("school", 2, 6, "flat", "SCHOOL", "a school"),
    ("fire station", 2, 5, "flat", "FIRE STATION", "a fire station"),
    ("flats", 4, 5, "flat", "APARTMENTS", "a block of flats"),
    ("tower", 6, 4, "flat", "OFFICES", "an office tower"),
]
FACTS = [
    "A tower crane builds itself taller: it lifts new pieces of its own tower into place.",
    "The heavy blocks at the back of the crane balance the load at the front, like a seesaw.",
    "Concrete is made of cement, sand, gravel and water. It goes hard like rock.",
    "A cement mixer's drum keeps turning so the concrete stays runny until it's poured.",
    "Foundations spread a building's weight over the ground, so it doesn't sink.",
    "The tallest building in the world, in Dubai, is 828 metres high: 163 floors.",
    "Builders wear hard hats in case something falls from above.",
    "Steel beams are joined together with bolts and by welding: melting them together.",
    "A big digger can scoop up as much as a car weighs in one go.",
    "Before building starts, surveyors measure the ground so everything is straight and level.",
]


def lerp(a, b, k): return a + (b - a) * k
def clamp(v, a=0.0, b=1.0): return a if v < a else b if v > b else v
def smooth(v): v = clamp(v); return v * v * (3 - 2 * v)


def plan(ki):
    """The jobs to put up building ki (after knocking down the one before): [(type, arg, weight secs)]."""
    name, floors, bays = KINDS[ki][:3]
    oldn = KINDS[(ki - 1) % len(KINDS)][1]
    jobs = [("demol", f, 16) for f in range(oldn - 1, -1, -1)]
    jobs += [("haul", i, 42) for i in range(2)] + [("dig", i, 42) for i in range(3)] + [("away", 0, 8), ("pour", 0, 40)]
    for f in range(floors):
        jobs.append(("lift", ("beam", f, 0), 30))
        jobs += [("lift", ("wall", f, j), 30) for j in range(bays)]
    jobs += [("lift", ("roof", floors, 0), 30), ("lift", ("roof", floors, 1), 30), ("lift", ("sign", floors, 0), 30), ("finish", 0, 12)]
    return jobs


def cycle_secs(ki):
    return int(sum(j[2] for j in plan(ki)) * 1.2) + SHOW_SECS


# ---------------------------------------------------------------------- the app

class App:
    def __init__(self):
        self.conf = appkit.read_conf(CONF)
        self.clock = appkit.Clock()
        self.rng = random.Random(int(os.environ["APP_SEED"])) if os.environ.get("APP_SEED") else random.Random()
        appkit.stop_splash()
        self.fx = appkit.KFx(HERE, "buildfx", "BUILD")
        self.touch = appkit.open_touch(DEVICE_CONF, "build")
        self.presses = appkit.Presses(self.touch, self.clock)
        self.backlight = appkit.Backlight(DEVICE_CONF)
        f = self.fx.f
        P, I, F = ctypes.c_void_p, ctypes.c_int, ctypes.c_float
        f.bfx_init.argtypes = [ctypes.c_char_p, I]
        f.bfx_scene.argtypes = [P, F]
        f.bfx_site.argtypes = [P, F, I, I, I, P, I, I, F, F, F]
        f.bfx_wind.argtypes = [F]
        f.bfx_panel.argtypes = [I] * 4
        f.bfx_crane.argtypes = [F, F, I, F, F, I, I]
        f.bfx_digger.argtypes = [F, P, F, F]
        f.bfx_trucks.argtypes = [F] * 7
        f.bfx_reach.argtypes = [P, F, F, I]
        f.bfx_worker.argtypes = [I, F, F, F, F, F]
        f.bfx_dust.argtypes = [F] * 4
        with open(os.path.join(HERE, "fx", "fleet.bin"), "rb") as fp:
            fleet = fp.read()
        if f.bfx_init(fleet, len(fleet)):
            raise RuntimeError("Could not load construction vehicles")
        for kind, spec in enumerate(KINDS):
            sign = Image.new("RGBA", (122 if kind else 66, 18))
            ImageDraw.Draw(sign).text((sign.width // 2, 9), spec[4], font=font(11, True), fill=(255, 245, 217), anchor="mm")
            self.fx.sprite(31 + kind, sign)
        self.exc = {"x": -140.0, "pose": list(POSES["home"]), "load": 0.0, "wheel": 0.0}
        self.truck = {"x": -170.0, "load": 0.0, "wheel": 0.0}
        self.mixer = {"x": -230.0, "drum": 0.0, "pour": 0.0, "wheel": 0.0}
        self.crane = {"x": 500.0, "y": JY + 40.0, "load": None}
        self.workers = [{"x": self.rng.uniform(254 + i * 94, 337 + i * 94), "tx": 302 + i * 94, "phase": self.rng.uniform(0, 6), "jump": 0.0, "wait": 0.0}
                        for i in range(3)]
        self.dust = []
        self.light_k = None; self.layer_key = None; self.shown = None; self.hold_shown = -1
        self.fact_i, self.fact_at = self.rng.randrange(len(FACTS)), self.clock.now()
        self.say_text = None
        self.cycle = None; self.gen = None
        self.sync(start=True)

    # -- the schedule: which building, and how far it should be

    def mode(self): return "day" if self.conf.get("PACE") == "day" else "hour"

    def where(self):
        """(cycle id, building kind, start, end of the work) for now."""
        wall = self.clock.wall()
        if SIM and os.environ.get("BUILD_AT"):                     # (tools/snap.py: that far through building BUILD_KIND)
            ki = int(os.environ.get("BUILD_KIND", "1")); work = cycle_secs(ki) - SHOW_SECS
            start = self.clock.start_wall - float(os.environ["BUILD_AT"]) * work
            return ("sim", ki), ki, start, start + work
        if self.mode() == "day":
            lt = time.localtime(wall)
            day = int((wall - time.timezone + (3600 if lt.tm_isdst > 0 else 0)) // 86400)
            midnight = wall - (lt.tm_hour * 3600 + lt.tm_min * 60 + lt.tm_sec)
            start, end = midnight + DAY_START * 3600, midnight + DAY_END * 3600
            if lt.tm_hour + lt.tm_min / 60 < DAY_START: day -= 1; start -= 86400; end -= 86400
            return ("day", day), day % len(KINDS), start, end
        period = sum(cycle_secs(k) for k in range(len(KINDS)))
        n, pos = divmod(wall, period)
        for k in range(len(KINDS)):
            c = cycle_secs(k)
            if pos < c: start = wall - pos; return ("hour", int(n), k), k, start, start + c - SHOW_SECS
            pos -= c
        return ("hour", int(n), 0), 0, wall, wall + 60

    def target(self):
        _, _, start, end = self.where()
        return clamp((self.clock.wall() - start) / max(1.0, end - start))

    def progress(self):
        total = sum(j[2] for j in self.jobs)
        done = sum(j[2] for j in self.jobs[:self.ji]) + (self.jobs[self.ji][2] * min(0.95, self.job_t / max(1.0, self.jobs[self.ji][2])) if self.ji < len(self.jobs) else 0)
        return done / total

    def sync(self, start=False):
        """A new cycle (a new building), or catching up: jobs done at once until it's where the clock says."""
        cid, ki, _, _ = self.where()
        if cid != self.cycle:
            self.cycle, self.ki = cid, ki
            self.jobs = plan(ki); self.ji = 0; self.job_t = 0.0; self.gen = None
            old = (ki - 1) % len(KINDS)
            self.st = {"old": old, "old_floors": KINDS[old][1], "old_roof": True, "rubble": 0.0, "pit": 0.0, "found": 0.0,
                       "beams": 0, "walls": [0] * KINDS[ki][1], "roof": 0, "sign": False, "done": False}
            self.layer_key = None
        tgt = self.target()
        if self.progress() < tgt - 0.03 or start:
            skipped = False
            while self.ji < len(self.jobs) and self.progress() < tgt - 0.01:
                self.apply(self.jobs[self.ji]); self.ji += 1; self.job_t = 0.0; self.gen = None; skipped = True
            if skipped: self.park()

    def park(self):
        """Everyone where they'd be between jobs (after catching up)."""
        nxt = self.jobs[self.ji][0] if self.ji < len(self.jobs) else None
        self.exc["x"] = EXC_HOME if nxt in ("demol", "haul", "dig", "away") else -140.0
        self.exc["pose"] = list(POSES["home"]); self.exc["load"] = 0.0
        if self.st["found"] >= 1:
            self.exc["x"], self.exc["pose"] = 82, POSES["parked"]
        self.truck["x"], self.truck["load"] = -170.0, 0.0
        self.mixer["x"], self.mixer["pour"] = -230.0, 0.0
        self.crane["load"] = None; self.crane["y"] = JY + 40.0
        self.dust = []

    # -- what each job does to the site, when it's done

    def apply(self, job):
        t, a, _ = job; st = self.st
        if t == "demol":
            st["old_floors"] = a; st["old_roof"] = False; st["rubble"] = min(1.0, st["rubble"] + 1.0 / KINDS[st["old"]][1])
        elif t == "haul": st["rubble"] = max(0.0, st["rubble"] - 0.5) if a == 0 else 0.0
        elif t == "dig": st["pit"] = (a + 1) / 3
        elif t == "pour": st["found"] = 1.0
        elif t == "lift":
            what, f, j = a
            if what == "beam": st["beams"] = f + 1
            elif what == "wall": st["walls"][f] = j + 1
            elif what == "roof": st["roof"] = j + 1
            elif what == "sign": st["sign"] = True
        elif t == "finish": st["done"] = True
        self.layer_key = None

    def describe(self, job):
        t, a, _ = job; name = KINDS[self.ki][5]
        if t == "demol": return "Knocking down the old %s: the long-armed digger munches it, floor by floor." % KINDS[self.st["old"]][0]
        if t == "haul": return "Clearing up: the digger loads the rubble into a dump truck, to take away."
        if t == "dig": return "Digging the hole for the foundations: the strong bottom part that holds the building up."
        if t == "away": return "The digger's job is done: off it goes."
        if t == "pour": return "The cement mixer backs up and pours concrete into the hole. Its drum keeps turning so the concrete doesn't set."
        if t == "lift":
            what, f, j = a
            if what == "beam": return "The crane lifts a steel beam for floor %d of %s." % (f + 1, name)
            if what == "wall": return "The crane lifts a wall onto floor %d. The workers bolt it in place." % (f + 1)
            if what == "roof": return "Up goes the roof!"
            return "And the sign goes up."
        if t == "finish": return "Finished: %s! The workers cheer." % name
        return ""

    # -- the jobs, as they happen (generators: one step a frame)

    def move(self, obj, x, speed):
        while abs(obj["x"] - x) > 0.5:
            d = clamp(x - obj["x"], -speed * DT, speed * DT); obj["x"] += d; obj["wheel"] += d; yield

    def wait(self, secs):
        t = 0.0
        while t < secs: t += DT; yield

    def pose(self, name_or_pose, secs):
        a = list(self.exc["pose"]); b = POSES[name_or_pose] if isinstance(name_or_pose, str) else name_or_pose
        t = 0.0
        while t < secs:
            t += DT; k = smooth(t / secs)
            self.exc["pose"] = [lerp(a[i], b[i], k) for i in range(5)]; yield

    def run_job(self, job):
        t, a, _ = job
        exc, truck, mixer, crane = self.exc, self.truck, self.mixer, self.crane
        if t in ("demol", "haul", "dig") and exc["x"] < EXC_HOME - 1:
            yield from self.pose("home", 0.5); yield from self.move(exc, EXC_HOME, 40)
        if t == "demol":
            f = a; ty = GROUND - (f + 1) * FH + 8; tx = BX0 + 30
            px, py = exc["x"] + 22, GROUND - 38
            reach, bite = (ctypes.c_float * 5)(), (ctypes.c_float * 5)()
            self.fx.f.bfx_reach(reach, tx - px + 1, py - ty, 0)
            self.fx.f.bfx_reach(bite, tx - px + 1, py - ty, 1)
            yield from self.pose(reach, 2.0)
            for k in range(5):
                yield from self.pose(bite, 0.8)
                for _ in range(3):
                    self.dust.append([tx - 20 + self.rng.uniform(0, 66), ty + self.rng.uniform(-6, 20), 0.0, self.rng.uniform(8, 16)])
                yield from self.pose(reach, 0.8)
            self.apply(job)
            yield from self.pose("home", 1.5)
        elif t in ("haul", "dig"):
            truck["load"] = 0.0
            yield from self.move(truck, TRUCK_PARK, 70)
            for k in range(3):
                for step, duration in (("in", 1.6), ("curl", .9)):
                    pose = list(POSES[("pit_" if t == "dig" else "rubble_") + step])
                    if t == "dig": pose[0] += (8 - a * 3 - k) * .054
                    yield from self.pose(pose, duration)
                exc["load"] = 1.0
                if t == "dig": self.st["pit"] = (a + (k + 1) / 3) / 3; self.layer_key = None
                else: self.st["rubble"] = max(0.0, self.st["rubble"] - 1.0 / 6); self.layer_key = None
                yield from self.pose("up", 1.0)
                yield from self.pose("up_back", 1.6)
                yield from self.pose("dump", 0.8)
                exc["load"] = 0.0; truck["load"] = (k + 1) / 3
                yield from self.wait(0.4)
                yield from self.pose("up_back", 0.6)
                yield from self.pose("up", 1.6)
            yield from self.pose("home", 1.0)
            yield from self.move(truck, -170, 80)
            self.apply(job)
        elif t == "away":
            yield from self.pose("home", 0.6); yield from self.move(exc, -140, 50)
        elif t == "pour":
            yield from self.move(mixer, MIXER_PARK, 45)
            yield from self.wait(1.0)
            for i in range(int(18 / DT)):
                mixer["pour"] = 1.0; self.st["found"] = (i + 1) * DT / 18; self.layer_key = None if i % 10 == 0 else self.layer_key
                yield
            mixer["pour"] = 0.0; self.apply(job)
            yield from self.wait(1.0)
            yield from self.move(mixer, -230, 55)
        elif t == "lift":
            what, f, j = a
            name, floors, bays = KINDS[self.ki][:3]
            load = self.load_shape(what, f, j)
            lx, bottom = load["x"], load["bottom"]
            top_now = self.top_y()
            travel = min(JY + 40.0, top_now - load["h"] - 39)
            travel = max(JY + 22.0, travel)
            pick_x = (PILE[0] + PILE[1]) / 2
            yield from self.crane_to(pick_x, travel)
            yield from self.crane_to(pick_x, GROUND - 34 - load["h"] - 25)
            yield from self.wait(1.2)
            if what == "wall": self.fx.f.bfx_panel(self.ki, j, f, bays)
            crane["load"] = load
            yield from self.crane_to(pick_x, travel)
            yield from self.crane_to(lx, travel)
            yield from self.crane_to(lx, bottom - load["h"] - 25, slow=True)
            yield from self.wait(1.5)
            crane["load"] = None; self.apply(job)
            yield from self.crane_to(lx, travel)
        elif t == "finish":
            for w in self.workers: w["jump"] = 6.0
            yield from self.wait(8)
            self.apply(job)

    def crane_to(self, x, y, slow=False):
        """The hook to x, y: up first, then across, then down."""
        c = self.crane; sx = 46 * DT; sy = (22 if slow else 48) * DT
        while y < c["y"] - 0.5: c["y"] -= min(sy, c["y"] - y); yield
        while abs(c["x"] - x) > 0.5: c["x"] += clamp(x - c["x"], -sx, sx); yield
        while abs(c["y"] - y) > 0.5: c["y"] += clamp(y - c["y"], -sy, sy); yield

    def top_y(self):
        st = self.st
        return GROUND - max(st["beams"], 0) * FH - (8 if st["roof"] else 0)

    def load_shape(self, what, f, j):
        name, floors, bays = KINDS[self.ki][:3]
        if what == "beam": return {"kind": "beam", "x": BX0 + bays * UW / 2, "w": bays * UW, "h": 6, "bottom": GROUND - (f + 1) * FH + 6}
        if what == "wall": return {"kind": "wall", "x": BX0 + (j + 0.5) * UW, "w": UW, "h": FH, "bottom": GROUND - f * FH}
        if what == "roof":
            if KINDS[self.ki][3] == "pitched":
                return {"kind": "roof", "x": BX0 + (j + 0.5) * bays * UW / 2, "w": bays * UW / 2 + 8, "h": 34, "bottom": GROUND - floors * FH, "side": j}
            return {"kind": "beam", "x": BX0 + bays * UW / 2, "w": bays * UW + 8, "h": 8, "bottom": GROUND - floors * FH} if j == 0 else \
                   {"kind": "box", "x": BX0 + bays * UW / 2, "w": 34, "h": 30, "bottom": GROUND - floors * FH - 8}
        return {"kind": "sign", "x": BX0 + bays * UW / 2, "w": 122 if self.ki else 66, "h": 18, "bottom": GROUND - FH * floors + (5 if self.ki else -4)}

    # -- pictures

    def compose(self, force=False):
        k = round(appkit.daylight(self.clock.wall()) * 20) / 20
        night = k < 0.5
        key = (self.cycle, self.st["old_floors"], round(self.st["rubble"], 2), round(self.st["pit"], 2), round(self.st["found"], 1), self.st["beams"],
               tuple(self.st["walls"]), self.st["roof"], self.st["sign"], self.st["done"], night)
        if not force and k == self.light_k and key == self.layer_key: return
        f = self.fx.f
        if k != self.light_k:
            self.base = ctypes.create_string_buffer(W * H * 4)
            f.bfx_scene(self.base, k)
        self.light_k, self.layer_key = k, key
        buf = ctypes.create_string_buffer(self.base.raw)
        st = self.st
        old = st["old_floors"] > 0 or st["old_roof"]
        kind = st["old"] if old else self.ki
        floors = st["old_floors"] if old else st["beams"]
        walls = None if old else (ctypes.c_int * 8)(*st["walls"])
        roof = 2 * st["old_roof"] if old else st["roof"]
        sign = st["old_roof"] if old else st["sign"]
        bays = KINDS[kind][2]
        f.bfx_site(buf, k, kind, bays, floors, walls, roof, sign, st["rubble"], st["pit"], st["found"])
        bg = self.bg = Image.frombytes("RGB", (W, H), buf.raw, "raw", "BGRX")
        if sign:
            pos = (BX0 + bays * UW // 2, GROUND - FH * floors - (4 if kind else 13))
            ImageDraw.Draw(bg).text(pos, KINDS[kind][4], font=font(11, True), fill=(255, 245, 217), anchor="mm")
        self.fx.light(0.62 + 0.38 * k, night=(14, 20, 42))
        self.fx.blit(bg, 0, 0)
        self.shown = None

    # -- the top

    def draw_top(self):
        lt = time.localtime(self.clock.wall()); now = self.clock.now()
        if now - self.fact_at > 40: self.fact_i += 1; self.fact_at = now
        job = self.jobs[self.ji] if self.ji < len(self.jobs) else None
        doing = self.describe(job) if job and self.gen is not None else None
        pct = int(self.progress() * 100) if self.ji < len(self.jobs) else 100
        key = (lt.tm_hour, lt.tm_min, self.ki, pct // 2, doing, self.fact_i // 1 if not doing else 0, self.light_k)
        if key == self.shown: return
        self.shown = key
        img = self.bg.crop(HEAD); d = ImageDraw.Draw(img, "RGBA")
        ink, sub = (255, 253, 246), (233, 245, 255)
        d.rounded_rectangle((0, 4, 289, 91), radius=10, fill=(13, 32, 52, 233))
        d.text((9, 0), "%d:%02d %s" % (lt.tm_hour % 12 or 12, lt.tm_min, "PM" if lt.tm_hour >= 12 else "AM"), font=font(46, True), fill=ink)
        what = ("Building %s" % KINDS[self.ki][5]) if pct < 100 else ("Finished: %s" % KINDS[self.ki][5])
        d.text((12, 54), what, font=font(13, True), fill=sub)
        d.rounded_rectangle((12, 76, 212, 82), radius=4, fill=(0, 0, 0, 60))
        if pct: d.rounded_rectangle((12, 76, 12 + 2 * pct, 82), radius=4, fill=YELLOW)
        d.text((222, 71), "%d%%" % pct, font=font(11, True), fill=sub)
        self.head_img = img
        self.fx.blit(img, HEAD[0], HEAD[1])
        img = self.bg.crop(CARD); d = ImageDraw.Draw(img, "RGBA")
        if doing: head, body = "ON SITE", doing
        elif self.conf.get("FACTS", "1") != "0": head, body = "BUILDING FACT", FACTS[self.fact_i % len(FACTS)]
        else: head, body = None, None
        if head:
            w, h = img.size; lines = wrap(d, body, font(13), w - 24)[:3]
            d.rounded_rectangle((0, 0, w - 1, 30 + 17 * len(lines)), radius=10, fill=(13, 32, 52, 233))
            d.text((12, 7), head, font=font(13, True), fill=YELLOW)
            for i, l in enumerate(lines): d.text((12, 26 + i * 17), l, font=font(13), fill=(246, 244, 236))
        self.fx.blit(img, CARD[0], CARD[1])

    def draw_hold(self, k):
        fill = int(round((HOLD_BAR[2] - HOLD_BAR[0]) * k)) if k > 0 else -1
        if fill == self.hold_shown: return
        self.hold_shown = fill
        box = (HOLD_BAR[0] - HEAD[0], HOLD_BAR[1] - HEAD[1], HOLD_BAR[2] - HEAD[0], HOLD_BAR[3] - HEAD[1])
        self.fx.blit(appkit.hold_bar(self.head_img, box, k), HOLD_BAR[0], HOLD_BAR[1])

    # -- each frame

    def step(self, dt):
        self.sync()
        if self.ji < len(self.jobs):
            if self.gen is None:
                if self.progress() <= self.target() + 0.002:
                    self.gen = self.run_job(self.jobs[self.ji]); self.job_t = 0.0
            if self.gen is not None:
                try: next(self.gen); self.job_t += dt
                except StopIteration:
                    self.gen = None; self.ji += 1; self.job_t = 0.0
        for p in self.dust: p[2] += dt; p[1] -= dt * 8
        self.dust = [p for p in self.dust if p[2] < 3]
        self.mixer["drum"] += dt * 2.2
        if self.st["found"] >= 1 and self.mixer["x"] <= -220 and self.exc["x"] < 82:
            dx = min(dt * 45, 82 - self.exc["x"])
            self.exc["x"] += dx
            self.exc["wheel"] += dx
            self.exc["pose"] = POSES["parked"]
        busy = self.gen is not None
        for i, w in enumerate(self.workers):
            w["phase"] += dt
            if w["jump"] > 0: w["jump"] -= dt; continue
            if abs(w["x"] - w["tx"]) < 2:
                w["wait"] -= dt
                if w["wait"] <= 0: w["tx"] = self.rng.uniform(254 + i * 94, 337 + i * 94); w["wait"] = self.rng.uniform(2, 8) if busy else self.rng.uniform(8, 30)
            else: w["x"] += clamp(w["tx"] - w["x"], -dt * 22, dt * 22)
        self.compose(); self.draw_top(); self.draw()

    def draw(self):
        fx = self.fx
        fx.clear()
        f = fx.f
        f.bfx_wind(self.clock.now() % 300)
        c, m, t, e = self.crane, self.mixer, self.truck, self.exc
        load = c["load"] or {}
        kind = ("beam", "wall", "roof", "box", "sign").index(load["kind"]) if load else -1
        f.bfx_crane(c["x"], c["y"], kind, load.get("w", 0), load.get("h", 0), load.get("side", 0), self.ki)
        f.bfx_trucks(t["x"], t["load"], t["wheel"], m["x"], m["drum"], m["pour"], m["wheel"])
        f.bfx_digger(e["x"], (ctypes.c_float * 5)(*e["pose"]), e["load"], e["wheel"])
        for p in self.dust:
            f.bfx_dust(*p)
        for i, w in enumerate(self.workers):
            f.bfx_worker(i, w["x"], w["tx"], w["phase"], w["jump"], 427 + 22 * self.st["pit"] * (1 - self.st["found"] ** 2))
        fx.frame()

    # -- settings, running

    def settings(self):
        def pace_tap():
            v = "hour" if self.mode() == "day" else "day"; self.conf["PACE"] = v; appkit.write_conf_value(CONF, "PACE", v); self.cycle = None
        def facts_tap():
            v = "0" if self.conf.get("FACTS", "1") != "0" else "1"; self.conf["FACTS"] = v; appkit.write_conf_value(CONF, "FACTS", v)
        appkit.settings_loop(self.fx.page, self.touch, self.clock,
                             [("pace", lambda: "A new building: %s" % ("Every day (8:00 to 17:00)" if self.mode() == "day" else "About every hour"), pace_tap),
                              ("facts", lambda: "Building facts: %s" % ("On" if self.conf.get("FACTS", "1") != "0" else "Off"), facts_tap)],
                             PICKER, DEVICE, YELLOW, YELLOW_TEXT)
        self.sync(start=True); self.compose(force=True)
        self.fx.blit(self.bg, 0, 0, to_screen=True); self.fx.forget(); self.shown = None

    def run(self):
        self.compose(force=True)
        appkit.hands_off_loop(self.clock, self.presses, self.backlight, FPS, self.step, self.settings, self.draw_hold)


# the digger's poses: boom, stick, bucket angles (radians), slew (0 facing the site, pi facing the truck), reach
POSES = {
    "parked": (.46, -1.79, -.85, 0, 1),
    "home": (0.9, -2.0, -1.2, 0.0, 1.0),
    "pit_in": (-0.12, -1.05, -0.5, 0.0, 1.0),
    "pit_curl": (-0.02, -1.35, -2.1, 0.0, 1.0),
    "rubble_in": (0.37, -1.55, -0.6, 0.0, 1.0),
    "rubble_curl": (0.32, -1.75, -1.45, 0.0, 1.0),
    "up": (0.98, -1.38, -2.3, 0.0, 1.0),
    "up_back": (0.98, -1.38, -2.3, math.pi, 1.0),
    "dump": (0.85, -1.26, -0.94, math.pi, 1.1),
}


def main():
    import signal
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(0))
    App().run()


if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: sys.exit(0)
