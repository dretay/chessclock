"""Aquarium: a tropical tank to watch. Fish of seven kinds swim about (the neon tetras as a school),
plants sway, bubbles rise from the bubbler, a crab potters along the sand. The tank's light goes down
at night: the fish slow down and rest near the bottom.

It runs on its own, hands off: every few minutes it's feeding time (food sprinkled on the water: the
fish race for it), a card shows one of the fish with a fact, and now and then the pufferfish puffs up.
Taps do nothing; press and hold two seconds for Settings (the light, fish facts; Device settings, Apps).

On a desktop (tools/snap.py):
  AQUA_FB     the screen: /dev/fb0, or a plain file (800x480 XRGB)
  AQUA_LIB    fx/libaquafx.so (.dylib on a Mac)
  and appkit's APP_FONTS, APP_SIM, APP_NOW (APP_SEED: the same tank each time)
"""
import ctypes, math, os, random, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import appkit                                                   # noqa: E402
from appkit import W, H, SIM, font, wrap                        # noqa: E402
SYSTEM, DATA, PICKER, DEVICE = appkit.paths(HERE)

from PIL import Image, ImageDraw, ImageFilter                    # noqa: E402

CONF = os.path.join(DATA, "aquarium.conf")
DEVICE_CONF = os.path.join(os.path.dirname(os.path.abspath(DATA)), "device.conf")

SURFACE = 34                                     # the water's top
SAND = 418                                       # the sand's top (about: it's wavy)
FPS = 20
CARD = (446, 10, 790, 104)                       # what a tapped fish is, top right
CLOCK_BOX = (10, 6, 300, 78)
HOLD_BAR = (18, 70, 178, 73)
INFO_SECS = 12
CARD_EVERY = 30                                  # (a fish's card: one every half minute, for INFO_SECS)
FEED_EVERY = (150, 330)                          # (seconds between feeding times; the first soon after starting)
PUFF_EVERY = (60, 180)
GOLD, GOLD_TEXT = (255, 200, 80), (30, 20, 8)
FISH_SCALE = 1.35                                # (the sizes below are for a 4.3" screen; this one's 5")

# the fish: kind -> (name, size px, speed px/s, depth band (top, bottom), how many, the fact)
KINDS = {
    0: ("Clownfish", 19, 34, (150, 380), 2, "Clownfish live among the stinging arms of sea anemones, which don't sting them: they're coated in slime."),
    1: ("Neon tetra", 9, 46, (120, 330), 9, "Neon tetras swim in a school, all together. Their blue stripe glows so they can find each other in dark rivers."),
    2: ("Angelfish", 22, 24, (90, 300), 1, "Angelfish are tall and thin, so they can slip between the reeds of the Amazon river where they come from."),
    3: ("Goldfish", 20, 28, (90, 380), 2, "Goldfish can live for more than 20 years, and they can learn to know the person who feeds them."),
    4: ("Betta", 17, 22, (70, 220), 1, "A betta can breathe air from the surface, as well as with its gills. Its long fins are for showing off."),
    5: ("Pufferfish", 18, 18, (260, 395), 1, "When a pufferfish is scared it gulps water and blows up like a spiky ball, too big to swallow."),
    6: ("Blue tang", 21, 38, (110, 330), 1, "Blue tangs live on coral reefs. They have a sharp spine by the tail, like a little scalpel."),
}
CRAB_FACT = ("Crab", "Crabs walk sideways, and they have ten legs: eight for walking and two big claws for food (and for waving).")
FOODS = [(214, 140, 70), (180, 90, 60), (226, 190, 100), (120, 150, 60)]
LIGHT_LABELS = {"auto": "By the time of day", "on": "Always on"}


def rgb32(c): return (c[0] << 16) | (c[1] << 8) | c[2]


class Fx:
    def __init__(self):
        lib = os.environ.get("AQUA_LIB") or os.path.join(HERE, "fx", "libaquafx.so")
        fx = self.fx = ctypes.CDLL(lib)
        F, I, U = ctypes.c_float, ctypes.c_int, ctypes.c_uint32
        fx.aq_open.argtypes = [ctypes.c_char_p]
        fx.aq_blit.argtypes = [I, I, I, I, ctypes.c_char_p, I]
        fx.aq_show.argtypes = [I, I, I, I]
        fx.aq_light.argtypes = [I]
        fx.aq_item.argtypes = [I, I, F, F, F, F, F, F, U, I]
        fx.aq_frame.argtypes = [F]
        if fx.aq_open(os.environ.get("AQUA_FB", "/dev/fb0").encode()) != 0: sys.exit("aquarium: couldn't open the screen")
        fx.aq_rotate(int(appkit.rotated(DEVICE_CONF)))                 # (the screen upside down: Device settings > Display)

    def blit(self, img, x, y, to_screen=True):
        img = img.convert("RGB"); self.fx.aq_blit(x, y, img.width, img.height, img.tobytes(), 1 if to_screen else 0)


def sand_y(x):
    return SAND + 6 * math.sin(x / 70.0) + 3 * math.sin(x / 23.0 + 1)


def tank_picture(night, rng_seed=4):
    """The tank without what moves: water (light from above, rays), the sand, rocks, a few shells."""
    rng = random.Random(rng_seed)
    top, low = ((70, 170, 200), (12, 60, 110)) if not night else ((16, 34, 66), (4, 12, 30))
    g = Image.new("RGB", (1, 64))
    for y in range(64):
        t = y / 63; g.putpixel((0, y), tuple(int(top[i] + (low[i] - top[i]) * t) for i in range(3)))
    img = g.resize((W, H), Image.BILINEAR)
    # light rays from the surface
    rays = Image.new("L", (W, H), 0); rd = ImageDraw.Draw(rays)
    for _ in range(7):
        x = rng.uniform(40, W - 40); w = rng.uniform(20, 60); lean = rng.uniform(60, 140)
        rd.polygon([(x, SURFACE), (x + w, SURFACE), (x + w + lean, SAND), (x + lean - w * 0.6, SAND)], fill=rng.randrange(18, 34))
    rays = rays.filter(ImageFilter.GaussianBlur(14))
    img.paste((230, 250, 255) if not night else (120, 140, 190), (0, 0), rays.point(lambda v: v if not night else v // 2))
    d = ImageDraw.Draw(img)
    # the surface, seen from below
    d.rectangle((0, 0, W, SURFACE - 6), fill=(30, 36, 44) if night else (196, 226, 236))
    for x in range(0, W, 4):
        y = SURFACE - 6 + 3 * math.sin(x / 19.0) + 2 * math.sin(x / 7.0)
        d.line((x, SURFACE - 8, x, y + 4), fill=(110, 190, 220) if not night else (30, 50, 80), width=4)
    # rocks (back), the sand, pebbles, shells
    for _ in range(4):
        x = rng.uniform(80, W - 80); r = rng.uniform(30, 60)
        col = (96, 104, 110) if not night else (30, 36, 48)
        d.ellipse((x - r * 1.4, SAND - r * 0.9, x + r * 1.4, SAND + r * 0.5), fill=col)
        d.ellipse((x - r * 1.1, SAND - r * 0.8, x + r * 0.2, SAND - r * 0.2), fill=tuple(min(255, c + 22) for c in col))
    pts = [(x, sand_y(x)) for x in range(0, W + 8, 8)] + [(W, H), (0, H)]
    sand_c = (226, 204, 156) if not night else (60, 64, 76)
    d.polygon(pts, fill=sand_c)
    for _ in range(300):
        x = rng.uniform(0, W); y = rng.uniform(sand_y(x) + 4, H - 2); r = rng.uniform(0.8, 2.6)
        v = rng.randrange(-40, 30)
        d.ellipse((x - r, y - r * 0.7, x + r, y + r * 0.7), fill=tuple(max(0, min(255, c + v)) for c in sand_c))
    for _ in range(6):
        x = rng.uniform(60, W - 60); y = sand_y(x) + rng.uniform(10, 40)
        c = (250, 220, 210) if not night else (80, 76, 90)
        d.pieslice((x - 9, y - 9, x + 9, y + 9), 180, 360, fill=c)
        for k in range(5): d.line((x, y, x - 8 + k * 4, y - 7), fill=tuple(max(0, v - 50) for v in c))
    # the bubbler's stone, and the glass's shine
    d.ellipse((96, sand_y(110) - 10, 126, sand_y(110) + 6), fill=(150, 150, 160) if not night else (50, 54, 66))
    shine = Image.new("L", (W, H), 0); ImageDraw.Draw(shine).polygon([(690, 40), (730, 40), (620, 300), (600, 300)], fill=22)
    img.paste((255, 255, 255), (0, 0), shine.filter(ImageFilter.GaussianBlur(6)))
    return img


class Fish:
    __slots__ = ("kind", "x", "y", "vx", "vy", "dir", "phase", "size", "speed", "tx", "ty", "rest", "z", "puff", "leader", "off", "full")

    def __init__(self, kind, rng):
        name, size, speed, (lo, hi), _, _ = KINDS[kind]
        self.kind, self.size, self.speed = kind, size * FISH_SCALE * rng.uniform(0.9, 1.1), speed * rng.uniform(0.85, 1.15)
        self.x, self.y = rng.uniform(80, W - 80), rng.uniform(lo, hi)
        self.vx, self.vy = rng.choice((-1, 1)) * self.speed * 0.5, 0.0
        self.dir = 1.0 if self.vx > 0 else -1.0
        self.phase = rng.uniform(0, 6.28)
        self.tx, self.ty = self.x, self.y
        self.rest = 0.0
        self.z = rng.uniform(0, 1)                 # (0 near the glass .. 1 at the back)
        self.puff = 0.0
        self.leader, self.off = None, (0.0, 0.0)
        self.full = 0.0                            # (eaten lately: not so keen on more food)


class App:
    def __init__(self):
        self.conf = appkit.read_conf(CONF)
        self.clock = appkit.Clock()
        self.rng = random.Random(int(os.environ["APP_SEED"])) if os.environ.get("APP_SEED") else random.Random()
        appkit.stop_splash()
        self.fx = Fx()
        self.touch = appkit.open_touch(DEVICE_CONF, "aquarium")
        self.presses = appkit.Presses(self.touch, self.clock)
        self.backlight = appkit.Backlight(DEVICE_CONF)
        self.fish = []
        for kind, (_, _, _, _, n, _) in KINDS.items():
            for i in range(n): self.fish.append(Fish(kind, self.rng))
        tetras = [f for f in self.fish if f.kind == 1]
        for f in tetras[1:]:
            f.leader = tetras[0]; f.off = (self.rng.uniform(-40, 40), self.rng.uniform(-22, 22))
            f.x, f.y = tetras[0].x + f.off[0], tetras[0].y + f.off[1]; f.z = tetras[0].z
        self.fish.sort(key=lambda f: -f.z)                                  # (drawn back to front)
        self.plants = []                                                    # (kind, x, height, phase, colour, in front?)
        for i in range(7):
            x = 40 + i * 118 + self.rng.uniform(-30, 30)
            self.plants.append((0 if i % 2 == 0 else 1, x, self.rng.uniform(150, 260) if i % 2 == 0 else self.rng.uniform(40, 70),
                                self.rng.uniform(0, 6), self.rng.choice(((48, 140, 64), (64, 160, 72), (38, 120, 80))), False))
        for x in (230, 600):
            self.plants.append((1, x + self.rng.uniform(-20, 20), self.rng.uniform(34, 52), self.rng.uniform(0, 6), (86, 176, 80), True))
        self.crab = {"x": 520.0, "vx": 0.0, "tx": 520.0, "phase": 0.0, "rest": 3.0, "claw": 0.0}
        self.bubbles, self.bubble_at = [], 0.0
        self.food = []
        self.info, self.info_at = None, -1e9
        self.night = None
        self.hold_shown = -1
        self.feed_at = self.clock.now() + self.rng.uniform(15, 40)
        self.card_at, self.card_i = self.clock.now() + 4, self.rng.randrange(8)
        self.puff_at = self.clock.now() + self.rng.uniform(*PUFF_EVERY)
        self.shown_min = None
        self.draw_tank()

    # -- settings, the light

    def facts_on(self): return self.conf.get("FACTS", "1") != "0"

    def is_night(self):
        if self.conf.get("LIGHT", "auto") == "on": return False
        h = time.localtime(self.clock.wall()).tm_hour
        return h >= 21 or h < 7

    def draw_tank(self):
        self.night = self.is_night()
        self.tank = tank_picture(self.night)
        self.fx.fx.aq_light(110 if self.night else 256)
        self.fx.blit(self.tank, 0, 0)
        self.fx.fx.aq_forget()
        self.shown_min = None; self.draw_top()

    def draw_top(self):
        """The time (top left) and the card (top right): over the tank's picture."""
        lt = time.localtime(self.clock.wall())
        img = self.tank.crop(CLOCK_BOX); d = ImageDraw.Draw(img)
        col = (24, 40, 60) if not self.night else (200, 214, 240)
        d.text((6, -6), "%d:%02d %s" % (lt.tm_hour % 12 or 12, lt.tm_min, "PM" if lt.tm_hour >= 12 else "AM"), font=font(54, True), fill=col)
        self.clock_img = img
        self.fx.blit(img, CLOCK_BOX[0], CLOCK_BOX[1])
        img = self.tank.crop(CARD)
        if self.info and self.clock.now() - self.info_at < INFO_SECS:
            d = ImageDraw.Draw(img, "RGBA")
            w, h = img.size
            head, body = self.info
            lines = wrap(d, body, font(13), w - 24)[:4]
            d.rounded_rectangle((0, 0, w - 1, 28 + 17 * len(lines)), radius=10, fill=(10, 24, 40, 190))
            d.text((12, 6), head.upper(), font=font(13, True), fill=GOLD)
            for i, l in enumerate(lines): d.text((12, 25 + i * 17), l, font=font(13), fill=(240, 246, 250))
        self.fx.blit(img, CARD[0], CARD[1])

    # -- the fish

    def pick_target(self, f):
        lo, hi = KINDS[f.kind][3]
        if self.night: lo, hi = max(lo, SAND - 120), SAND - 30
        f.tx = self.rng.uniform(60, W - 60); f.ty = self.rng.uniform(lo, hi)
        if self.rng.random() < 0.25: f.rest = self.rng.uniform(1, 4) * (2 if self.night else 1)

    def step_fish(self, f, dt):
        sp = f.speed * (0.35 if self.night else 1.0)
        # food: the nearest bit, if it's not too far and the fish isn't full
        target = None
        if self.food and f.full <= 0:
            fd = min(self.food, key=lambda p: (p["x"] - f.x) ** 2 + (p["y"] - f.y) ** 2)
            if math.hypot(fd["x"] - f.x, fd["y"] - f.y) < 420: target = fd
        if target:
            tx, ty = target["x"], target["y"]; sp *= 1.8; f.rest = 0
            mouth = f.x + f.size * 0.9 * (1 if f.dir > 0 else -1)
            if abs(mouth - tx) < f.size * 0.6 and abs(f.y - ty) < f.size * 0.5:
                self.food.remove(target); f.full = self.rng.uniform(2, 6)
        elif f.leader is not None:
            L = f.leader
            tx, ty = L.x + f.off[0] * (1 if L.dir > 0 else -1), L.y + f.off[1]
            sp *= 1.25
        else:
            if f.rest > 0:
                f.rest -= dt; f.vx *= 0.95; f.vy *= 0.95; tx, ty = f.x, f.y
            else:
                tx, ty = f.tx, f.ty
                if math.hypot(tx - f.x, ty - f.y) < 20: self.pick_target(f)
        f.full -= dt
        dx, dy = tx - f.x, ty - f.y
        dist = math.hypot(dx, dy)
        if dist > 1 and not (f.rest > 0 and f.leader is None and not target):
            want = min(sp, dist * 1.5)
            wx, wy = dx / dist * want, dy / dist * want * 0.7
            k = min(1.0, dt * (3.0 if target else 1.6))
            f.vx += (wx - f.vx) * k; f.vy += (wy - f.vy) * k
        # (keep apart a little, and inside the tank)
        for g in self.fish:
            if g is f or abs(g.x - f.x) > 30 or abs(g.y - f.y) > 20: continue
            if abs(g.z - f.z) < 0.25:
                f.vx += (f.x - g.x) * dt * 1.5; f.vy += (f.y - g.y) * dt * 1.5
        f.x += f.vx * dt; f.y += f.vy * dt
        f.x = max(30.0, min(W - 30.0, f.x)); f.y = max(SURFACE + 20.0, min(SAND - 14.0 - f.size * 0.5, f.y))
        if abs(f.vx) > 3: f.dir += ((1 if f.vx > 0 else -1) - f.dir) * min(1.0, dt * 4)
        f.phase += dt * (3 + abs(f.vx) * 0.18 + abs(f.vy) * 0.1)
        f.puff = max(0.0, f.puff - dt * 0.2)                       # (a puffed-up pufferfish goes down again over 5 s)

    def step_crab(self, dt):
        c = self.crab
        if c["rest"] > 0:
            c["rest"] -= dt
            c["claw"] = 0.5 + 0.5 * math.sin(self.clock.now() * 3) if c["rest"] < 1.5 else 0.0
            if c["rest"] <= 0: c["tx"] = self.rng.uniform(160, W - 160)
            return
        d = c["tx"] - c["x"]
        if abs(d) < 3: c["rest"] = self.rng.uniform(3, 9); return
        v = (1 if d > 0 else -1) * (9 if self.night else 22)
        c["x"] += v * dt; c["phase"] += dt * 9

    def step_bubbles(self, dt):
        self.bubble_at += dt
        while self.bubble_at > 0.16:
            self.bubble_at -= 0.16
            self.bubbles.append([111 + self.rng.uniform(-4, 4), sand_y(110) - 8, self.rng.uniform(1.8, 4.5), self.rng.uniform(0, 6)])
        for b in self.bubbles:
            b[1] -= dt * (50 + b[2] * 8); b[3] += dt * 5; b[0] += math.sin(b[3]) * dt * 12
        self.bubbles = [b for b in self.bubbles if b[1] > SURFACE + 2]

    def step_food(self, dt):
        for p in self.food:
            if p["float"] > 0: p["float"] -= dt; p["x"] += math.sin(self.clock.now() * 2 + p["w"]) * dt * 3
            elif p["y"] < sand_y(p["x"]) - 3:
                p["y"] += dt * 16; p["x"] += math.sin(self.clock.now() * 1.7 + p["w"]) * dt * 8
            else: p["age"] += dt
        self.food = [p for p in self.food if p["age"] < 25]

    # -- what happens by itself

    def happenings(self):
        """Feeding time, a fish's card, the pufferfish puffing up: now and then, on their own."""
        now = self.clock.now()
        if now >= self.feed_at:
            self.feed_at = now + self.rng.uniform(*FEED_EVERY)
            x = self.rng.uniform(170, CARD[0] - 50)                 # (clear of the card: food floats at the top)
            for _ in range(9):                                     # (a pinch of food, sprinkled on the water)
                self.food.append({"x": x + self.rng.uniform(-30, 30), "y": SURFACE + self.rng.uniform(0, 5), "float": self.rng.uniform(0.6, 2.0),
                                  "w": self.rng.uniform(0, 6), "age": 0.0, "rgb": self.rng.choice(FOODS)})
            self.food = self.food[-40:]
            self.info, self.info_at = ("Feeding time", "A pinch of food on the water: watch the fish race for it." if self.facts_on() else ""), now
            self.card_at = now + CARD_EVERY; self.draw_top()
        elif now >= self.card_at:
            self.card_at = now + CARD_EVERY
            kinds = sorted(set(f.kind for f in self.fish)) + ["crab"]
            k = kinds[self.card_i % len(kinds)]; self.card_i += 1
            name, fact = CRAB_FACT if k == "crab" else (KINDS[k][0], KINDS[k][5])
            self.info, self.info_at = (name, fact if self.facts_on() else "Look for it in the tank."), now
            self.draw_top()
        if now >= self.puff_at:
            self.puff_at = now + self.rng.uniform(*PUFF_EVERY)
            for f in self.fish:
                if f.kind == 5: f.puff = 1.0

    def settings(self):
        def show(img): self.fx.blit(img, 0, 0)
        def light_tap():
            v = "on" if self.conf.get("LIGHT", "auto") == "auto" else "auto"; self.conf["LIGHT"] = v; appkit.write_conf_value(CONF, "LIGHT", v)
        def facts_tap():
            v = "0" if self.facts_on() else "1"; self.conf["FACTS"] = v; appkit.write_conf_value(CONF, "FACTS", v)
        appkit.settings_loop(show, self.touch, self.clock,
                             [("light", lambda: "Light: %s" % LIGHT_LABELS[self.conf.get("LIGHT", "auto") if self.conf.get("LIGHT") in LIGHT_LABELS else "auto"], light_tap),
                              ("facts", lambda: "Fish facts: %s" % ("On" if self.facts_on() else "Off"), facts_tap)],
                             PICKER, DEVICE, GOLD, GOLD_TEXT)
        self.draw_tank()

    def draw_hold(self, k):
        fill = int(round((HOLD_BAR[2] - HOLD_BAR[0]) * k)) if k > 0 else -1
        if fill == self.hold_shown: return
        self.hold_shown = fill
        box = (HOLD_BAR[0] - CLOCK_BOX[0], HOLD_BAR[1] - CLOCK_BOX[1], HOLD_BAR[2] - CLOCK_BOX[0], HOLD_BAR[3] - CLOCK_BOX[1])
        self.fx.blit(appkit.hold_bar(self.clock_img, box, k), HOLD_BAR[0], HOLD_BAR[1])

    # -- running

    def draw_frame(self):
        fx = self.fx.fx; t = self.clock.now()
        fx.aq_clear()
        for kind, x, h, ph, col, front in self.plants:
            if not front: fx.aq_item(1, kind, x, sand_y(x) + 4, h, 0, ph, 0, rgb32(col), 40)
        c = self.crab
        fx.aq_item(2, 0, c["x"], sand_y(c["x"]) - 8, 13, 0, c["phase"], c["claw"], 0, 0)
        for f in self.fish:
            fx.aq_item(0, f.kind, f.x, f.y, f.size * (1.0 - 0.18 * f.z), f.dir, f.phase, f.puff, 0, int(f.z * 200))
        for p in self.food: fx.aq_item(4, 0, p["x"], p["y"], 2.2, 0, 0, 0, rgb32(p["rgb"]), 0)
        for b in self.bubbles: fx.aq_item(3, 0, b[0], b[1], b[2], 0, 0, 0, 0, 0)
        for kind, x, h, ph, col, front in self.plants:
            if front: fx.aq_item(1, kind, x, sand_y(x) + 6, h, 0, ph, 0, rgb32(col), 0)
        fx.aq_frame(t)

    def run(self):
        frame = 1.0 / FPS
        while True:
            t0 = self.clock.now()
            if SIM and self.clock.t >= SIM: break
            for ev in self.presses.poll():
                if ev[0] == "hold": self.draw_hold(0); self.settings()
            self.draw_hold(self.presses.hold_frac())
            for f in self.fish: self.step_fish(f, frame)
            self.step_crab(frame); self.step_bubbles(frame); self.step_food(frame)
            self.happenings()
            lt = time.localtime(self.clock.wall())
            if self.is_night() != self.night: self.draw_tank()
            if (lt.tm_hour, lt.tm_min) != self.shown_min: self.shown_min = (lt.tm_hour, lt.tm_min); self.draw_top()
            if self.info and self.clock.now() - self.info_at >= INFO_SECS: self.info = None; self.draw_top()
            self.draw_frame()
            if not SIM: self.backlight.update(self.clock.now())
            if SIM: self.clock.advance(frame)
            else:
                dt = frame - (time.monotonic() - t0)
                if dt > 0: time.sleep(dt)


def main():
    import signal
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(0))
    App().run()


if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: sys.exit(0)
