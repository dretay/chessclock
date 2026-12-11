"""What the kids' apps share (Night sky, Ant farm, Origami, Aquarium, Butterfly garden, Seed to tree, Construction
site, Marble run, Earth from space, Wacky machine): where things are, fonts, settings files, the backlight, touch, the boot
splash, the full-screen pages Settings is made of, the hands-off frame loop, daylight, and KFx (fx/kidfx.c's
drawing, for the apps that use it).

The same file is in each of those apps (each app is installed on its own, so each carries its copy): change one,
copy it to the others (`cmp` two of them to see if they differ). They're all hands off: there's nothing to
tap; a press held two seconds opens Settings.

On a desktop (tools/snap.py, tools/preview/preview.py) the app's own environment variables say where its
screen, drawing library and fonts are; these are the shared ones:
  APP_FONTS       the DejaVu fonts' folder (else FBCLOCK_FONTS, else the board's)
  APP_SIM=SECS    don't wait: run SECS of simulated time as fast as possible, then exit
  APP_NOW=EPOCH   pretend the clock started at this time (with APP_SIM: pictures of a given night)
"""
import os, signal, subprocess, sys, time

W, H = 800, 480
SIM = float(os.environ.get("APP_SIM", "0") or 0)


def paths(here):
    """(SYSTEM, DATA, PICKER, DEVICE) for the app in folder here; puts the system package on sys.path."""
    system = os.environ.get("APP_SYSTEM") or ("/apps/system" if os.path.isdir("/apps/system") else os.path.join(here, "..", "system"))
    if system not in sys.path: sys.path.insert(1, system)
    data = os.environ.get("APP_DATA") or os.path.join(here, ".data")
    os.makedirs(data, exist_ok=True)
    return (system, data, os.environ.get("APP_PICKER", os.path.join(system, "pick")),
            os.environ.get("APP_DEVICE", os.path.join(system, "device")))


# ---------------------------------------------------------------------- time (real, or simulated)

class Clock:
    """monotonic() and wall() that run on simulated time under APP_SIM (frame by frame, no waiting)."""
    def __init__(self):
        self.t = 0.0
        self.start_wall = float(os.environ["APP_NOW"]) if os.environ.get("APP_NOW") else time.time()
        self.start_mono = time.monotonic()
    def now(self): return self.t if SIM else time.monotonic()
    def wall(self):
        if SIM: return self.start_wall + self.t
        if os.environ.get("APP_NOW"): return self.start_wall + (time.monotonic() - self.start_mono)
        return time.time()
    def advance(self, dt): self.t += dt


# ---------------------------------------------------------------------- fonts and text

_fonts = {}


def font(size, bold=False):
    from PIL import ImageFont
    k = (size, bold)
    if k not in _fonts:
        d = os.environ.get("APP_FONTS") or os.environ.get("FBCLOCK_FONTS") or "/usr/share/fonts/dejavu"
        _fonts[k] = ImageFont.truetype(os.path.join(d, "DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf"), size)
    return _fonts[k]


def wrap(d, text, fnt, width):
    """text in lines no wider than width (Pillow's ImageDraw d measures)."""
    lines, line = [], ""
    for w in text.split():
        t = (line + " " + w).strip()
        if line and d.textlength(t, font=fnt) > width: lines.append(line); line = w
        else: line = t
    if line: lines.append(line)
    return lines


# ---------------------------------------------------------------------- settings files

def read_conf(path):
    conf = {}
    try:
        for line in open(path):
            line = line.split("#", 1)[0].strip()
            if "=" in line:
                k, v = line.split("=", 1); conf[k.strip()] = v.strip()
    except OSError:
        pass
    return conf


def write_conf_value(path, key, value):
    conf = read_conf(path); conf[key] = value
    tmp = path + ".tmp"
    with open(tmp, "w") as f:
        for k, v in conf.items(): f.write("%s=%s\n" % (k, v))
        f.flush(); os.fsync(f.fileno())
    os.replace(tmp, path)


# ---------------------------------------------------------------------- the backlight

def is_night(device, wall=None):
    """Night by the device's hours (Settings > Device > Display: NIGHT_START to NIGHT_END, 21:00 to 7:00
    if unset), the hours the backlight dims for. device: device.conf's settings (read_conf), or its path."""
    if isinstance(device, str): device = read_conf(device)
    def minutes(t, d):
        try: h, m = (int(v) for v in t.split(":")); return h * 60 + m
        except (ValueError, AttributeError): return d
    lt = time.localtime(wall); m = lt.tm_hour * 60 + lt.tm_min
    start, end = minutes(device.get("NIGHT_START"), 21 * 60), minutes(device.get("NIGHT_END"), 7 * 60)
    return (m >= start or m < end) if start > end else (start <= m < end)


class Backlight:
    """Day and night brightness (the device's settings, Settings > Device), on the chess clock's curve."""

    def __init__(self, device_conf_path):
        self.conf_path, self.path, self.max, self.level, self.at = device_conf_path, None, 0, None, -1e9
        base = "/sys/class/backlight"
        for d in sorted(os.listdir(base)) if os.path.isdir(base) else []:
            try: self.max = int(open(os.path.join(base, d, "max_brightness")).read()); self.path = os.path.join(base, d, "brightness"); break
            except (OSError, ValueError): pass

    def update(self, now):
        """Once a minute: the device's settings again, and the level for the time of day."""
        if not self.path or now - self.at < 60: return
        self.at = now
        device = read_conf(self.conf_path)
        night = is_night(device)
        try: p = int(device.get("NIGHT_BRIGHTNESS" if night else "DAY_BRIGHTNESS", 30 if night else 100))
        except ValueError: p = 100
        level = max(1, round(self.max * p * p / 10000))
        if level != self.level:
            try:
                with open(self.path, "w") as f: f.write(str(level))
                self.level = level
            except OSError: pass


# ---------------------------------------------------------------------- touch

class NoTouch:
    def poll(self, now=None): return []


def device_conf(here):
    """The device's settings file (device.conf, every app's) for the app in folder here: beside its data folder."""
    return os.path.join(os.path.dirname(os.path.abspath(os.environ.get("APP_DATA") or os.path.join(here, ".data"))), "device.conf")


def rotated(device_conf_path):
    """The screen upside down (the device's ROTATE: Device settings > Display > Rotate screen). Only with a system
    package that can turn touch round too (vacation_touch.turned): never the picture turned and the presses not."""
    try:
        import vacation_touch
    except ImportError:
        return False
    return hasattr(vacation_touch, "turned") and vacation_touch.rotation(read_conf(device_conf_path))


def open_touch(device_conf_path, tag):
    """The touch screen (the system package's driver), or NoTouch (the app still plays without one)."""
    if SIM and not os.environ.get("VACATION_TOUCH_SCRIPT"): return NoTouch()
    try:
        import vacation_touch
    except ImportError:
        print("%s: no touch (the system package isn't there)" % tag, flush=True); return NoTouch()
    try:
        conf = read_conf(device_conf_path); t = vacation_touch.Touch.open(conf)
        if t is None: return NoTouch()
        return vacation_touch.turned(t, rotated(device_conf_path)) if hasattr(vacation_touch, "turned") else t
    except Exception as e:
        print("%s: no touch: %s" % (tag, e), flush=True); return NoTouch()


class Presses:
    """Touch events made into taps, drags and a press-and-hold (for Settings).

    poll() returns [("tap", x, y), ("drag", x, y, dx, dy), ("hold",)]: a tap is a press let go within
    0.8 s that hardly moved; a hold, HOLD_SECS without moving; a drag, every move of a press that moved
    more than 12 px. hold_frac() is how far into a hold a press is (for a bar that fills)."""
    HOLD_SECS, TAP_SECS = 2.0, 0.3

    def __init__(self, touch, clock):
        self.touch, self.clock, self.press, self.last = touch, clock, None, None
        self.last_touch = clock.now()

    def poll(self):
        out, now = [], self.clock.now()
        for ev in self.touch.poll(now):
            kind, x, y = ev[0], ev[1], ev[2]
            self.last_touch = now
            if kind == "down":
                self.press = [now, x, y, False]; self.last = (x, y)
            elif kind == "move" and self.press:
                if abs(x - self.press[1]) + abs(y - self.press[2]) > 12: self.press[3] = True
                if self.press[3]: out.append(("drag", x, y, x - self.last[0], y - self.last[1]))
                self.last = (x, y)
            elif kind == "up" and self.press:
                held, moved = now - self.press[0], self.press[3]
                self.press = None
                if held < 0.8 and not moved: out.append(("tap", x, y))
        if self.press and not self.press[3] and now - self.press[0] >= self.HOLD_SECS:
            self.press = None; out.append(("hold",))
        return out

    def hold_frac(self):
        if not self.press or self.press[3]: return 0.0
        k = (self.clock.now() - self.press[0] - self.TAP_SECS) / (self.HOLD_SECS - self.TAP_SECS)
        return max(0.0, min(1.0, k))


class Shuffle:
    """0..n-1 in a random order: each once before any comes round again, and never the same one twice
    in a row (a model, a build, a fact)."""

    def __init__(self, n, rng=None):
        import random
        self.n, self.rng, self.bag, self.last = n, rng or random.Random(), [], None

    def next(self):
        if not self.bag:
            self.bag = list(range(self.n)); self.rng.shuffle(self.bag)
            if self.n > 1 and self.bag[-1] == self.last: self.bag[0], self.bag[-1] = self.bag[-1], self.bag[0]
        self.last = self.bag.pop()
        return self.last


# ---------------------------------------------------------------------- the boot splash

def stop_splash():
    """Stop the loading animation (the boot splash's dots, or the app picker's) before drawing."""
    try: pid = int(open("/var/run/splashanim.pid").read())
    except (OSError, ValueError): return
    try: os.kill(pid, signal.SIGTERM)
    except OSError: return
    for _ in range(50):
        try: os.kill(pid, 0)
        except OSError: return
        time.sleep(0.01)


# ---------------------------------------------------------------------- full-screen pages

PAGE_BG, BUTTON, BUTTON_LOW, TEXT, FAINT = (18, 21, 28), (62, 72, 92), (48, 56, 72), (245, 247, 250), (130, 140, 158)


def page_of_buttons(title, sub, buttons, accent, accent_text, cols=1):
    """A full-screen page: title, a line under it, buttons [(key, label)] (key "close" in the accent
    colour). Returns (picture, {key: box})."""
    from PIL import Image, ImageDraw
    img = Image.new("RGB", (W, H), PAGE_BG); d = ImageDraw.Draw(img)
    d.text((W // 2, 40), title, font=font(30, True), anchor="mm", fill=TEXT)
    if sub: d.text((W // 2, 74), sub, font=font(16), anchor="mm", fill=FAINT)
    top = 96 if sub else 84
    rows = (len(buttons) + cols - 1) // cols
    pitch = min(66, (H - top - 8) // max(1, rows))
    bw = 440 if cols == 1 else min(230, (W - 40 - (cols - 1) * 14) // cols)
    gap = 14
    x0 = (W - cols * bw - (cols - 1) * gap) // 2
    boxes = {}
    for i, (k, label) in enumerate(buttons):
        r, c = divmod(i, cols)
        box = (x0 + c * (bw + gap), top + r * pitch, x0 + c * (bw + gap) + bw, top + r * pitch + pitch - 10)
        boxes[k] = box
        gold = k == "close"
        d.rounded_rectangle(box, radius=14, fill=accent if gold else BUTTON_LOW)
        f, lines = fit_label(d, label, bw - 28, box[3] - box[1] - 6)
        d.multiline_text(((box[0] + box[2]) / 2, (box[1] + box[3]) / 2), "\n".join(lines), font=f, anchor="mm",
                         align="center", spacing=2, fill=accent_text if gold else TEXT)
    return img, boxes


def fit_label(d, label, width, height):
    """(font, lines): label on one line at the largest size from 22 down to 14 that fits width, else on two
    lines (when the button is tall enough), else cut short with "…". Never wider than the button."""
    for size in (22, 20, 18, 16, 14):
        f = font(size, True)
        if d.textlength(label, font=f) <= width and size * 1.2 <= height: return f, [label]
    for size in (18, 16, 14):
        f = font(size, True)
        if size * 2.4 + 2 > height: continue
        lines = wrap(d, label, f, width)
        if len(lines) <= 2 and all(d.textlength(l, font=f) <= width for l in lines): return f, lines
    f = font(14, True); s = label
    while s and d.textlength(s + "…", font=f) > width: s = s[:-1]
    return f, [s.rstrip() + "…" if s != label else s]


class ButtonTaps:
    """Taps on a page of buttons that just opened: a tap is a press that starts on this page and is let go on
    the same button. The finger that opened the page (held two seconds for Settings, or the tap on the page
    before) is never one: its lift is ignored, and so is any press in the first half second, or within 0.3 s
    of a lift (a resistive screen can report a short bounce as the finger comes off)."""
    SETTLE_SECS, BOUNCE_SECS = 0.5, 0.3

    def __init__(self, touch, clock):
        self.touch, self.clock = touch, clock
        self.quiet_until = clock.now() + self.SETTLE_SECS
        self.down_on = None                        # (the button a press here started on: "" for none)

    def poll(self, boxes):
        """[key] of the buttons tapped since the last poll."""
        out, now = [], self.clock.now()
        for ev in self.touch.poll(now):
            kind, x, y = ev[0], ev[1], ev[2]
            if kind == "down":
                self.down_on = (hit(boxes, x, y) or "") if now >= self.quiet_until else None
            elif kind == "up":
                was, self.down_on = self.down_on, None
                self.quiet_until = max(self.quiet_until, now + self.BOUNCE_SECS)
                if was and hit(boxes, x, y) == was: out.append(was)
        return out


def hit(boxes, x, y, slop=8):
    for k, (x0, y0, x1, y1) in boxes.items():
        if x0 - slop <= x <= x1 + slop and y0 - slop <= y <= y1 + slop: return k
    return None


def settings_loop(show, touch, clock, options, picker, device, accent, accent_text, title="Settings"):
    """Settings: options [(key, label_fn, on_tap)] (on_tap changes and saves the setting; the page is
    drawn again with the new labels), then Device settings ›, Apps › (when the system package has them),
    Close. show(img) puts a full-screen picture up. Returns when closed (or after a minute untouched);
    Device and Apps start the system's page, which stops this app."""
    keys = [o[0] for o in options] + (["device"] if os.access(device, os.X_OK) else []) + (["apps"] if os.access(picker, os.X_OK) else []) + ["close"]
    acts = {o[0]: o for o in options}
    def draw():
        labels = [(k, acts[k][1]() if k in acts else {"device": "Device settings ›", "apps": "Apps ›", "close": "Close"}[k]) for k in keys]
        img, boxes = page_of_buttons(title, None, labels, accent, accent_text)
        show(img); return boxes
    boxes = draw(); opened = clock.now(); taps = ButtonTaps(touch, clock)
    while clock.now() - opened < 60:
        for k in taps.poll(boxes):
            if k == "close": return
            if k in ("device", "apps"):
                subprocess.Popen([device if k == "device" else picker], start_new_session=True, stdin=subprocess.DEVNULL,
                                 stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                time.sleep(30)                                   # (it stops this app)
                return
            acts[k][2](); boxes = draw(); opened = clock.now()
        if SIM: return
        time.sleep(0.03)


def choose(show, touch, clock, title, sub, buttons, accent, accent_text, timeout=60, cols=1):
    """A page of buttons: the key tapped, or None after timeout seconds untouched."""
    img, boxes = page_of_buttons(title, sub, buttons, accent, accent_text, cols)
    show(img); start = clock.now(); taps = ButtonTaps(touch, clock)
    while clock.now() - start < timeout:
        for k in taps.poll(boxes): return k
        if SIM: return None
        time.sleep(0.03)
    return None


def hold_bar(img_bg, box, k):
    """The hold bar (press and hold for Settings) k of it filled, over a crop of the background: the
    picture to show at box (as the countdown apps and Cube school draw it), or the plain crop at k 0."""
    from PIL import ImageDraw
    x0, y0, x1, y1 = box
    img = img_bg.crop(box)
    if k > 0:
        img = img.point(lambda v: v * 140 >> 8)
        fill = int(round((x1 - x0) * k))
        if fill: ImageDraw.Draw(img).rectangle((0, 0, fill - 1, y1 - y0), fill=(244, 238, 222))
    return img


# ---------------------------------------------------------------------- hands off: the frame loop, daylight

def hands_off_loop(clock, presses, backlight, fps, step, on_hold, draw_hold):
    """Frames until killed (or APP_SIM's seconds): step(dt) each one; taps do nothing; a press held
    two seconds calls on_hold (Settings), draw_hold(k) draws the hold bar as it fills (k 0..1)."""
    frame = 1.0 / fps
    while True:
        t0 = clock.now()
        if SIM and clock.t >= SIM: break
        for ev in presses.poll():
            if ev[0] == "hold": draw_hold(0); on_hold()
        draw_hold(presses.hold_frac())
        step(frame)
        if not SIM: backlight.update(clock.now())
        if SIM: clock.advance(frame)
        else:
            dt = frame - (time.monotonic() - t0)
            if dt > 0: time.sleep(dt)


def daylight(wall):
    """How light it is outside at this time (Unix time, local): 1 day, 0 night, between at dawn
    (6:00-7:30) and dusk (18:00-19:30), a little later in summer, earlier in winter."""
    lt = time.localtime(wall)
    h = lt.tm_hour + lt.tm_min / 60 + lt.tm_sec / 3600
    import math
    shift = 1.0 * math.cos((lt.tm_yday - 172) / 365.25 * 2 * math.pi)  # (+1 h at midsummer, -1 h at midwinter: northern)
    up, down = 6.0 - shift * 0.5, 18.0 + shift
    if h < up or h > down + 1.5: return 0.0
    if h < up + 1.5: return (h - up) / 1.5
    if h > down: return 1 - (h - down) / 1.5
    return 1.0


# ---------------------------------------------------------------------- KFx: fx/kidfx.c's drawing

def rgb32(c):
    return (int(c[0]) << 16) | (int(c[1]) << 8) | int(c[2])


class KFx:
    """The app's drawing library (fx/lib<name>.so: kidfx.c and the app's own shapes; env PREFIX_LIB
    and PREFIX_FB on a desktop: the library, and a plain file for the screen). The kfx_ calls are on
    self.f; ell/line/poly/... take colours as (r, g, b)."""

    def __init__(self, here, name, prefix):
        import ctypes
        lib = os.environ.get(prefix + "_LIB") or os.path.join(here, "fx", "lib%s.so" % name)
        f = self.f = ctypes.CDLL(lib)
        F, I, U, P = ctypes.c_float, ctypes.c_int, ctypes.c_uint32, ctypes.c_char_p
        for fn, args in (("kfx_open", [P]), ("kfx_blit", [I, I, I, I, P, I]), ("kfx_read", [I, I, I, I, P]),
                         ("kfx_light", [I]), ("kfx_night", [U]), ("kfx_shade", [I]), ("kfx_alpha", [I]),
                         ("kfx_ell", [F, F, F, F, F, U]), ("kfx_line", [F, F, F, F, F, U]), ("kfx_ring", [F, F, F, F, U]),
                         ("kfx_poly", [ctypes.POINTER(F), I, U]), ("kfx_spr", [I, F, F, I]), ("kfx_sprite", [I, I, I, P]),
                         ("kfx_custom", [I, F, F, F, F, F, F, F, F]), ("kfx_dirty", [I, I, I, I])):
            getattr(f, fn).argtypes = args
        self._fa = ctypes.c_float * 64
        if f.kfx_open(os.environ.get(prefix + "_FB", "/dev/fb0").encode()) != 0: sys.exit("%s: couldn't open the screen" % name)
        f.kfx_rotate(int(rotated(device_conf(here))))                     # (the screen upside down: open_touch turns presses)
        self.group, self.clear, self.frame, self.forget = f.kfx_group, f.kfx_clear, f.kfx_frame, f.kfx_forget
        self.shade, self.alpha, self.dirty = f.kfx_shade, f.kfx_alpha, f.kfx_dirty

    def blit(self, img, x, y, to_screen=False):
        """A picture into the background; to the screen with the next frame (to_screen: at once, for a whole screen)."""
        img = img.convert("RGB"); self.f.kfx_blit(x, y, img.width, img.height, img.tobytes(), 1 if to_screen else 0)
        if not to_screen: self.f.kfx_dirty(x, y, img.width, img.height)

    def page(self, img):
        """A whole-screen picture (a Settings page), at once."""
        self.blit(img, 0, 0, to_screen=True); self.f.kfx_forget()

    def light(self, k, night=(12, 24, 48)):
        self.f.kfx_light(int(256 * max(0.0, min(1.0, k)))); self.f.kfx_night(rgb32(night))

    def sprite(self, sid, img):
        img = img.convert("RGBA"); self.f.kfx_sprite(sid, img.width, img.height, img.tobytes())

    def ell(self, x, y, a, b, rgb, ang=0.0): self.f.kfx_ell(x, y, a, b, ang, rgb32(rgb))
    def dot(self, x, y, r, rgb): self.f.kfx_ell(x, y, r, r, 0.0, rgb32(rgb))
    def line(self, x0, y0, x1, y1, w, rgb): self.f.kfx_line(x0, y0, x1, y1, w, rgb32(rgb))
    def ring(self, x, y, r, w, rgb): self.f.kfx_ring(x, y, r, w, rgb32(rgb))
    def spr(self, sid, x, y, flip=False): self.f.kfx_spr(sid, x, y, 1 if flip else 0)

    def poly(self, pts, rgb):
        """A convex polygon: [(x, y), ...] (up to 32 corners)."""
        a = self._fa(); n = min(len(pts), 32)
        for i in range(n): a[2 * i], a[2 * i + 1] = pts[i]
        self.f.kfx_poly(a, n, rgb32(rgb))
