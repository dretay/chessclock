"""Marble run: a marble machine to watch. Fourteen glass marbles roll down wooden ramps, clatter down
staircases, hop over bumps, leap gaps and ring brass bells on the way down, then ride the screw lift on
the right back up to the top, round and round. Every few minutes the machine rebuilds itself: the lift
stops, the marbles gather in the trough, the old track slides away and a new one slides in (each new
track is tested first, off the screen, with a marble of its own: one that sticks isn't used).

The physics (fx/marblefx.c) is in C: each marble falls, rolls and bounces off the track and the others.

It's hands off: taps do nothing. Press and hold two seconds for Settings (how often a new track, facts;
Device settings, Apps).

On a desktop (tools/snap.py):
  MARBLE_FB     the screen: /dev/fb0, or a plain file (800x480 XRGB)
  MARBLE_LIB    fx/libmarblefx.so (.dylib on a Mac)
  and appkit's APP_FONTS, APP_SIM, APP_NOW, APP_SEED
"""
import ctypes, os, random, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import appkit                                                   # noqa: E402
from appkit import W, H, SIM, font, wrap                        # noqa: E402
SYSTEM, DATA, PICKER, DEVICE = appkit.paths(HERE)

from PIL import Image, ImageDraw                                 # noqa: E402

CONF = os.path.join(DATA, "marbles.conf")
DEVICE_CONF = os.path.join(os.path.dirname(os.path.abspath(DATA)), "device.conf")

FPS = 25
SUBSTEPS = 6
R = 10.5                                         # a marble's radius
LEFT_WALL, RIGHT_WALL = 22.0, 746.0              # the walls the marbles drop down beside
LIFT = (752, 778, 52, 460)                       # the lift's tube: x0, x1, top, bottom
TURN_CLEARANCE = 61.0                           # room for two marbles at the turn
TOP_Y = 102.0                                     # the first ramp's start
LAST_Y = 392.0                                   # the last level must end above this
TRACK_TOP = 40                                   # top of the artwork that slides with the track
TROUGH = ((24, 424), (744, 456))
HEAD = (10, 6, 400, 90)
CARD = (408, 6, 744, 82)                         # (3 lines of text fit: the first ramp starts just below)
HOLD_BAR = (18, 84, 178, 87)
ORANGE, ORANGE_TEXT = (240, 150, 50), (30, 16, 4)
EVERY = {"3": 180, "5": 300, "10": 600}
EVERY_LABELS = {"3": "Every 3 minutes", "5": "Every 5 minutes", "10": "Every 10 minutes"}
COLOURS = [(220, 40, 40), (40, 100, 220), (40, 170, 70), (250, 200, 30), (150, 60, 200), (250, 120, 20), (20, 170, 170),
           (240, 100, 170), (240, 240, 240), (60, 60, 70), (140, 210, 60), (100, 60, 30), (90, 200, 240), (200, 30, 110)]
FACTS = [
    "A marble rolling downhill turns its height into speed. The higher it starts, the faster it can go.",
    "Gravity pulls everything down at the same rate: a heavy marble and a light one fall side by side.",
    "Marbles used to be made of clay or stone. Glass marbles came later, and the swirls are coloured glass twisted in.",
    "When one marble hits another head-on, the first can stop dead and the second rolls off at its speed.",
    "The lift is an Archimedes screw: a twisting screw that pushes things up a tube as it turns. It was invented over 2,000 years ago.",
    "A marble on a bumpy ramp hops: its speed carries it up and over the bump, and it flies a little.",
    "Friction slows things down. Without it a marble would roll for ever.",
    "Some marble machines are as big as a room, with thousands of marbles going round at once.",
    "A staircase slows a marble down: every step takes some of its speed away.",
]


class Part(ctypes.Structure):
    """The native track renderer uses the same coordinates as the solver."""
    _fields_ = [("kind", ctypes.c_int)] + [(k, ctypes.c_float) for k in "abcd"]


def make_track(rng):
    """A machine: levels down the board, left and right in turn, each a kind of piece; the drops between
    them beside the walls, some with bells in. [(kind, data)]: ("rail", x0, y0, x1, y1), ("wall", ...),
    ("bump", x, y, r), ("bell", x, y, r), ("bend", x, y, direction); and its levels' kinds."""
    parts, kinds = [], []
    n = rng.choice((4, 4, 5))
    drop = 30.0
    share = (LAST_Y - TOP_Y) / n - drop                           # (each level's own fall)
    y = TOP_Y; d = -1
    for i in range(n):
        kind = rng.choice(("ramp", "bumps", "steps", "jump")) if i else rng.choice(("ramp", "bumps"))
        xs, xe = (RIGHT_WALL, LEFT_WALL + TURN_CLEARANCE) if d < 0 else (LEFT_WALL, RIGHT_WALL - TURN_CLEARANCE)
        span = abs(xe - xs)
        if kind == "steps":
            k = max(3, min(6, int(share / 11))); fall = share / k; run = span / k
            tilt = min(fall * 0.8, run * 0.045)                    # (each step tilted a little, so a marble keeps rolling)
            for j in range(k):
                x0 = xs + d * j * run; x1 = x0 + d * run
                y0 = y + j * fall
                parts.append(("rail", x0, y0, x1, y0 + tilt))
            ye = y + share
        elif kind == "jump":
            g0 = rng.uniform(0.45, 0.6); gap = rng.uniform(34, 48)
            slope = (share - 14) / (span - gap)
            xm = xs + d * span * g0; ym = y + abs(xm - xs) * slope
            parts.append(("rail", xs, y, xm, ym))
            x2 = xm + d * gap; y2 = ym + 14
            ye = y2 + abs(xe - x2) * slope
            parts.append(("rail", x2, y2, xe, ye))
        else:
            ye = y + share
            parts.append(("rail", xs, y, xe, ye))
            if kind == "bumps":
                for k in range(rng.choice((2, 3))):
                    t = 0.3 + k * 0.22 + rng.uniform(-0.03, 0.03)
                    bx = xs + (xe - xs) * t; by = y + (ye - y) * t
                    parts.append(("bump", bx, by - 0.65, 4.0))
        kinds.append(kind)
        # the end: a wall the marble hits, down beside the drop to the next level (or the trough)
        wx = LEFT_WALL if d < 0 else RIGHT_WALL
        parts.append(("wall", wx, ye - 46, wx, ye + drop + 2 if i < n - 1 else TROUGH[0][1] + 6))
        if i < n - 1: parts.append(("bend", wx, ye + drop, -d))
        if rng.random() < 0.6:                                     # (a bell on the wall, where a marble off the end hits it)
            parts.append(("bell", wx + (8.5 if d < 0 else -8.5), ye - 9, 5.0))
        y = ye + drop; d = -d
    return parts, kinds


class App:
    def __init__(self):
        self.conf = appkit.read_conf(CONF)
        self.clock = appkit.Clock()
        self.rng = random.Random(int(os.environ["APP_SEED"])) if os.environ.get("APP_SEED") else random.Random()
        appkit.stop_splash()
        self.fx = appkit.KFx(HERE, "marblefx", "MARBLE")
        f = self.fx.f; F, I, U = ctypes.c_float, ctypes.c_int, ctypes.c_uint32
        for fn, args, res in (("mfx_seg", [F, F, F, F, F, F], None), ("mfx_pin", [F, F, F, F], I), ("mfx_lift", [F] * 8, None),
                              ("mfx_bump", [F, F, F], None), ("mfx_bend", [F, F, F], None),
                              ("mfx_lift_on", [I], None), ("mfx_marbles", [I], None), ("mfx_marble", [I, F, F, F, U, I], None),
                              ("mfx_get", [I, I], F), ("mfx_chime", [I], None), ("mfx_slide", [F, I], None),
                              ("mfx_step", [F, I], None), ("mfx_test", [F, F], F),
                              ("mfx_laps", [], I), ("mfx_clear", [], None), ("mfx_prime", [], None), ("mfx_draw", [ctypes.c_double], None),
                              ("mfx_art", [ctypes.c_void_p, ctypes.c_void_p, I, I, I, ctypes.POINTER(Part), I], None)):
            getattr(f, fn).argtypes = args
            getattr(f, fn).restype = res
        self.touch = appkit.open_touch(DEVICE_CONF, "marbles")
        self.presses = appkit.Presses(self.touch, self.clock)
        self.backlight = appkit.Backlight(DEVICE_CONF)
        f.mfx_lift(LIFT[0] + 13, LIFT[3] - 14, LIFT[2] + 28, 70, 732, 85, 712, 420)
        f.mfx_marbles(len(COLOURS))
        for i, c in enumerate(COLOURS):
            f.mfx_marble(i, 120 + i * 40, 400 - i * 2, R, appkit.rgb32(c), 0)
        self.board = self.board_picture()
        self.track_no = 0; self.track = None; self.kinds = []
        self.phase, self.phase_at = "run", self.clock.now()
        self.slide = None
        self.shown = None; self.hold_shown = -1
        self.fact_i, self.fact_at = 0, self.clock.now()
        self.facts = appkit.Shuffle(len(FACTS), self.rng); self.fact_no = self.facts.next()       # (in a random order)
        self.new_track(); self.use_track()
        f.mfx_lift_on(1); f.mfx_prime()

    def every(self): return EVERY.get(self.conf.get("EVERY", "5"), 300)

    # -- tracks: made, tested, used

    def fixed(self):
        """The parts that are always there: the trough, its ends, the guard at the top of the lift."""
        (x0, y0), (x1, y1) = TROUGH
        return [("rail", x0, y0, x1, y1), ("wall", x0, y0 - 60, x0, y0 + 4), ("wall", x1, y1 - 46, x1, y1 + 4),
                ("wall", RIGHT_WALL, 58, RIGHT_WALL, TOP_Y + 2)]

    def load_colliders(self, parts):
        f = self.fx.f
        f.mfx_clear()
        self.bells = []
        for p in self.fixed() + (parts or []):
            if p[0] in ("rail", "wall"): f.mfx_seg(p[1], p[2], p[3], p[4], 3.5, 0.2 if p[0] == "rail" else 0.35)
            elif p[0] == "bend": f.mfx_bend(*p[1:])
            elif p[0] == "bump": f.mfx_bump(*p[1:])
            elif p[0] == "bell": self.bells.append(f.mfx_pin(p[1], p[2], p[3], 0.55))

    def new_track(self):
        """A new machine, tested: the first of up to 12 tries a marble gets down in good time."""
        f = self.fx.f
        for _ in range(12):
            t = make_track(self.rng)
            if not t: continue
            self.load_colliders(t[0])
            secs = f.mfx_test(40.0, TROUGH[0][1] - 20)
            if 4 < secs < 32: self.next = t; return
        y = TOP_Y; parts = []; d = -1                                     # (all plain ramps: always works)
        for i in range(4):
            xs, xe = (RIGHT_WALL, LEFT_WALL + TURN_CLEARANCE) if d < 0 else (LEFT_WALL, RIGHT_WALL - TURN_CLEARANCE)
            ye = y + abs(xe - xs) * 0.06; parts.append(("rail", xs, y, xe, ye))
            wx = LEFT_WALL if d < 0 else RIGHT_WALL; parts.append(("wall", wx, ye - 46, wx, ye + 4)); y = ye + 36; d = -d
        self.next = (parts, ["ramp"] * 4)

    def use_track(self):
        self.track, self.kinds = self.next; self.next = None
        self.track_no += 1
        self.load_colliders(self.track)
        self.bg = self.board.copy()
        layer = self.track_layer(self.track)
        self.bg.paste(layer, (0, TRACK_TOP), layer)
        self.fx.blit(self.bg, 0, 0); self.shown = None

    # -- pictures

    def artwork(self, parts, w, h, top):
        kinds = ("rail", "wall", "bump", "bell", "bend")
        geometry = (Part * len(parts))(*(Part(kinds.index(kind), *coords) for kind, *coords in parts))
        pixels = ctypes.create_string_buffer(w * h * 4)
        alpha = ctypes.create_string_buffer(w * h) if top else None
        self.fx.f.mfx_art(pixels, alpha, w, h, top, geometry, len(parts))
        img = Image.frombytes("RGB", (w, h), pixels.raw, "raw", "BGRX")
        if alpha is not None:
            img.putalpha(Image.frombytes("L", (w, h), alpha.raw))
        return img

    def board_picture(self):
        return self.artwork(self.fixed(), W, H, 0)

    def track_layer(self, parts):
        return self.artwork(parts, int(RIGHT_WALL) + 12, int(LAST_Y) + 70 - TRACK_TOP, TRACK_TOP)

    # -- the top

    def draw_top(self):
        lt = time.localtime(self.clock.wall()); now = self.clock.now()
        if now - self.fact_at > 30:
            self.fact_i += 1; self.fact_at = now
            if self.fact_i % 2: self.fact_no = self.facts.next()
        laps = self.fx.f.mfx_laps()
        key = (lt.tm_hour, lt.tm_min, self.track_no, laps, self.fact_i, self.phase)
        if key == self.shown: return
        self.shown = key
        img = self.bg.crop(HEAD); d = ImageDraw.Draw(img)
        d.text((24, 0), "%d:%02d %s" % (lt.tm_hour % 12 or 12, lt.tm_min, "PM" if lt.tm_hour >= 12 else "AM"), font=font(48, True), fill=(21, 38, 49))
        d.text((25, 47), "Marble Run   ·   %d trip%s round" % (laps, "" if laps == 1 else "s"), font=font(13, True), fill=(112, 65, 26))
        self.head_img = img
        self.fx.blit(img, HEAD[0], HEAD[1])
        img = self.bg.crop(CARD); d = ImageDraw.Draw(img, "RGBA")
        if self.phase != "run": head, body = "NEW TRACK", "The lift stops, the marbles gather at the bottom, and the machine builds itself a new track."
        elif self.conf.get("FACTS", "1") != "0" and self.fact_i % 2: head, body = "MARBLE FACT", FACTS[self.fact_no]
        else:
            names = {"ramp": "a ramp", "bumps": "a bumpy ramp", "steps": "a staircase", "jump": "a jump"}
            head = "TRACK NO. %d" % self.track_no
            body = "Top to bottom: " + ", ".join(names[k] for k in self.kinds) + (", and %d bell%s to ring." % (len(self.bells), "" if len(self.bells) == 1 else "s") if self.bells else ".")
        lines = wrap(d, body, font(13), img.width - 42)[:3]
        y = 3 + (3 - len(lines)) * 6
        d.text((16, y), head, font=font(13, True), fill=(255, 207, 114))
        for i, line in enumerate(lines):
            d.text((16, y + 16 + i * 15), line, font=font(13), fill=(255, 245, 222))
        self.fx.blit(img, CARD[0], CARD[1])

    def draw_hold(self, k):
        fill = int(round((HOLD_BAR[2] - HOLD_BAR[0]) * k)) if k > 0 else -1
        if fill == self.hold_shown: return
        self.hold_shown = fill
        box = (HOLD_BAR[0] - HEAD[0], HOLD_BAR[1] - HEAD[1], HOLD_BAR[2] - HEAD[0], HOLD_BAR[3] - HEAD[1])
        self.fx.blit(appkit.hold_bar(self.head_img, box, k), HOLD_BAR[0], HOLD_BAR[1])

    # -- each frame

    def step(self, dt):
        f = self.fx.f; now = self.clock.now()
        el = now - self.phase_at
        if self.phase == "run" and el > self.every():
            self.phase, self.phase_at = "drain", now; f.mfx_lift_on(0); self.new_track(); self.load_colliders(self.track)
        elif self.phase == "drain":
            gathered = all(f.mfx_get(i, 1) > LAST_Y + 15 and f.mfx_get(i, 2) == 0 for i in range(len(COLOURS)))
            if gathered or el > 40:
                self.phase, self.phase_at = "out", now
                self.slide = self.track_layer(self.track)
                self.load_colliders([])
                self.bg = self.board.copy(); self.fx.blit(self.bg, 0, 0); self.shown = None
                self.fx.sprite(0, self.slide)
        elif self.phase == "out" and el > 1.6:
            self.phase, self.phase_at = "in", now
            self.slide = self.track_layer(self.next[0]); self.fx.sprite(0, self.slide)
        elif self.phase == "in" and el > 1.8:
            self.phase, self.phase_at = "run", now; self.use_track(); f.mfx_lift_on(1)
        f.mfx_step(dt, SUBSTEPS)
        self.draw_top()
        self.draw()

    def draw(self):
        fx = self.fx; f = fx.f; now = self.clock.now()
        fx.clear()
        if self.phase in ("out", "in"):
            k = min(1.0, (now - self.phase_at) / (1.6 if self.phase == "out" else 1.8)); k = k * k * (3 - 2 * k)
            dx = -k * (RIGHT_WALL + 20) if self.phase == "out" else (1 - k) * (W + 20)
            f.mfx_slide(dx, TRACK_TOP)
        for pid in self.bells: f.mfx_chime(pid)
        f.mfx_draw(self.clock.wall())
        fx.frame()

    def settings(self):
        def every_tap():
            order = list(EVERY); cur = self.conf.get("EVERY", "5")
            v = order[(order.index(cur) + 1) % len(order)] if cur in order else "5"; self.conf["EVERY"] = v; appkit.write_conf_value(CONF, "EVERY", v)
        def facts_tap():
            v = "0" if self.conf.get("FACTS", "1") != "0" else "1"; self.conf["FACTS"] = v; appkit.write_conf_value(CONF, "FACTS", v)
        appkit.settings_loop(self.fx.page, self.touch, self.clock,
                             [("every", lambda: "A new track: %s" % EVERY_LABELS[self.conf.get("EVERY", "5") if self.conf.get("EVERY") in EVERY else "5"], every_tap),
                              ("facts", lambda: "Marble facts: %s" % ("On" if self.conf.get("FACTS", "1") != "0" else "Off"), facts_tap)],
                             PICKER, DEVICE, ORANGE, ORANGE_TEXT)
        self.fx.blit(self.bg, 0, 0, to_screen=True); self.fx.forget(); self.shown = None

    def run(self):
        self.fx.blit(self.bg, 0, 0, to_screen=True)
        appkit.hands_off_loop(self.clock, self.presses, self.backlight, FPS, self.step, self.settings, self.draw_hold)


def main():
    import signal
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(0))
    App().run()


if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: sys.exit(0)
