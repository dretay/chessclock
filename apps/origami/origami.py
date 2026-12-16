"""Origami: paper models folded step by step on the screen, with what to do at each step, slowly
enough to fold along.

The left of the screen is the paper on the desk, folding (drawn by fx/origamifx.c, from
paper.py's pieces); the right is the step: which step it is, what to do, and a progress bar and a folded example. It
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

CLOCK_AT = (506, 19)
HOLD_BAR = (506, 76, 666, 79)
TX, TW = 506, 268
AREA_HEAD = (485, 91, 796, 332)
AREA_DOTS = (485, 332, 796, 363)
AREA_CONTROLS = (485, 369, 796, 480)

INK, INK_DIM, INK_FAINT = (36, 44, 48), (69, 65, 59), (118, 105, 87)
RED, RED_TEXT = (185, 61, 40), (255, 255, 255)

SPEEDS = {  # reading a step before it moves, the fold, looking at it after
    "slow": (4.0, 4.0, 5.0), "normal": (3.0, 2.8, 3.5), "fast": (1.8, 1.8, 2.0)}
SPEED_LABELS = {"slow": "Slow", "normal": "Normal", "fast": "Fast"}
INTRO_SECS, DONE_SECS = 4.0, 9.0
FPS = 25


def rgb32(c): return (c[0] << 16) | (c[1] << 8) | c[2]


class Fx:
    def __init__(self):
        lib = os.environ.get("ORIGAMI_LIB") or os.path.join(HERE, "fx", "liborigamifx.so")
        fx = self.fx = ctypes.CDLL(lib)
        F, I, U = ctypes.c_float, ctypes.c_int, ctypes.c_uint32
        fx.ofx_open.argtypes = [ctypes.c_char_p]
        fx.ofx_blit.argtypes = [I, I, I, I, ctypes.c_char_p, I]
        fx.ofx_show.argtypes = [I, I, I, I]
        coords = ctypes.POINTER(F)
        fx.ofx_desk.argtypes = [ctypes.c_void_p, ctypes.c_char_p, I]
        fx.ofx_guide.argtypes = [F, F, F, F]
        fx.ofx_finish.argtypes = [ctypes.c_char_p, F]
        fx.ofx_reverse.argtypes = [F] * 5
        fx.ofx_camera.argtypes = [coords, F, I]
        fx.ofx_sheet.argtypes = [I, coords, coords, U, U, I]
        fx.ofx_poly.argtypes = [I, coords, U]
        if fx.ofx_open(os.environ.get("ORIGAMI_FB", "/dev/fb0").encode()) != 0: sys.exit("origami: couldn't open the screen")
        fx.ofx_rotate(int(appkit.rotated(DEVICE_CONF)))                 # (the screen upside down: Device settings > Display)

    def blit(self, img, x, y, to_screen=True):
        img = img.convert("RGB"); self.fx.ofx_blit(x, y, img.width, img.height, img.tobytes(), 1 if to_screen else 0)

    @staticmethod
    def coords(pts):
        flat = [c for p in pts for c in p]
        return (ctypes.c_float * len(flat))(*flat)

    def poly(self, pts, rgb):
        self.fx.ofx_poly(len(pts), self.coords(pts), rgb32(rgb))

    def background(self):
        with open(os.path.join(HERE, "fx", "desk.bin"), "rb") as f:
            art = f.read()
        pixels = ctypes.create_string_buffer(W * H * 4)
        if self.fx.ofx_desk(pixels, art, len(art)):
            raise RuntimeError("Unable to initialize Origami desk")
        return Image.frombytes("RGB", (W, H), pixels.raw, "raw", "BGRX")


class App:
    def __init__(self):
        self.conf = appkit.read_conf(CONF)
        self.clock = appkit.Clock()
        appkit.stop_splash()
        self.fx = Fx()
        self.bg = self.fx.background()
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

    def draw_paper(self, preview=False):
        fx, m, st = self.fx, self.model, self.step()
        moving = not preview and self.phase == "anim" and st is not None
        k = min(1.0, (self.clock.now() - self.phase_at) / self.phase_len()) if moving else 1
        done = len(m["steps"]) if preview or self.phase == "done" else max(0, self.si) + (self.phase == "hold")
        state = self.states[done]
        box = state.bounds() + self.states[done + moving].bounds()
        fx.fx.ofx_camera((ctypes.c_float * 8)(*box), k if moving else 0, preview)
        fx.fx.ofx_clear()
        pieces = state.frame(st if moving else {"kind": "face"}, k, reverse=fx.fx.ofx_reverse)
        for pts, uv, layer in pieces:
            fx.fx.ofx_sheet(len(pts), fx.coords(pts), fx.coords(uv), rgb32(m["colour"]), rgb32(m["back"]), layer)
        for i, s in enumerate(m["steps"]):
            if s["kind"] != "face" or not (i < done or (moving and i == self.si)): continue
            if not s["marks"]: fx.fx.ofx_finish(m["id"].encode(), 1 if i < done else k)
            for j, mk in enumerate(s["marks"]):
                g = 1 if i < done else min(1, k * (1 + .26 * (len(s["marks"]) - 1)) - .26 * j)
                self.mark(mk, g)
        if not preview and self.phase == "read" and st["kind"] == "fold":
            origin, direction, _ = paper.fold_line(st)
            fx.fx.ofx_guide(*origin, *direction)
        fx.fx.ofx_draw()

    def mark(self, mk, g):
        """A drawn mark (a face's): dot, tri or line, g of its full size."""
        if g <= 0: return
        kind = mk[0]
        if kind == "dot":
            _, x, y, r, rgb = mk; r *= g
            pts = [(x + r * math.cos(a * math.pi / 8), y + r * math.sin(a * math.pi / 8), 0.002) for a in range(16)]
            self.fx.poly(pts, rgb)
        elif kind == "tri":
            _, x, y, r, rgb = mk; r *= g
            self.fx.poly([(x - r, y + r * 0.6, 0.002), (x, y - r * 0.7, 0.002), (x + r, y + r * 0.6, 0.002)], rgb)
        elif kind == "line":
            _, x0, y0, x1, y1, w, rgb = mk
            x1, y1 = x0 + (x1 - x0) * g, y0 + (y1 - y0) * g
            dx, dy = x1 - x0, y1 - y0; n = math.hypot(dx, dy) or 1
            ox, oy = -dy / n * w / 2, dx / n * w / 2
            self.fx.poly([(x0 + ox, y0 + oy, 0.002), (x1 + ox, y1 + oy, 0.002), (x1 - ox, y1 - oy, 0.002), (x0 - ox, y0 - oy, 0.002)], rgb)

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
        if self.shown.get("controls") != self.model_i:
            self.draw_area("controls", AREA_CONTROLS, self.model_i, self.paint_controls)
            self.draw_paper(True)

    def paint_head(self, d, box):
        m = self.model
        x = TX - box[0]
        n = len(m["steps"])
        if self.si < 0:
            kicker, title, text = "LET'S FOLD", m["name"], m["intro"]
        elif self.si >= n:
            kicker, title, text = "FINISHED", m["name"], "You made it! The next model starts in a moment."
        else:
            st = m["steps"][self.si]
            actions = {"turn": "TURN OVER", "rotate": "ROTATE", "face": "DRAW" if st.get("marks") else "FINISH",
                       "fold": "MOUNTAIN FOLD" if st.get("mode") == "mountain" else "CREASE" if st.get("unfold") else "VALLEY FOLD"}
            kicker = "STEP %d OF %d   /   %s" % (self.si + 1, n, actions[st["kind"]])
            title, text = st["title"], st["text"]
        d.text((x, 15), kicker, font=font(13, True), fill=RED)
        size = 28
        while size > 15 and d.textlength(title, font=font(size, True)) > TW: size -= 1
        d.text((x - 1, 41), title, font=font(size, True), fill=INK)
        for j, line in enumerate(wrap(d, text, font(18), TW)):
            d.text((x, 87 + j * 25), line, font=font(18), fill=INK_DIM)

    def paint_dots(self, d, box):
        n = len(self.model["steps"])
        for i in range(n):
            x = TX - box[0] + i * (TW + 4) // n
            end = TX - box[0] + (i + 1) * (TW + 4) // n - 5
            col = RED if i == self.si else "#3a625f" if i < self.si else "#d9cfc0"
            d.rounded_rectangle((x, 10, end, 14), radius=2, fill=col)

    def paint_controls(self, d, box):
        x = 608 - box[0]
        d.text((x, 25), self.model.get("group", "Classics"), font=font(13), fill=INK_FAINT)
        size, name = 19, self.model["name"]
        while size > 13 and d.textlength(name, font=font(size, True)) > 174: size -= 1
        d.text((x, 46), name, font=font(size, True), fill=INK)

    def draw_clock(self):
        lt = time.localtime(self.clock.wall())
        if (lt.tm_hour, lt.tm_min) == self.shown_min: return
        self.shown_min = (lt.tm_hour, lt.tm_min)
        box = (CLOCK_AT[0] - 4, CLOCK_AT[1] - 4, CLOCK_AT[0] + 270, CLOCK_AT[1] + 55)
        img = self.bg.crop(box)
        d = ImageDraw.Draw(img)
        clock = "%d:%02d" % (lt.tm_hour % 12 or 12, lt.tm_min)
        d.text((1, -6), clock, font=font(48, True), fill=INK)
        d.text((d.textlength(clock, font=font(48, True)) + 8, 22), "PM" if lt.tm_hour >= 12 else "AM", font=font(18, True), fill=INK)
        wings = [(219,14,245,34,238,42), (245,34,271,10,253,42), (238,42,245,34,253,42),
                 (227,38,239,36,242,44), (227,38,222,44,228,41), (242,44,265,39,252,46)]
        for pts, col in zip(wings, ("#d55535", "#ba351e", "#802f20", "#b0321d", "#8e291a", "#ed7850")):
            d.polygon(pts, fill=col)
        self.fx.blit(img, box[0], box[1])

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
