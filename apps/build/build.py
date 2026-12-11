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
import math, os, random, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import appkit                                                   # noqa: E402
from appkit import W, H, SIM, font, wrap                        # noqa: E402
SYSTEM, DATA, PICKER, DEVICE = appkit.paths(HERE)

from PIL import Image, ImageDraw, ImageEnhance                   # noqa: E402

CONF = os.path.join(DATA, "build.conf")
DEVICE_CONF = os.path.join(os.path.dirname(os.path.abspath(DATA)), "device.conf")

FPS = 20
DT = 1.0 / FPS
GROUND = 410
BX0, UW, FH = 256, 50, 36                        # the building: its left, a bay's width, a floor's height
PIT = (242, 572, 40)                             # the hole: x0, x1, depth
PILE = (588, 668)                                # the stack of parts the crane takes from
TOWER = (690, 714)                               # the crane's tower
JY = 112                                         # the crane's jib
TROLLEY_X = (176, 672)
EXC_HOME, TRUCK_PARK, MIXER_PARK = 200, 18, 112
HEAD = (10, 6, 440, 104)
CARD = (450, 10, 790, 100)
HOLD_BAR = (18, 100, 178, 103)
YELLOW, YELLOW_TEXT = (250, 196, 40), (30, 22, 4)
STEEL = (196, 84, 48)
SHOW_SECS = 240                                  # (a finished building stands this long before the next, quick mode)
DAY_START, DAY_END = 8.0, 17.0

# the buildings: name, floors, bays, wall, window, roof ("pitched", "flat"), extra on the roof, sign, the way it's said
KINDS = [
    ("house", 2, 4, (190, 92, 70), (210, 236, 248), "pitched", None, "HOME", "a house"),
    ("school", 2, 6, (236, 196, 110), (210, 236, 248), "flat", "clock", "SCHOOL", "a school"),
    ("fire station", 2, 5, (204, 56, 44), (210, 236, 248), "flat", "bell", "FIRE STATION", "a fire station"),
    ("flats", 4, 5, (226, 222, 210), (190, 220, 240), "flat", "tank", "APARTMENTS", "a block of flats"),
    ("tower", 6, 4, (120, 168, 206), (170, 210, 236), "flat", "antenna", "OFFICES", "an office tower"),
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
def mix(c, d, k): return tuple(int(lerp(c[i], d[i], k)) for i in range(3))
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
        self.scene_day, self.scene_night = self.scene(False), self.scene(True)
        self.fx.sprite(0, self.dump_truck()); self.fx.sprite(1, self.mixer_truck())
        self.exc = {"x": -140.0, "pose": list(POSES["home"]), "load": 0.0, "wheel": 0.0}
        self.truck = {"x": -170.0, "load": 0.0, "wheel": 0.0}
        self.mixer = {"x": -230.0, "drum": 0.0, "pour": 0.0, "wheel": 0.0}
        self.crane = {"x": 500.0, "y": JY + 40.0, "load": None}
        self.workers = [{"x": self.rng.uniform(300, 520), "tx": 400.0, "phase": self.rng.uniform(0, 6), "hat": c, "jump": 0.0, "wait": 0.0}
                        for c in ((250, 200, 40), (250, 120, 30), (240, 240, 240))]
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
        t, a, _ = job; name = KINDS[self.ki][8]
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
            a1 = math.atan2(py - ty, tx - px) + 0.25
            reach = (a1, -0.45, -1.1, 0.0, 1.75)
            yield from self.pose(reach, 2.0)
            for k in range(5):
                yield from self.pose((a1 + 0.08, -0.35, -1.7, 0.0, 1.75), 0.8)
                for _ in range(3):
                    self.dust.append([tx + self.rng.uniform(0, KINDS[self.st["old"]][2] * UW), ty + self.rng.uniform(-6, 20), 0.0, self.rng.uniform(8, 16)])
                yield from self.pose(reach, 0.8)
            self.apply(job)
            yield from self.pose("home", 1.5)
        elif t in ("haul", "dig"):
            truck["load"] = 0.0
            yield from self.move(truck, TRUCK_PARK, 70)
            for k in range(3):
                yield from self.pose("pit_in" if t == "dig" else "rubble_in", 1.6)
                yield from self.pose("pit_curl" if t == "dig" else "rubble_curl", 0.9)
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
            travel = min(JY + 40.0, top_now - load["h"] - 30)
            travel = max(JY + 22.0, travel)
            pick_x = (PILE[0] + PILE[1]) / 2
            yield from self.crane_to(pick_x, travel)
            yield from self.crane_to(pick_x, GROUND - 34 - load["h"] - 14)
            yield from self.wait(1.2)
            crane["load"] = load
            yield from self.crane_to(pick_x, travel)
            yield from self.crane_to(lx, travel)
            yield from self.crane_to(lx, bottom - load["h"] - 14, slow=True)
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
        name, floors, bays, wall, win = KINDS[self.ki][:5]
        if what == "beam": return {"kind": "beam", "x": BX0 + bays * UW / 2, "w": bays * UW, "h": 6, "bottom": GROUND - (f + 1) * FH + 6, "rgb": STEEL}
        if what == "wall": return {"kind": "wall", "x": BX0 + (j + 0.5) * UW, "w": UW - 4, "h": FH - 6, "bottom": GROUND - f * FH, "rgb": wall, "win": win}
        if what == "roof":
            if KINDS[self.ki][5] == "pitched":
                return {"kind": "roof", "x": BX0 + (j + 0.5) * bays * UW / 2, "w": bays * UW / 2 + 8, "h": 34, "bottom": GROUND - floors * FH, "rgb": (96, 64, 54), "side": j}
            return {"kind": "beam", "x": BX0 + bays * UW / 2, "w": bays * UW + 8, "h": 8, "bottom": GROUND - floors * FH, "rgb": (150, 150, 150)} if j == 0 else \
                   {"kind": "box", "x": BX0 + bays * UW / 2, "w": 34, "h": 30, "bottom": GROUND - floors * FH - 8, "rgb": (130, 130, 140)}
        return {"kind": "sign", "x": BX0 + bays * UW / 2, "w": min(bays * UW - 10, 150), "h": 16, "bottom": GROUND - FH * (floors - 1) - 4, "rgb": (40, 80, 160)}

    # -- pictures

    def scene(self, night):
        img = Image.new("RGB", (W, H)); d = ImageDraw.Draw(img)
        top, low = ((120, 184, 236), (214, 232, 246)) if not night else ((8, 14, 34), (30, 42, 74))
        for y in range(0, GROUND, 3): d.rectangle((0, y, W, y + 3), fill=mix(top, low, y / GROUND))
        rng = random.Random(9)
        if night:
            for _ in range(80):
                x, y = rng.uniform(0, W), rng.uniform(0, 260); r = rng.uniform(0.5, 1.3); d.ellipse((x - r, y - r, x + r, y + r), fill=(220, 224, 246))
        # the city behind
        city = (172, 192, 214) if not night else (26, 36, 60)
        x = 0
        while x < W:
            w = rng.uniform(30, 70); h = rng.uniform(40, 150)
            d.rectangle((x, GROUND - h, x + w, GROUND), fill=city)
            if night:
                for wy in range(int(GROUND - h + 8), GROUND - 10, 12):
                    for wx in range(int(x + 5), int(x + w - 6), 10):
                        if rng.random() < 0.3: d.rectangle((wx, wy, wx + 4, wy + 5), fill=(230, 200, 110))
            x += w + rng.uniform(2, 10)
        # the ground; the parts' stack; the crane
        d.rectangle((0, GROUND, W, H), fill=(150, 120, 86) if not night else (44, 38, 34))
        for _ in range(260):
            x, y = rng.uniform(0, W), rng.uniform(GROUND + 2, H); r = rng.uniform(0.8, 2.6)
            d.ellipse((x - r, y - r * 0.6, x + r, y + r * 0.6), fill=(118, 94, 66) if not night else (34, 30, 28))
        d.rectangle((0, H - 20, W, H), fill=(110, 110, 114) if not night else (36, 36, 42))
        for x in range(0, W, 60): d.rectangle((x + 10, H - 11, x + 40, H - 8), fill=(240, 220, 120) if not night else (90, 84, 60))
        dim = (lambda c: c) if not night else (lambda c: mix(c, (14, 20, 40), 0.65))
        for i in range(4):
            d.rectangle((PILE[0], GROUND - 8 - i * 7, PILE[1], GROUND - 2 - i * 7), fill=dim((200, 90, 50) if i % 2 else (180, 180, 176)))
        for i in range(3): d.rectangle((PILE[0] + 6 + i * 2, GROUND - 34 - i * 2, PILE[1] - 6 - i * 2, GROUND - 28 - i * 2), fill=dim((150, 150, 150)))
        cy = dim((250, 196, 40)); cd = dim((200, 150, 20))
        x0, x1 = TOWER
        d.rectangle((x0, JY - 30, x1, GROUND), outline=cy, width=3)
        for y in range(GROUND, JY - 30, -24):
            d.line((x0, y, x1, y - 24), fill=cy, width=2); d.line((x1, y, x0, y - 24), fill=cy, width=2)
        d.rectangle((x0 - 14, GROUND - 6, x1 + 14, GROUND), fill=dim((120, 120, 124)))
        jx0 = 150
        d.rectangle((jx0, JY - 10, x1 + 80, JY), outline=cy, width=2)
        for x in range(jx0, x1 + 80, 18): d.line((x, JY, x + 9, JY - 10), fill=cy, width=2); d.line((x + 9, JY - 10, x + 18, JY), fill=cy, width=2)
        d.polygon([(x0 - 2, JY - 10), (x1 + 2, JY - 10), ((x0 + x1) / 2, JY - 52)], outline=cy)
        d.line(((x0 + x1) / 2, JY - 52, jx0 + 60, JY - 10), fill=cd, width=2); d.line(((x0 + x1) / 2, JY - 52, x1 + 76, JY - 10), fill=cd, width=2)
        d.rectangle((x1 + 46, JY, x1 + 80, JY + 26), fill=dim((120, 120, 124)))
        d.rectangle((x0 - 18, JY + 2, x0 + 4, JY + 22), fill=cy); d.rectangle((x0 - 15, JY + 5, x0 + 1, JY + 14), fill=dim((150, 200, 230)) if not night else (230, 200, 110))
        return img

    def dump_truck(self):
        S = 2; img = Image.new("RGBA", (130 * S, 64 * S), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
        def R(a, b, c, e, col): d.rectangle((a * S, b * S, c * S, e * S), fill=col)
        R(4, 44, 124, 50, (60, 60, 64))
        d.polygon([(2 * S, 14 * S), (86 * S, 14 * S), (82 * S, 44 * S), (8 * S, 44 * S)], fill=(238, 150, 30))
        R(90, 16, 124, 46, (238, 150, 30)); R(98, 20, 120, 32, (170, 214, 236)); R(88, 10, 92, 46, (60, 60, 64))
        for x in (22, 62, 108):
            d.ellipse(((x - 10) * S, 42 * S, (x + 10) * S, 62 * S), fill=(36, 36, 40)); d.ellipse(((x - 4) * S, 48 * S, (x + 4) * S, 56 * S), fill=(150, 150, 150))
        return img.resize((130, 64), Image.LANCZOS)

    def mixer_truck(self):
        S = 2; img = Image.new("RGBA", (140 * S, 70 * S), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
        def R(a, b, c, e, col): d.rectangle((a * S, b * S, c * S, e * S), fill=col)
        R(6, 50, 134, 56, (60, 60, 64))
        R(4, 22, 38, 52, (240, 240, 236)); R(8, 26, 30, 38, (170, 214, 236)); R(38, 18, 42, 52, (60, 60, 64))
        d.polygon([(118 * S, 30 * S), (138 * S, 44 * S), (134 * S, 48 * S), (116 * S, 38 * S)], fill=(90, 90, 96))
        for x in (20, 84, 112):
            d.ellipse(((x - 10) * S, 48 * S, (x + 10) * S, 68 * S), fill=(36, 36, 40)); d.ellipse(((x - 4) * S, 54 * S, (x + 4) * S, 62 * S), fill=(150, 150, 150))
        return img.resize((140, 70), Image.LANCZOS)

    def layer(self, night):
        """The site's own state: the hole, the foundations, rubble, the old building or the new one."""
        st = self.st
        img = Image.new("RGBA", (W, H), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
        dim = (lambda c: c) if not night else (lambda c: mix(c, (14, 20, 40), 0.6))
        x0, x1, depth = PIT
        if st["pit"] > 0:
            dep = depth * st["pit"]
            d.rectangle((x0, GROUND, x1, GROUND + dep), fill=dim((96, 72, 50)))
            for _ in range(int(16 * st["pit"])): pass
        if st["found"] > 0:
            dep = depth * st["pit"]; lvl = dep * st["found"]
            d.rectangle((x0, GROUND + dep - lvl, x1, GROUND + dep), fill=dim((176, 176, 172)))
        if st["old_floors"] > 0 or st["old_roof"]:
            self.draw_building(d, st["old"], st["old_floors"], st["old_floors"], [KINDS[st["old"]][2]] * st["old_floors"],
                               2 if st["old_roof"] else 0, st["old_roof"], True, night, dim)
        if st["rubble"] > 0:
            h = 34 * st["rubble"]
            rng = random.Random(4)
            for _ in range(int(60 * st["rubble"]) + 4):
                x = rng.uniform(x0 + 20, x1 - 20); y = GROUND - rng.uniform(0, h) * (1 - abs(x - (x0 + x1) / 2) / ((x1 - x0) / 2))
                r = rng.uniform(4, 10)
                d.polygon([(x - r, y + r * 0.5), (x - r * 0.3, y - r * 0.6), (x + r, y - r * 0.2), (x + r * 0.6, y + r * 0.7)], fill=dim(rng.choice(((160, 150, 140), (130, 120, 110), (180, 110, 90)))))
        if st["beams"] or st["roof"]:
            self.draw_building(d, self.ki, st["beams"], st["beams"], st["walls"], st["roof"], st["sign"], st["done"], night, dim)
        return img

    def draw_building(self, d, ki, nfloors, beams, walls, roof, sign, done, night, dim):
        name, floors, bays, wall, win, rtype, extra, label, _ = KINDS[ki]
        w = bays * UW
        for f in range(min(floors, nfloors)):
            yb, yt = GROUND - f * FH, GROUND - (f + 1) * FH
            for j in range(walls[f] if f < len(walls) else 0):
                x = BX0 + j * UW
                d.rectangle((x + 1, yt + 4, x + UW - 1, yb), fill=dim(wall))
                lit = done and night
                wc = (250, 214, 120) if lit else dim(win)
                if name == "fire station" and f == 0:
                    d.rectangle((x + 6, yt + 9, x + UW - 6, yb), fill=dim((236, 236, 236))); [d.line((x + 6, yy, x + UW - 6, yy), fill=dim((180, 180, 180))) for yy in range(yt + 13, yb, 4)]
                elif name == "house" and f == 0 and j == 1:
                    d.rectangle((x + 14, yt + 10, x + 30, yb), fill=dim((110, 70, 50))); d.ellipse((x + 25, yt + 18, x + 28, yt + 21), fill=dim((240, 200, 60)))
                elif name == "tower":
                    d.rectangle((x + 3, yt + 7, x + UW - 3, yb - 3), fill=wc); d.line((x + UW / 2, yt + 7, x + UW / 2, yb - 3), fill=dim((90, 120, 150)))
                elif name == "school":
                    d.rectangle((x + 5, yt + 9, x + UW - 5, yb - 6), fill=wc); d.line((x + 5, (yt + yb) / 2 + 1, x + UW - 5, (yt + yb) / 2 + 1), fill=dim((255, 255, 255)))
                else:
                    d.rectangle((x + 11, yt + 9, x + UW - 11, yb - 7), fill=wc); d.line((x + UW / 2, yt + 9, x + UW / 2, yb - 7), fill=dim((255, 255, 255)))
                    if name == "flats" and f > 0: d.rectangle((x + 7, yb - 7, x + UW - 7, yb - 4), fill=dim((90, 90, 96)))
            if f < beams:
                d.rectangle((BX0, yt, BX0 + w, yt + 4), fill=dim(STEEL))
                for j in range(bays + 1): d.rectangle((BX0 + j * UW - 2, yt, BX0 + j * UW + 1, yb), fill=dim(STEEL))
        top = GROUND - min(floors, nfloors) * FH
        if roof >= 1 and nfloors >= floors:
            if rtype == "pitched":
                for side in range(min(roof, 2)):
                    xa, xb = (BX0 - 6, BX0 + w / 2) if side == 0 else (BX0 + w / 2, BX0 + w + 6)
                    d.polygon([(xa, top), (xb, top), (BX0 + w / 2, top - 34)] if side == 0 else [(xa, top - 34), (xb, top), (xa, top)], fill=dim((110, 70, 58)))
                if roof >= 2: d.rectangle((BX0 + w * 0.7, top - 30, BX0 + w * 0.7 + 10, top - 14), fill=dim((150, 80, 60)))
            else:
                d.rectangle((BX0 - 4, top - 8, BX0 + w + 4, top), fill=dim((150, 150, 150)))
                if roof >= 2:
                    cx = BX0 + w / 2
                    if extra == "clock":
                        d.rectangle((cx - 17, top - 38, cx + 17, top - 8), fill=dim(wall)); d.ellipse((cx - 11, top - 33, cx + 11, top - 11), fill=dim((250, 250, 240)))
                        d.line((cx, top - 22, cx, top - 30), fill=(30, 30, 30), width=2); d.line((cx, top - 22, cx + 6, top - 22), fill=(30, 30, 30), width=2)
                    elif extra == "bell":
                        d.rectangle((cx - 12, top - 30, cx + 12, top - 8), fill=dim(wall)); d.ellipse((cx - 6, top - 26, cx + 6, top - 14), fill=dim((230, 180, 40)))
                    elif extra == "tank":
                        d.rectangle((cx - 14, top - 32, cx + 14, top - 12), fill=dim((150, 120, 90))); d.line((cx - 10, top - 12, cx - 12, top - 8), fill=dim((80, 80, 80)), width=2); d.line((cx + 10, top - 12, cx + 12, top - 8), fill=dim((80, 80, 80)), width=2)
                    elif extra == "antenna":
                        d.line((cx, top - 8, cx, top - 50), fill=dim((90, 90, 96)), width=3); d.ellipse((cx - 3, top - 54, cx + 3, top - 48), fill=(230, 40, 40))
        if sign:
            sw = min(bays * UW - 10, 150); sx = BX0 + w / 2 - sw / 2; sy = GROUND - FH * (floors - 1) - 20
            if name == "house":
                d.rounded_rectangle((BX0 + 8, GROUND - 22, BX0 + 34, GROUND - 10), radius=3, fill=dim((40, 80, 160)))
                d.text((BX0 + 21, GROUND - 16), label, font=font(8, True), fill=(255, 255, 255), anchor="mm")
            else:
                d.rectangle((sx, sy, sx + sw, sy + 16), fill=dim((40, 80, 160)))
                d.text((sx + sw / 2, sy + 8), label, font=font(11, True), fill=(255, 255, 255) if not night or done else dim((255, 255, 255)), anchor="mm")

    def compose(self, force=False):
        k = round(appkit.daylight(self.clock.wall()) * 20) / 20
        night = k < 0.5
        key = (self.cycle, self.st["old_floors"], round(self.st["rubble"], 2), round(self.st["pit"], 2), round(self.st["found"], 1), self.st["beams"],
               tuple(self.st["walls"]), self.st["roof"], self.st["sign"], self.st["done"], night)
        if not force and k == self.light_k and key == self.layer_key: return
        if key != self.layer_key: self.layer_img = self.layer(night); self.layer_key = key
        if k != self.light_k or force: self.base = Image.blend(self.scene_night, self.scene_day, k)
        self.light_k = k
        bg = self.base.copy(); bg.paste(self.layer_img, (0, 0), self.layer_img)
        self.bg = bg
        self.fx.light(0.4 + 0.6 * k, night=(14, 20, 42))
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
        dark = self.light_k < 0.5
        img = self.bg.crop(HEAD); d = ImageDraw.Draw(img, "RGBA")
        ink, sub = ((20, 36, 60), (40, 60, 80)) if not dark else ((230, 236, 250), (180, 190, 220))
        d.text((6, -6), "%d:%02d %s" % (lt.tm_hour % 12 or 12, lt.tm_min, "PM" if lt.tm_hour >= 12 else "AM"), font=font(54, True), fill=ink)
        what = ("Building %s" % KINDS[self.ki][8]) if pct < 100 else ("Finished: %s" % KINDS[self.ki][8])
        d.text((9, 60), what, font=font(13, True), fill=sub)
        d.rounded_rectangle((9, 82, 209, 90), radius=4, fill=(0, 0, 0, 60))
        if pct: d.rounded_rectangle((9, 82, 9 + 2 * pct, 90), radius=4, fill=YELLOW)
        d.text((216, 78), "%d%%" % pct, font=font(11, True), fill=sub)
        self.head_img = img
        self.fx.blit(img, HEAD[0], HEAD[1])
        img = self.bg.crop(CARD); d = ImageDraw.Draw(img, "RGBA")
        if doing: head, body = "ON SITE", doing
        elif self.conf.get("FACTS", "1") != "0": head, body = "BUILDING FACT", FACTS[self.fact_i % len(FACTS)]
        else: head, body = None, None
        if head:
            w, h = img.size; lines = wrap(d, body, font(13), w - 24)[:3]
            d.rounded_rectangle((0, 0, w - 1, 30 + 17 * len(lines)), radius=10, fill=(30, 28, 20, 205))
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
        busy = self.gen is not None
        for w in self.workers:
            w["phase"] += dt
            if w["jump"] > 0: w["jump"] -= dt; continue
            if abs(w["x"] - w["tx"]) < 2:
                w["wait"] -= dt
                if w["wait"] <= 0: w["tx"] = self.rng.uniform(250, 560); w["wait"] = self.rng.uniform(2, 8) if busy else self.rng.uniform(8, 30)
            else: w["x"] += clamp(w["tx"] - w["x"], -dt * 22, dt * 22)
        self.compose(); self.draw_top(); self.draw()

    def draw(self):
        fx = self.fx; now = self.clock.now()
        fx.clear()
        # the crane's trolley, cable, hook and load
        c = self.crane
        fx.group()
        fx.poly([(c["x"] - 10, JY - 2), (c["x"] + 10, JY - 2), (c["x"] + 10, JY + 6), (c["x"] - 10, JY + 6)], (90, 90, 96))
        fx.line(c["x"] - 2, JY + 6, c["x"] - 2, c["y"], 1.2, (50, 50, 54)); fx.line(c["x"] + 2, JY + 6, c["x"] + 2, c["y"], 1.2, (50, 50, 54))
        fx.poly([(c["x"] - 6, c["y"]), (c["x"] + 6, c["y"]), (c["x"] + 5, c["y"] + 8), (c["x"] - 5, c["y"] + 8)], (250, 196, 40))
        fx.line(c["x"], c["y"] + 8, c["x"], c["y"] + 13, 2, (60, 60, 60))
        if c["load"]:
            L = c["load"]; top = c["y"] + 14; x0, x1 = c["x"] - L["w"] / 2, c["x"] + L["w"] / 2
            fx.line(c["x"], c["y"] + 13, x0 + 3, top, 1, (60, 60, 60)); fx.line(c["x"], c["y"] + 13, x1 - 3, top, 1, (60, 60, 60))
            if L["kind"] == "roof":
                pts = [(x0, top + L["h"]), (x1, top + L["h"]), (x1 if L["side"] == 0 else x0, top)]
                fx.poly(pts, L["rgb"])
            else:
                fx.poly([(x0, top), (x1, top), (x1, top + L["h"]), (x0, top + L["h"])], L["rgb"])
                if L["kind"] == "wall": fx.poly([(c["x"] - 9, top + 5), (c["x"] + 9, top + 5), (c["x"] + 9, top + L["h"] - 5), (c["x"] - 9, top + L["h"] - 5)], L["win"])
                if L["kind"] == "sign": fx.line(x0 + 10, top + 8, x1 - 10, top + 8, 3, (240, 240, 240))
        # the trucks
        t = self.truck
        if t["x"] > -160:
            fx.group(); fx.spr(0, t["x"], GROUND - 60)
            if t["load"] > 0:
                h = 16 * t["load"]
                fx.poly([(t["x"] + 10, GROUND - 46), (t["x"] + 80, GROUND - 46), (t["x"] + 66, GROUND - 46 - h), (t["x"] + 22, GROUND - 46 - h)], (120, 92, 64))
        m = self.mixer
        if m["x"] > -220:
            fx.group(); fx.spr(1, m["x"], GROUND - 66)
            cx, cy = m["x"] + 82, GROUND - 42
            fx.ell(cx, cy, 38, 18, (236, 120, 40), -0.18)
            for i in range(4):
                a = m["drum"] + i * math.pi / 2; u = math.cos(a) * 30
                if math.sin(a) > -0.2: fx.line(cx + u - 6, cy - 14 * math.sin(a) * 0.3 - 9, cx + u + 6, cy + 9, 3, (200, 90, 30))
            if m["pour"] > 0:
                fx.line(m["x"] + 136, GROUND - 22, PIT[0] + 26, GROUND + 4, 4, (170, 170, 166))
        # the digger
        e = self.exc
        if e["x"] > -130: self.draw_digger(e)
        # dust
        for p in self.dust:
            fx.group(); fx.alpha(int(150 * (1 - p[2] / 3))); fx.dot(p[0], p[1], p[3] * (1 + p[2] * 0.6), (200, 190, 176)); fx.alpha(256)
        # the workers
        for w in self.workers:
            fx.group()
            y = GROUND - 2 - (abs(math.sin(w["phase"] * 9)) * 10 if w["jump"] > 0 else 0)
            step = math.sin(w["phase"] * 8) * 3 if abs(w["x"] - w["tx"]) >= 2 and w["jump"] <= 0 else 0
            x = w["x"]
            fx.line(x - 2, y - 10, x - 2 + step, y, 2.4, (50, 60, 90)); fx.line(x + 2, y - 10, x + 2 - step, y, 2.4, (50, 60, 90))
            fx.poly([(x - 5, y - 22), (x + 5, y - 22), (x + 4, y - 10), (x - 4, y - 10)], (250, 140, 30))
            arm = -8 if w["jump"] > 0 else 0
            fx.line(x - 5, y - 20, x - 8, y - 13 + arm * 1.5, 2, (250, 140, 30)); fx.line(x + 5, y - 20, x + 8, y - 13 + arm * 1.5, 2, (250, 140, 30))
            fx.dot(x, y - 26, 3.6, (236, 190, 150)); fx.ell(x, y - 29, 4.8, 2.6, w["hat"])
        fx.frame()

    def draw_digger(self, e):
        fx = self.fx
        a1, a2, a3, slew, reach = e["pose"]
        s = math.cos(slew); X = e["x"]
        def P(u, v): return (X + u * s, GROUND + v)
        fx.group()
        # tracks (they don't turn with the body)
        fx.poly([(X - 44, GROUND - 14), (X + 44, GROUND - 14), (X + 50, GROUND - 6), (X + 44, GROUND), (X - 44, GROUND), (X - 50, GROUND - 6)], (50, 50, 54))
        for i in range(5): fx.dot(X - 36 + i * 18, GROUND - 7, 4.2, (110, 110, 114))
        # the body and cab, turned (squeezed) by the slew
        body = [P(-40, -14), P(40, -14), P(40, -38), P(-40, -38)]
        if s < 0: body = body[::-1]
        if abs(s) > 0.05:
            fx.poly(body, (244, 186, 36))
            cab = [P(-2, -38), P(30, -38), P(30, -72), P(4, -72)]
            if s < 0: cab = cab[::-1]
            fx.poly(cab, (244, 186, 36))
            win = [P(8, -44), P(26, -44), P(26, -67), P(10, -67)]
            if s < 0: win = win[::-1]
            fx.poly(win, (170, 214, 236))
            cw = [P(-44, -16), P(-34, -16), P(-34, -36), P(-44, -36)]
            if s < 0: cw = cw[::-1]
            fx.poly(cw, (70, 70, 74))
        else:
            fx.poly([(X - 20, GROUND - 14), (X + 20, GROUND - 14), (X + 20, GROUND - 72), (X - 20, GROUND - 72)], (244, 186, 36))
            fx.poly([(X - 12, GROUND - 44), (X + 12, GROUND - 44), (X + 12, GROUND - 66), (X - 12, GROUND - 66)], (170, 214, 236))
        # the arm: boom, stick, bucket
        L1, L2, L3 = 70 * reach, 55 * reach, 20
        u0, v0 = 22, -38
        u1, v1 = u0 + L1 * math.cos(a1), v0 - L1 * math.sin(a1)
        u2, v2 = u1 + L2 * math.cos(a1 + a2), v1 - L2 * math.sin(a1 + a2)
        u3, v3 = u2 + L3 * math.cos(a1 + a2 + a3), v2 - L3 * math.sin(a1 + a2 + a3)
        p0, p1, p2, p3 = P(u0, v0), P(u1, v1), P(u2, v2), P(u3, v3)
        fx.line(p0[0], p0[1], p1[0], p1[1], 10, (234, 172, 30)); fx.line(p1[0], p1[1], p2[0], p2[1], 7, (234, 172, 30))
        fx.dot(p1[0], p1[1], 4, (90, 90, 90))
        bk = a1 + a2 + a3 + 1.2
        p4 = P(u2 + 12 * math.cos(bk), v2 - 12 * math.sin(bk))
        fx.poly([p2, p3, p4] if s >= 0 else [p4, p3, p2], (64, 64, 68))
        if e["load"] > 0: fx.dot((p2[0] + p3[0] + p4[0]) / 3, (p2[1] + p3[1] + p4[1]) / 3 - 3, 7, (120, 92, 64))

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
    "home": (0.9, -2.0, -1.2, 0.0, 1.0),
    "pit_in": (-0.12, -1.05, -0.5, 0.0, 1.0),
    "pit_curl": (-0.02, -1.35, -2.1, 0.0, 1.0),
    "rubble_in": (0.05, -1.2, -0.6, 0.0, 1.0),
    "rubble_curl": (0.15, -1.45, -2.1, 0.0, 1.0),
    "up": (0.75, -1.4, -2.1, 0.0, 1.0),
    "up_back": (0.75, -1.4, -2.1, math.pi, 1.0),
    "dump": (0.6, -1.0, -0.1, math.pi, 1.0),
}


def main():
    import signal
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(0))
    App().run()


if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: sys.exit(0)
