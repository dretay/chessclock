"""Origami: paper models folded step by step on the screen, with what to do at each step, slowly
enough to fold along.

The left of the screen is the paper on a cutting mat, folding (drawn by fx/origamifx.c, from
paper.py's pieces); the right is the step: which step it is, what to do, and dots for the steps. It
plays by itself, hands off, a model at a time (models.py: a dog, a cat, a cup, a paper plane), then
the next; taps do nothing. Press and hold two seconds for Settings (which models, speed; Device settings, Apps).

On a desktop (tools/snap.py):
  ORIGAMI_FB      the screen: /dev/fb0, or a plain file (800x480 XRGB)
  ORIGAMI_LIB     fx/liborigamifx.so (.dylib on a Mac)
  and appkit's APP_FONTS, APP_SIM, APP_NOW
"""
import ctypes, math, os, random, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import appkit                                                   # noqa: E402
from appkit import W, H, SIM, font, wrap                        # noqa: E402
SYSTEM, DATA, PICKER, DEVICE = appkit.paths(HERE)

from PIL import Image, ImageDraw                                # noqa: E402
import paper, models                                            # noqa: E402

CONF = os.path.join(DATA, "origami.conf")
DEVICE_CONF = os.path.join(os.path.dirname(os.path.abspath(DATA)), "device.conf")

# the layout: the mat and the paper on the left, the step's panel on the right
MAT = (14, 14, 466, 466)
PAPER_CX, PAPER_CY, SCALE = 240, 252, 148.0
CLOCK_AT = (480 + 22, 22)                       # (the time: top of the card, above the step)
HOLD_BAR = (480 + 22, 76, 480 + 182, 79)
PX0, PY0, PX1, PY1 = 480, 14, 786, 466
TX, TW = PX0 + 22, PX1 - PX0 - 44
AREA_HEAD = (PX0 + 6, 84, PX1 - 6, 330)
AREA_DOTS = (PX0 + 6, 334, PX1 - 6, 404)
AREA_CONTROLS = (PX0 + 6, 406, PX1 - 6, 462)

BG = (34, 38, 48)
PANEL = (250, 246, 236)
INK, INK_DIM, INK_FAINT = (40, 40, 52), (80, 84, 100), (150, 150, 162)
MAT_GREEN, MAT_LINE, MAT_LINE_BOLD = (46, 118, 96), (74, 148, 124), (100, 170, 146)
RED, RED_TEXT = (226, 76, 64), (255, 255, 255)

SPEEDS = {  # reading a step before it moves, the fold, looking at it after
    "slow": (4.0, 4.0, 5.0), "normal": (3.0, 2.8, 3.5), "fast": (1.8, 1.8, 2.0)}
SPEED_LABELS = {"slow": "Slow", "normal": "Normal", "fast": "Fast"}
INTRO_SECS, DONE_SECS = 4.0, 9.0
FPS = 25


def mix(a, b, t): return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))
def rgb32(c): return (c[0] << 16) | (c[1] << 8) | c[2]


class Fx:
    def __init__(self):
        lib = os.environ.get("ORIGAMI_LIB") or os.path.join(HERE, "fx", "liborigamifx.so")
        fx = self.fx = ctypes.CDLL(lib)
        F, I, U = ctypes.c_float, ctypes.c_int, ctypes.c_uint32
        fx.ofx_open.argtypes = [ctypes.c_char_p]
        fx.ofx_blit.argtypes = [I, I, I, I, ctypes.c_char_p, I]
        fx.ofx_show.argtypes = [I, I, I, I]
        fx.ofx_region.argtypes = [I, I, I, I]
        fx.ofx_view.argtypes = [F, F, F, I, I, F]
        fx.ofx_poly.argtypes = [I, ctypes.POINTER(F), U, U, I]
        if fx.ofx_open(os.environ.get("ORIGAMI_FB", "/dev/fb0").encode()) != 0: sys.exit("origami: couldn't open the screen")
        fx.ofx_rotate(int(appkit.rotated(DEVICE_CONF)))                 # (the screen upside down: Device settings > Display)
        fx.ofx_region(MAT[0] + 4, MAT[1] + 4, MAT[2] - 4, MAT[3] - 4)
        fx.ofx_view(-0.07, 0.12, SCALE, PAPER_CX, PAPER_CY, 14.0)

    def blit(self, img, x, y, to_screen=True):
        img = img.convert("RGB"); self.fx.ofx_blit(x, y, img.width, img.height, img.tobytes(), 1 if to_screen else 0)

    def poly(self, pts, rgb, edge, shadow=True):
        flat = [c for p in pts for c in p]
        self.fx.ofx_poly(len(pts), (ctypes.c_float * len(flat))(*flat), rgb32(rgb), rgb32(edge), 1 if shadow else 0)


def background():
    """The cutting mat (a grid, every fifth line bolder, a ruler's numbers) and the panel."""
    img = Image.new("RGB", (W, H), BG); d = ImageDraw.Draw(img)
    x0, y0, x1, y1 = MAT
    d.rounded_rectangle(MAT, radius=16, fill=MAT_GREEN)
    step = 22
    for i, x in enumerate(range(x0 + 16, x1 - 8, step)):
        d.line((x, y0 + 8, x, y1 - 8), fill=MAT_LINE_BOLD if i % 5 == 0 else MAT_LINE, width=1)
    for i, y in enumerate(range(y0 + 16, y1 - 8, step)):
        d.line((x0 + 8, y, x1 - 8, y), fill=MAT_LINE_BOLD if i % 5 == 0 else MAT_LINE, width=1)
    for i, x in enumerate(range(x0 + 16, x1 - 8, step * 5)):
        d.text((x + 3, y1 - 22), str(i * 5), font=font(10), fill=MAT_LINE_BOLD)
    d.line((x0 + 16, y1 - 30, x1 - 30, y0 + 16), fill=MAT_LINE, width=1)          # (the mat's 45-degree guide)
    d.rounded_rectangle((PX0, PY0, PX1, PY1), radius=18, fill=PANEL)
    return img


class App:
    def __init__(self):
        self.conf = appkit.read_conf(CONF)
        self.clock = appkit.Clock()
        appkit.stop_splash()
        self.fx = Fx()
        self.bg = background()
        self.fx.blit(self.bg, 0, 0)
        self.touch = appkit.open_touch(DEVICE_CONF, "origami")
        self.presses = appkit.Presses(self.touch, self.clock)
        self.backlight = appkit.Backlight(DEVICE_CONF)
        self.hold_shown = -1
        self.shown = {}
        self.model_i = -1
        self.order = appkit.Shuffle(len(models.MODELS), random.Random(int(os.environ["APP_SEED"])) if os.environ.get("APP_SEED") else None)
        self.shown_min = None
        self.next_model()

    # -- settings

    def speed(self):
        v = self.conf.get("SPEED", "normal"); return v if v in SPEEDS else "normal"

    def model_choice(self):
        v = self.conf.get("MODELS", "all"); return v if v == "all" or any(m["id"] == v for m in models.MODELS) else "all"

    # -- the model and its steps

    def next_model(self):
        ch = self.model_choice()
        if ch == "all": self.model_i = self.order.next()                    # (all of them, in a random order)
        else: self.model_i = [m["id"] for m in models.MODELS].index(ch)
        self.start_model()

    def start_model(self):
        m = self.model = models.MODELS[self.model_i]
        p = paper.Paper(m["sheet"], m["front_up"], m["angle"])
        self.states = [p.copy()]                         # the paper before each step (and after the last)
        for st in m["steps"]:
            p = p.copy().apply(st); self.states.append(p)
        self.go(-1, "intro")

    def go(self, si, phase):
        """To step si (-1: the model's introduction; len(steps): done), at phase "intro", "read" (its
        words, before it moves), "anim" (moving), "hold" (looking at the result) or "done"."""
        self.si, self.phase, self.phase_at = si, phase, self.clock.now()
        self.shown.pop("head", None); self.shown.pop("dots", None)
        self.redraw_panel()
        self.draw_paper()

    def step(self):
        return self.model["steps"][self.si] if 0 <= self.si < len(self.model["steps"]) else None

    def phase_len(self):
        r, a, h = SPEEDS[self.speed()]
        st = self.step()
        if self.phase == "intro": return INTRO_SECS
        if self.phase == "read": return r
        if self.phase == "anim":
            if st["kind"] == "face": return 1.4
            if st["kind"] == "rotate": return a * 0.7
            return a * (1.6 if st.get("unfold") else 1.0)
        if self.phase == "hold": return h
        return DONE_SECS

    def advance(self):
        if self.phase == "intro": self.go(0, "read")
        elif self.phase == "read": self.go(self.si, "anim")
        elif self.phase == "anim": self.go(self.si, "hold")
        elif self.phase == "hold":
            if self.si + 1 < len(self.model["steps"]): self.go(self.si + 1, "read")
            else: self.go(len(self.model["steps"]), "done")
        else: self.next_model()

    # -- drawing the paper

    def draw_paper(self):
        fx = self.fx; m = self.model
        st = self.step()
        if self.phase == "anim" and st is not None:
            k = min(1.0, (self.clock.now() - self.phase_at) / self.phase_len())
            pieces = self.states[self.si].frame(st, k)
            done = self.si
        else:
            k = 1.0
            done = max(0, self.si) + (1 if self.phase in ("hold",) else 0)
            if self.phase == "done": done = len(m["steps"])
            pieces = self.states[max(0, min(len(self.states) - 1, done))].frame({"kind": "face"}, 1)
        # (the view follows the paper's middle, easing from where it was to where it'll be during a fold)
        def mid(i):
            x0, y0, x1, y1 = self.states[max(0, min(len(self.states) - 1, i))].bounds(); return (x0 + x1) / 2, (y0 + y1) / 2
        if self.phase == "anim" and st is not None and st["kind"] != "rotate":
            e = 0.5 - 0.5 * math.cos(math.pi * k)
            (ax, ay), (bx, by) = mid(self.si), mid(self.si + 1); cx, cy = ax + (bx - ax) * e, ay + (by - ay) * e
        elif self.phase == "anim" and st is not None: cx, cy = mid(self.si)
        else: cx, cy = mid(done)
        fx.fx.ofx_view(-0.07, 0.12, SCALE, int(PAPER_CX - cx * SCALE), int(PAPER_CY + cy * SCALE), 14.0)
        fx.fx.ofx_clear()
        for pts, front, lit in pieces:
            base = m["colour"] if front else m["back"]
            col = mix((0, 0, 0), base, 0.80 + 0.20 * lit)
            fx.poly(pts, col, mix((0, 0, 0), base, 0.55))
        # marks drawn on it (a face): grown in during their step, kept after
        faces = [s for i, s in enumerate(m["steps"]) if s["kind"] == "face" and (i < self.si or (i == self.si and self.phase != "read"))]
        for s in faces:
            g = k if (s is st and self.phase == "anim") else 1.0
            for mk in s["marks"]: self.mark(mk, g)
        fx.fx.ofx_draw()

    def mark(self, mk, g):
        """A drawn mark (a face's): dot, tri or line, g of its full size."""
        if g <= 0: return
        kind = mk[0]
        if kind == "dot":
            _, x, y, r, rgb = mk; r *= g
            pts = [(x + r * math.cos(a * math.pi / 8), y + r * math.sin(a * math.pi / 8), 0.002) for a in range(16)]
            self.fx.poly(pts, rgb, rgb, False)
        elif kind == "tri":
            _, x, y, r, rgb = mk; r *= g
            self.fx.poly([(x - r, y + r * 0.6, 0.002), (x, y - r * 0.7, 0.002), (x + r, y + r * 0.6, 0.002)], rgb, rgb, False)
        elif kind == "line":
            _, x0, y0, x1, y1, w, rgb = mk
            x1, y1 = x0 + (x1 - x0) * g, y0 + (y1 - y0) * g
            dx, dy = x1 - x0, y1 - y0; n = math.hypot(dx, dy) or 1
            ox, oy = -dy / n * w / 2, dx / n * w / 2
            self.fx.poly([(x0 + ox, y0 + oy, 0.002), (x1 + ox, y1 + oy, 0.002), (x1 - ox, y1 - oy, 0.002), (x0 - ox, y0 - oy, 0.002)], rgb, rgb, False)

    # -- the panel

    def draw_area(self, key, box, state, painter):
        if self.shown.get(key) == state: return
        self.shown[key] = state
        img = self.bg.crop(box); d = ImageDraw.Draw(img)
        painter(d, box)
        self.fx.blit(img, box[0], box[1])

    def redraw_panel(self):
        self.draw_area("head", AREA_HEAD, (self.model_i, self.si, self.phase == "done"), self.paint_head)
        self.draw_area("dots", AREA_DOTS, (self.model_i, self.si, self.phase), self.paint_dots)
        self.draw_area("controls", AREA_CONTROLS, (), self.paint_controls)

    def paint_head(self, d, box):
        m = self.model; ox, oy = box[0], box[1]; x = TX - ox
        n = len(m["steps"])
        if self.si < 0:
            kicker, title, text = "LET'S FOLD", m["name"], m["intro"]
        elif self.si >= n:
            kicker, title, text = "DONE!", m["name"] + "!", "You made it! The next one starts in a moment."
        else:
            st = m["steps"][self.si]
            kicker, title, text = "STEP %d OF %d" % (self.si + 1, n), st["title"], st["text"]
            extra = {"valley": " (a valley fold: towards you)", "mountain": " (a mountain fold: away, behind)"}
            if st["kind"] == "fold" and st.get("mode") == "mountain": text += extra["mountain"]
        d.text((x, 90 - oy), kicker, font=font(15, True), fill=RED)
        kw = d.textlength(kicker, font=font(15, True))
        if self.si >= 0: d.text((x + kw, 92 - oy), "  ·  %s" % m["name"].upper(), font=font(13, True), fill=INK_FAINT)
        f = next((font(size, True) for size in (30, 26, 24, 20) if d.textlength(title, font=font(size, True)) <= TW), font(18, True))
        d.text((x, 112 - oy), title, font=f, fill=INK)
        y = 158 - oy
        for line in wrap(d, text, font(19), TW)[:6]:
            d.text((x, y), line, font=font(19), fill=INK_DIM); y += 27

    def paint_dots(self, d, box):
        m = self.model; ox, oy = box[0], box[1]; n = len(m["steps"])
        gap = min(40, (TW - 16) // max(1, n - 1))
        cy = 368 - oy
        for i in range(n):
            cx = TX - ox + 9 + i * gap
            col = RED if i == self.si else ((120, 180, 120) if i < self.si else (214, 210, 200))
            if i < n - 1: d.line((cx + 9, cy, cx + gap - 9, cy), fill=(214, 210, 200), width=2)
            d.ellipse((cx - 8, cy - 8, cx + 8, cy + 8), fill=col)

    def paint_controls(self, d, box):
        d.text((TX - box[0], 434 - box[1]), "Get a square of paper and fold along", font=font(15), fill=INK_FAINT, anchor="lm")

    def draw_clock(self):
        lt = time.localtime(self.clock.wall())
        if (lt.tm_hour, lt.tm_min) == self.shown_min: return
        self.shown_min = (lt.tm_hour, lt.tm_min)
        box = (CLOCK_AT[0] - 4, CLOCK_AT[1] - 4, CLOCK_AT[0] + 260, CLOCK_AT[1] + 52)
        img = self.bg.crop(box); d = ImageDraw.Draw(img)
        d.text((2, -6), "%d:%02d %s" % (lt.tm_hour % 12 or 12, lt.tm_min, "PM" if lt.tm_hour >= 12 else "AM"), font=font(50, True), fill=INK)
        self.fx.blit(img, box[0], box[1], to_screen=False)
        self.fx.fx.ofx_show(box[0], box[1], box[2] - box[0], box[3] - box[1])
        self.draw_paper()

    def settings(self):
        def show(img): self.fx.fx.ofx_hide(); self.fx.blit(img, 0, 0)
        def models_label():
            c = self.model_choice()
            return "Models: %s" % ("All, in turn" if c == "all" else [m["name"] for m in models.MODELS if m["id"] == c][0] + " only")
        def models_tap():
            groups = {}
            for model in models.MODELS:
                groups.setdefault(model.get("group", "Classics"), []).append(model)
            group = None
            while True:
                if group is None:
                    buttons = [("all", "All, in turn")] + [(g, g) for g in groups]
                else:
                    buttons = [(m["id"], m["name"]) for m in groups[group]]
                buttons.append(("close", "Back"))
                img, boxes = appkit.page_of_buttons(group or "Choose a collection", None, buttons, RED, RED_TEXT, cols=2)
                show(img)
                opened = self.clock.now()
                choice = None
                while choice is None:
                    for event in self.touch.poll(self.clock.now()):
                        if event[0] == "up":
                            choice = appkit.hit(boxes, event[1], event[2], slop=0)
                            if choice is not None: break
                    if choice is None:
                        if SIM or self.clock.now() - opened >= 60: return
                        time.sleep(0.03)
                if choice == "close":
                    if group is None: return
                    group = None
                elif choice in groups:
                    group = choice
                else:
                    self.conf["MODELS"] = choice
                    appkit.write_conf_value(CONF, "MODELS", choice)
                    return
        def speed_tap():
            o = list(SPEEDS); v = o[(o.index(self.speed()) + 1) % len(o)]; self.conf["SPEED"] = v; appkit.write_conf_value(CONF, "SPEED", v)
        before = self.model_choice()
        appkit.settings_loop(show, self.touch, self.clock, [("models", models_label, models_tap),
                             ("speed", lambda: "Speed: %s" % SPEED_LABELS[self.speed()], speed_tap)], PICKER, DEVICE, RED, RED_TEXT)
        self.fx.blit(self.bg, 0, 0); self.shown = {}; self.shown_min = None
        if self.model_choice() != before and self.model_choice() != "all": self.model_i = -1; self.next_model()
        else: self.redraw_panel(); self.draw_paper()
        self.draw_clock()

    def draw_hold(self, k):
        fill = int(round((HOLD_BAR[2] - HOLD_BAR[0]) * k)) if k > 0 else -1
        if fill == self.hold_shown: return
        self.hold_shown = fill
        self.fx.blit(appkit.hold_bar(self.bg, HOLD_BAR, k), HOLD_BAR[0], HOLD_BAR[1])

    # -- running

    def run(self):
        frame = 1.0 / FPS
        while True:
            t0 = self.clock.now()
            if SIM and self.clock.t >= SIM: break
            for ev in self.presses.poll():
                if ev[0] == "hold": self.draw_hold(0); self.settings()
            self.draw_hold(self.presses.hold_frac())
            moving = self.phase == "anim"
            if moving: self.draw_paper()
            if self.clock.now() - self.phase_at >= self.phase_len():
                if moving: self.draw_paper()
                self.advance()
            self.draw_clock()
            if not SIM: self.backlight.update(self.clock.now())
            if SIM: self.clock.advance(frame)
            else:
                dt = frame - (time.monotonic() - t0)
                if dt > 0: time.sleep(dt if moving else 0.04)


def main():
    import signal
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(0))
    App().run()


if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: sys.exit(0)
