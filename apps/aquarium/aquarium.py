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

from PIL import Image, ImageDraw                    # noqa: E402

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
FISH_SCALE = 1.86                                # (the sizes below are for a 4.3" screen; this one's 5")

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
FOODS = [(214, 125, 39), (180, 90, 60), (226, 190, 100), (120, 150, 60)]
LIGHT_LABELS = {"auto": "By the time of day", "on": "Always on"}


def rgb32(c): return (c[0] << 16) | (c[1] << 8) | c[2]


class Fx:
    def __init__(self):
        lib = os.environ.get("AQUA_LIB") or os.path.join(HERE, "fx", "libaquafx.so")
        fx = self.fx = ctypes.CDLL(lib)
        F, I, U = ctypes.c_float, ctypes.c_int, ctypes.c_uint32
        fx.aq_layout.argtypes = [ctypes.c_void_p, I]
        fx.aq_panels.argtypes = [I, I]
        fx.aq_assets.argtypes = [ctypes.c_char_p, I]
        fx.aq_tank.argtypes = [ctypes.c_void_p, I]
        fx.aq_swim.argtypes = [I, F, F, F, F, F, F, I, F]
        with open(os.path.join(HERE, "fx", "lagoon.bin"), "rb") as fp:
            textures = self.textures = fp.read()
        if fx.aq_assets(textures, len(textures)):
            raise RuntimeError("Could not load aquarium textures")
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


class Fish:
    __slots__ = ("kind", "x", "y", "vx", "vy", "dir", "heading", "travel", "phase", "size", "speed", "tx", "ty", "rest", "z", "puff", "leader", "off", "full")

    def __init__(self, kind, rng):
        name, size, speed, (lo, hi), _, _ = KINDS[kind]
        self.kind, self.size, self.speed = kind, size * FISH_SCALE * rng.uniform(0.9, 1.1), speed * rng.uniform(0.85, 1.15)
        self.x, self.y = rng.uniform(95, W - 95), rng.uniform(max(lo, 123), hi)
        self.vx, self.vy = rng.choice((-1, 1)) * self.speed * 0.5, 0.0
        self.heading = self.dir = 1.0 if self.vx > 0 else -1.0
        self.travel = 0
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
        leaders = [f for f in self.fish if f.kind != 1 or f is tetras[0]]
        positions = ((ctypes.c_float * 3) * len(leaders))(*[(f.x, f.y, f.kind) for f in leaders])
        self.fx.fx.aq_layout(positions, len(leaders))
        for f, (x, y, _) in zip(leaders, positions):
            f.x = f.tx = x
            f.y = f.ty = y
        for j, f in enumerate(tetras[1:], 1):
            f.leader = tetras[0]
            f.heading = f.dir = f.leader.dir
            f.vx = f.leader.vx
            f.off = (32 * math.sqrt(j) * math.cos(j * 2.4) + self.rng.uniform(-5, 5),
                     15 * math.sqrt(j) * math.sin(j * 2.4) + self.rng.uniform(-3, 3))
            f.x, f.y = tetras[0].x + f.off[0], tetras[0].y + f.off[1]; f.z = tetras[0].z
        self.fish.sort(key=lambda f: -f.z)                                  # (drawn back to front)
        self.plants = []                                                    # (kind, x, height, phase, colour, in front?)
        for i in range(7):
            x = (27, 146, 87, 567, 671, 626, 768)[i] + self.rng.uniform(-8, 8)
            self.plants.append((0 if i % 2 == 0 else 1, x, self.rng.uniform(86, 159) if i % 2 == 0 else self.rng.uniform(25, 39),
                                self.rng.uniform(0, 6), self.rng.choice(((66, 117, 35), (80, 126, 38), (38, 123, 80))), False))
        for x in (141, 660):
            self.plants.append((1, x + self.rng.uniform(-20, 20), self.rng.uniform(34, 52), self.rng.uniform(0, 6), (84, 130, 41), True))
        self.crab = {"x": 520.0, "vx": 0.0, "tx": 520.0, "phase": 0.0, "rest": 3.0, "claw": 0.0}
        self.bubbles, self.bubble_at = [], 0.0
        self.food = []
        self.info, self.info_at = None, -1e9
        self.night = None
        self.hold_shown = -1
        self.scene_start = self.clock.now()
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
        buf = ctypes.create_string_buffer(W * H * 4)
        self.fx.fx.aq_tank(buf, self.night)
        self.tank = Image.frombytes("RGB", (W, H), buf.raw, "raw", "BGRX")
        self.fx.fx.aq_light(110 if self.night else 256)
        self.fx.blit(self.tank, 0, 0)
        self.fx.fx.aq_forget()
        self.shown_min = None; self.draw_top()

    def draw_top(self):
        """The time (top left) and the card (top right): over the tank's picture."""
        lt = time.localtime(self.clock.wall())
        img = self.tank.crop(CLOCK_BOX); d = ImageDraw.Draw(img, "RGBA")
        stamp = "%d:%02d" % (lt.tm_hour % 12 or 12, lt.tm_min)
        digits = font(46, True)
        units, height = 19 + int(d.textlength(stamp, font=digits)), 0
        d.rounded_rectangle((0, 3, units + 43, 60), radius=12, fill=(2, 23, 42, 153))
        d.text((10, 3), stamp, font=digits, fill=(200, 214, 240) if self.night else (241, 252, 255))
        d.text((units, 29), "PM" if lt.tm_hour >= 12 else "AM", font=font(17, True), fill=(182, 237, 252))
        self.clock_img = img
        self.fx.blit(img, CLOCK_BOX[0], CLOCK_BOX[1])
        img = self.tank.crop(CARD)
        if self.info and self.clock.now() - self.info_at < INFO_SECS:
            d = ImageDraw.Draw(img, "RGBA")
            w, h = img.size
            head, body = self.info
            lines = wrap(d, body, font(13), w - 24)[:4]
            height = 29 + 17 * len(lines)
            d.rounded_rectangle((0, 0, w - 1, height - 1), radius=10, fill=(3, 23, 41, 216))
            d.text((12, 6), head.upper(), font=font(13, True), fill=GOLD)
            for i, l in enumerate(lines): d.text((12, 25 + i * 17), l, font=font(13), fill=(240, 246, 250))
        self.fx.fx.aq_panels(units + 44, min(height, img.height))
        self.fx.blit(img, CARD[0], CARD[1])

    # -- the fish

    def pick_target(self, f):
        lo, hi = KINDS[f.kind][3]
        if self.night: lo, hi = max(lo, SAND - 120), SAND - 30
        f.travel = 0
        pad = 156 if f.kind == 1 else 85
        f.tx = self.rng.uniform(pad, W - pad); f.ty = self.rng.uniform(max(lo, 117), hi)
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
            tx = L.x + f.off[0] + L.vx * .36 + 6 * math.sin(f.phase * .26)
            ty = L.y + f.off[1] + L.vy * .24 + 3 * math.sin(f.phase * .31)
            sp *= 1.25
        else:
            if f.rest > 0:
                f.rest -= dt; f.vx *= 0.95; f.vy *= 0.95; tx, ty = f.x, f.y
            else:
                tx, ty = f.tx, f.ty
                f.travel += dt
                if math.hypot(tx - f.x, ty - f.y) < 20 or f.travel > (22 if self.night else 12): self.pick_target(f)
        f.full -= dt
        dx, dy = tx - f.x, ty - f.y
        dist = math.hypot(dx, dy)
        if dist > 1 and not (f.rest > 0 and f.leader is None and not target):
            want = min(sp, dist * 1.5)
            wx, wy = dx / dist * want, dy / dist * want * 0.7
            k = min(1.0, dt * (3.0 if target else 1.6))
            f.vx += (wx - f.vx) * k; f.vy += (wy - f.vy) * k
        for g in self.fish:
            ax, ay = f.x - g.x, f.y - g.y
            if g is f or abs(ax) > 152 or abs(ay) > 119: continue
            school = g.kind == f.kind == 1
            space = (f.size + g.size) * (1.16 if school else 1.61)
            height = .42 if school else .92 if 2 in (f.kind, g.kind) else .70
            d = math.hypot(ax, ay / height) / space
            if not .0001 <= d < 1: continue
            force = (1 - d) * (1 - .65 * abs(f.z - g.z)) * (8 if school else 3.4) / d
            if target: force *= .28
            if f.kind != 1 and g.kind == 1: force *= .22
            f.vx += ax * force * dt
            f.vy += ay * force * dt
        edge = min(1, max(0, max(294 - f.x, f.x - 389) / 69))
        ceiling = 54 + edge * (54 + f.size * (1.14 if f.kind == 2 else .7))
        if target is None: ceiling = max(ceiling, 98)
        if f.y < ceiling: f.vy += (ceiling - f.y) * dt * 3.5
        f.x += f.vx * dt; f.y += f.vy * dt
        pad = 26 if f.kind == 1 else 61
        f.x = max(pad, min(W - pad, f.x))
        f.y = max(SURFACE + 20, min(SAND - 16 - f.size * (1.22 if f.kind == 2 else .53), f.y))
        if abs(f.vx) > 3: f.heading = 1 if f.vx > 0 else -1
        turn = dt * (4.8 if f.kind == 1 else 3)
        f.dir += min(turn, max(-turn, f.heading - f.dir))
        f.phase += dt * (2.6 + abs(f.vx) * .15 + abs(f.vy) * .09)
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
            x = self.rng.uniform(317, CARD[0] - 67)                 # (clear of the card: food floats at the top)
            for _ in range(9):                                     # (a pinch of food, sprinkled on the water)
                self.food.append({"x": x + self.rng.uniform(-48, 48), "y": SURFACE + self.rng.uniform(0, 5), "float": self.rng.uniform(0.6, 2.0),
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
        fx.aq_item(2, 0, c["x"], sand_y(c["x"]) + 8, 16, 0, c["phase"], c["claw"], 0, 0)
        for f in self.fish:
            fx.aq_swim(f.kind, f.x, f.y, f.size * (1.0 - 0.18 * f.z), f.dir, f.phase, f.puff, int(f.z * 200), f.vy)
        for p in self.food: fx.aq_item(4, 0, p["x"], p["y"], 2.2, 0, 0, 0, rgb32(p["rgb"]), 0)
        for b in self.bubbles: fx.aq_item(3, 0, b[0], b[1], b[2], 0, 0, 0, 0, 0)
        for kind, x, h, ph, col, front in self.plants:
            if front: fx.aq_item(1, kind, x, sand_y(x) + 6, h, 0, ph, 0, rgb32(col), 0)
        fx.aq_frame(t - self.scene_start)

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
