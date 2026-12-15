"""Wacky machine: a chain-reaction machine to watch, doing a simple job the long way round. It builds
itself part by part, a hand drops the first ball, and each part sets off the next (dominoes, a dart
board, a candle burning through a string, a mousetrap, a rubber duck in a filling tub, a balloon rocket:
16 kinds, parts.py), down a tube, along the bottom, until the last ball flicks the switch and the job
gets done (the light comes on, the birthday candles blow out, the cat wakes up, the rocket launches:
11 jobs, jobs.py). The building takes a minute (or 2, or 5, in Settings: a
part every few seconds, the card saying what each does), the run happens once at the end (about half a
minute), then it packs itself away and the next machine (five of the parts, in a new order, and a job:
over five million different machines) starts building.

Each part's movement is worked out before the run (when a ball arrives, what it sets off, when the next
ball leaves), so every machine works every time.

It's hands off: taps do nothing. Press and hold two seconds for Settings (how long each machine takes to build: 1, 2 or 5 minutes; facts;
Device settings, Apps).

On a desktop (tools/snap.py):
  WACKY_FB      the screen: /dev/fb0, or a plain file (800x480 XRGB)
  WACKY_LIB     fx/libwackyfx.so (.dylib on a Mac)
  WACKY_PARTS=dominoes,seesaw,...  WACKY_END=light|cake|...  WACKY_BUILD=5 (seconds)   (with APP_SIM) that machine
  and appkit's APP_FONTS, APP_SIM, APP_NOW, APP_SEED
"""
import ctypes, math, os, random, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import appkit                                                   # noqa: E402
from appkit import W, H, SIM, font, wrap                        # noqa: E402
SYSTEM, DATA, PICKER, DEVICE = appkit.paths(HERE)

from PIL import Image, ImageDraw                                 # noqa: E402
from parts import PARTS, Starter, Chute, S1, S2, SW, BALLS, NIGHT, ease     # noqa: E402
from jobs import JOBS, Ending                                    # noqa: E402

CONF = os.path.join(DATA, "wacky.conf")
DEVICE_CONF = os.path.join(os.path.dirname(os.path.abspath(DATA)), "device.conf")

FPS = 20
ART_SCALE = 2
HEAD = (10, 6, 400, 92)
CARD = (408, 6, 790, 82)
HOLD_BAR = (18, 88, 178, 91)
BUILD = {"1": 60, "2": 120, "5": 300}             # (a machine is built over this, then runs once)
BUILD_LABELS = {"1": "1 minute", "2": "2 minutes", "5": "5 minutes"}
CLEAR_EACH = 0.5                                  # (one part going, when it packs away)
READY_SECS = 2.5
DONE_SECS = 12                                    # (the job done, before the next run or machine)
NAVY, NAVY_TEXT = (64, 110, 190), (250, 250, 255)
FACTS = [
    "A chain reaction is when each thing makes the next thing happen, like a row of dominoes.",
    "Rube Goldberg was a cartoonist who drew silly machines that did simple jobs in the most complicated way.",
    "A seesaw is a lever: push one end down and the other end goes up.",
    "A pulley changes the way a pull goes: pull down on one side of the rope, and the other side goes up.",
    "A ball rolling downhill turns its height into speed. That's what makes the whole machine go.",
    "Engineers test their machines again and again, and fix each bit that doesn't work.",
    "The ball at the start passes its push along: to the dominoes, then the hammer, then the next ball.",
    "A trampoline stores the ball's fall in its stretchy bed, and gives it back as a bounce.",
    "A candle's flame is hot enough to burn through string, but it needs air: no air, no flame.",
    "A balloon rocket pushes air out of the back, and the air pushes the balloon forwards.",
    "Things that float, like a rubber duck, go up when the water under them goes up.",
    "A catapult is a lever too: a heavy weight on the short end flings the long end up fast.",
    "Each bar of a xylophone plays a different note: the shorter the bar, the higher the note.",
    "A fan pushes air, and moving air (wind) can push a sail, a pinwheel or a kite.",
]


class StaticDraw:
    """Draw fixed artwork at twice the display resolution in logical screen coordinates."""

    def __init__(self, image):
        self.draw = ImageDraw.Draw(image)

    @staticmethod
    def coords(values):
        return tuple(StaticDraw.coords(value) if isinstance(value, (tuple, list))
                     else value * ART_SCALE for value in values)

    def line(self, xy, fill, width=1, **kwargs):
        self.draw.line(self.coords(xy), fill=fill, width=width * ART_SCALE, **kwargs)

    def polygon(self, xy, fill):
        self.draw.polygon(self.coords(xy), fill=fill)

    def ellipse(self, xy, fill=None, outline=None, width=1):
        self.draw.ellipse(self.coords(xy), fill=fill, outline=outline, width=width * ART_SCALE)

    def rectangle(self, xy, fill=None, outline=None, width=1):
        self.draw.rectangle(self.coords(xy), fill=fill, outline=outline, width=width * ART_SCALE)

    def rounded_rectangle(self, xy, radius, fill=None, outline=None, width=1):
        self.draw.rounded_rectangle(self.coords(xy), radius * ART_SCALE, fill=fill, outline=outline,
                                    width=width * ART_SCALE)

    def text(self, xy, text, font, fill):
        self.draw.text(self.coords(xy), text, font=font.font_variant(size=font.size * ART_SCALE), fill=fill)


def static_layers(items, fx):
    # Reuse one high-resolution canvas and keep only the occupied area of each layer.
    canvas = Image.new("RGBA", (W * ART_SCALE, H * ART_SCALE))
    for it in items:
        it.static(StaticDraw(canvas))
        bounds = canvas.getbbox()
        if bounds is None:
            it.layer = None
            it.layer_box = it.box()
            continue
        left, top, right, bottom = bounds
        # Leave room for the Lanczos filter beyond the opaque pixels.
        x0 = max(0, left // ART_SCALE - 3)
        y0 = max(0, top // ART_SCALE - 3)
        x1 = min(W, (right + ART_SCALE - 1) // ART_SCALE + 10)
        y1 = min(H, (bottom + ART_SCALE - 1) // ART_SCALE + 13)
        it.layer_box = (x0, y0, x1, y1)
        it.layer = canvas.crop(StaticDraw.coords(it.layer_box)).resize(
            (x1 - x0, y1 - y0), Image.Resampling.LANCZOS)
        pixels = ctypes.create_string_buffer(it.layer.convert("RGB").tobytes("raw", "BGRX"))
        alpha = ctypes.create_string_buffer(it.layer.getchannel("A").tobytes())
        fx.f.wk_finish(pixels, alpha, *it.layer.size, x0, y0, isinstance(it, Chute))
        it.layer = Image.frombytes("RGB", it.layer.size, pixels.raw, "raw", "BGRX")
        it.layer.putalpha(Image.frombytes("L", it.layer.size, alpha.raw))
        canvas.paste((0, 0, 0, 0), bounds)


def make_machine(rng, kinds=None, end=None):
    kinds = kinds or rng.sample(list(PARTS), 5)
    end = end or rng.choice(list(JOBS) + ["light"])                  # (the light a little more often: it's the classic)
    items = [Starter(0, 1, S1, rng)]
    for i, k in enumerate(kinds):
        x0, d, S = (40 + i * SW, 1, S1) if i < 3 else (760 - (i - 3) * SW, -1, S2)
        if i == 3: items.append(Chute(760, 1, S1, rng))
        items.append(PARTS[k](x0, d, S, rng))
    items.append(Ending(280, -1, S2, rng, end))
    return items, kinds, end


class App:
    def __init__(self):
        self.conf = appkit.read_conf(CONF)
        self.clock = appkit.Clock()
        self.rng = random.Random(int(os.environ["APP_SEED"])) if os.environ.get("APP_SEED") else random.Random()
        appkit.stop_splash()
        self.fx = appkit.KFx(HERE, "wackyfx", "WACKY")
        f = self.fx.f
        F, I, U = ctypes.c_float, ctypes.c_int, ctypes.c_uint32
        f.wk_wall.argtypes = [ctypes.c_void_p]
        f.wk_finish.argtypes = [ctypes.c_void_p, ctypes.c_void_p, I, I, I, I, I]
        f.wk_water.argtypes = [F, F, F, F, ctypes.c_double]
        f.wk_hammer.argtypes = [F, F, F, F]
        f.wk_switch.argtypes = f.wk_hand.argtypes = [F, F, F]
        f.wk_bulb.argtypes = [F]
        f.wk_pail.argtypes = [F, F, F, F, F, F, I]
        f.wk_seconds.argtypes = [ctypes.c_double]
        f.wk_car.argtypes = [F, F, I, F, U]
        f.wk_wheel.argtypes = f.wk_axle.argtypes = [F, F, F]
        f.wk_domino.argtypes = [F, F, I, F, I, U]
        for fn in (f.wk_wall, f.wk_finish, f.wk_water, f.wk_hammer, f.wk_switch, f.wk_hand, f.wk_bulb,
                   f.wk_pail, f.wk_seconds, f.wk_car, f.wk_wheel, f.wk_axle, f.wk_domino):
            fn.restype = None
        self.touch = appkit.open_touch(DEVICE_CONF, "wacky")
        self.presses = appkit.Presses(self.touch, self.clock)
        self.backlight = appkit.Backlight(DEVICE_CONF)
        self.wall = self.wall_picture()
        self.machine_no = 0; self.shown = None; self.hold_shown = -1; self.night_at = 0.0
        self.fact_i = self.rng.randrange(len(FACTS))
        self.new_machine()

    def build_secs(self):
        if SIM and os.environ.get("WACKY_BUILD"): return float(os.environ["WACKY_BUILD"])
        return BUILD.get(self.conf.get("BUILD", "1"), 60)

    def build_each(self):
        """Seconds between parts appearing (the first at once; the run after the last's turn)."""
        return self.build_secs() / len(self.items)

    # -- pictures

    def wall_picture(self):
        pixels = ctypes.create_string_buffer(W * H * 4)
        self.fx.f.wk_wall(pixels)
        return Image.frombytes("RGB", (W, H), pixels.raw, "raw", "BGRX")

    def compose(self, n):
        """The wall with the first n items' fixed parts on it."""
        img = self.wall.copy().convert("RGBA")
        for it in self.items[:n]:
            if it.layer is not None:
                img.alpha_composite(it.layer, dest=it.layer_box[:2])
        img = img.convert("RGB")
        return img

    def dark(self, img): return Image.blend(img, Image.new("RGB", img.size, NIGHT), 0.55)

    def show_bg(self, img, box=None):
        self.bg = img
        if box: self.fx.blit(img.crop(box), box[0], box[1])
        else: self.fx.blit(img, 0, 0)
        self.shown = None

    # -- machines

    def new_machine(self):
        kinds = os.environ.get("WACKY_PARTS"); end = os.environ.get("WACKY_END")
        kinds = kinds.split(",") if SIM and kinds else None
        self.items, self.kinds, self.end = make_machine(self.rng, kinds, end if SIM else None)
        static_layers(self.items, self.fx)
        for it in self.items:
            it.sprites(self.fx)
        self.machine_no += 1
        self.lit = not self.night()
        self.full = self.compose(len(self.items))
        self.plan_run()                                                  # (where everything stands, before the run too)
        self.phase, self.phase_at = "build", self.clock.now(); self.built = 0; self.poofs = []
        self.machine_at = self.clock.now()
        self.show_bg(self.compose(0) if self.lit else self.dark(self.compose(0)))
        self.fx.light(1.0 if self.lit else 0.5, NIGHT)

    def plan_run(self):
        t, c = 0.0, None
        for it in self.items: t, c = it.plan(t, c)
        self.run_len = t

    def night(self):
        """The room's dark at night (the device's night hours, as the backlight dims), lit by day: the same
        all machine long, whatever the machine does (the light job's bulb only glows)."""
        return appkit.is_night(DEVICE_CONF, self.clock.wall())

    def set_lit(self, lit):
        if lit == self.lit: return
        img = self.compose(self.built) if self.phase in ("build", "clear") else self.full
        self.lit = lit; self.show_bg(img if lit else self.dark(img)); self.fx.light(1.0 if lit else 0.5, NIGHT)

    # -- the top

    def card_text(self):
        if self.phase == "build":
            it = self.items[max(0, self.built - 1)]; each = self.build_each()
            since = self.clock.now() - self.phase_at - (self.built - 1) * each
            if self.conf.get("FACTS", "1") != "0" and each > 24 and since > each * 0.55:
                return ("MACHINE FACT", FACTS[(self.fact_i + self.built) % len(FACTS)])
            return ("PART %d OF %d: %s" % (self.built, len(self.items), it.build_title or it.title), it.build_say)
        if self.phase == "clear": return ("ALL DONE", "This machine is packing itself away. A new one is coming!")
        if self.phase == "ready": return ("READY…", "A machine with %d parts, just to %s. Here comes the ball!" % (len(self.kinds), self.items[-1].goal))
        if self.phase == "run":
            t = self.clock.now() - self.phase_at; cur = self.items[0]
            for it in self.items:
                if t >= it.t_in or it is self.items[0]: cur = it
            if t >= self.items[-1].t_on: return ("IT WORKED!", self.items[-1].say)
            return cur.title, cur.say
        el = self.clock.now() - self.phase_at
        if self.conf.get("FACTS", "1") != "0" and el > 6: return ("MACHINE FACT", FACTS[self.fact_i % len(FACTS)])
        return ("IT WORKED!", "%d parts and a switch, all to %s. Wacky!" % (len(self.kinds), self.items[-1].goal))

    def draw_top(self):
        lt = time.localtime(self.clock.wall())
        head, body = self.card_text()
        key = (lt.tm_hour, lt.tm_min, self.machine_no, head, body, self.lit)
        if key == self.shown: return
        self.shown = key
        img = self.bg.crop(HEAD); d = ImageDraw.Draw(img)
        ink = (255, 244, 214) if self.lit else (210, 221, 239)
        d.text((24, -4), "%d:%02d %s" % (lt.tm_hour % 12 or 12, lt.tm_min, "PM" if lt.tm_hour >= 12 else "AM"), font=font(54, True), fill=ink)
        d.text((25, 55), "Machine %02d   ·   %s" % (self.machine_no, self.items[-1].goal), font=font(13, True), fill=(234, 196, 142))
        self.head_img = img
        self.fx.blit(img, HEAD[0], HEAD[1])
        img = self.bg.crop(CARD); d = ImageDraw.Draw(img, "RGBA")
        lines = wrap(d, body, font(13), img.width - 56)[:3]
        y = 8 + (3 - len(lines)) * 5
        d.text((27, y - 2), head, font=font(13, True), fill=(255, 196, 98))
        for i, l in enumerate(lines): d.text((27, y + 16 + i * 16), l, font=font(13), fill=(255, 246, 231))
        self.fx.blit(img, CARD[0], CARD[1])

    def draw_hold(self, k):
        fill = int(round((HOLD_BAR[2] - HOLD_BAR[0]) * k)) if k > 0 else -1
        if fill == self.hold_shown: return
        self.hold_shown = fill
        box = (HOLD_BAR[0] - HEAD[0], HOLD_BAR[1] - HEAD[1], HOLD_BAR[2] - HEAD[0], HOLD_BAR[3] - HEAD[1])
        self.fx.blit(appkit.hold_bar(self.head_img, box, k), HOLD_BAR[0], HOLD_BAR[1])

    # -- each frame

    def step(self, dt):
        now = self.clock.now(); el = now - self.phase_at
        if self.phase == "build":
            each = self.build_each()
            n = min(len(self.items), int(el / each) + 1)
            while self.built < n:
                it = self.items[self.built]; self.built += 1
                img = self.compose(self.built); self.show_bg(img if self.lit else self.dark(img), it.layer_box)
                b = it.box(); self.poofs.append((now, (b[0] + b[2]) / 2, (b[1] + b[3]) / 2))
            if el > len(self.items) * each:
                self.phase, self.phase_at = "ready", now
        elif self.phase == "ready" and el > READY_SECS:
            self.phase, self.phase_at = "run", now
        elif self.phase == "run":
            if el > self.run_len: self.phase, self.phase_at = "done", now; self.fact_i += 1
        elif self.phase == "done" and el > DONE_SECS:
            self.phase, self.phase_at = "clear", now; self.built = len(self.items)
        elif self.phase == "clear":
            n = max(0, len(self.items) - int(el / CLEAR_EACH) - 1)
            while self.built > n:
                self.built -= 1; it = self.items[self.built]
                img = self.compose(self.built); self.show_bg(img if self.lit else self.dark(img), it.layer_box)
                b = it.box(); self.poofs.append((now, (b[0] + b[2]) / 2, (b[1] + b[3]) / 2))
            if n == 0 and el > len(self.items) * CLEAR_EACH + 0.6: self.new_machine()
        if now >= self.night_at:                                         # (day or night: checked once a minute)
            self.night_at = now + 60; self.set_lit(not self.night())
        self.draw_top()
        self.draw(now)

    def draw(self, now):
        fx = self.fx; fx.clear()
        fx.f.wk_seconds(self.clock.wall())
        t = (now - self.phase_at) if self.phase == "run" else (1e6 if self.phase == "done" else None)
        for it in self.items[:self.built] if self.phase in ("build", "clear") else self.items:
            it.now = now; it.draw(fx, t)
        self.poofs = [p for p in self.poofs if now - p[0] < 0.5]
        for t0, x, y in self.poofs:
            k = (now - t0) / 0.5; fx.group(); fx.shade(512)
            fx.alpha(int(200 * (1 - k)))
            for i in range(8):
                a = i * math.pi / 4; r = 20 + 40 * k; fx.dot(x + r * math.cos(a), y + r * math.sin(a) * 0.6, 7 * (1 - k) + 2, (250, 250, 250))
            fx.alpha(256); fx.shade(256)
        fx.frame()

    def settings(self):
        def every_tap():
            order = list(BUILD); cur = self.conf.get("BUILD", "1")
            v = order[(order.index(cur) + 1) % len(order)] if cur in order else "1"; self.conf["BUILD"] = v; appkit.write_conf_value(CONF, "BUILD", v)
        def facts_tap():
            v = "0" if self.conf.get("FACTS", "1") != "0" else "1"; self.conf["FACTS"] = v; appkit.write_conf_value(CONF, "FACTS", v)
        appkit.settings_loop(self.fx.page, self.touch, self.clock,
                             [("build", lambda: "Building each machine: %s" % BUILD_LABELS[self.conf.get("BUILD", "1") if self.conf.get("BUILD") in BUILD else "1"], every_tap),
                              ("facts", lambda: "Machine facts: %s" % ("On" if self.conf.get("FACTS", "1") != "0" else "Off"), facts_tap)],
                             PICKER, DEVICE, NAVY, NAVY_TEXT)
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
