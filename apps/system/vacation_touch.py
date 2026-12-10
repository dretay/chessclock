"""Touch input for the countdown, its Settings screen and the app picker.

Touch: the board's NS2009 resistive touch chip, polled over I2C (the same chip and the same
tested reading sequence as the chess clock's, apps/chess/fbclock.py). Calibration comes from the
TOUCH_* keys in vacation.conf.

EvdevTouch: without the chip, a touch screen Linux has as an input device (/dev/input/event*: one with
absolute X and Y, such as a USB touch controller: Adafruit's TFP401 HDMI board's, on the Pi Zero W built
with tools/build/build.sh --usb-touch). Calibrated the same way (TOUCH_*, Settings > Calibrate touch), its
raw readings the device's own; it's looked for again every few seconds, so it can be plugged in later.

ScriptTouch: for previews on a desktop. Reads presses from a file, one per line:
    START_SECONDS X Y HOLD_SECONDS
(# starts a comment). Times are on the shared preview clock (VACATION_SIM_CLOCK), so a script can
open Settings, tap through it and come back to the countdown.

poll() returns a list of events: ("down", x, y), ("move", x, y), ("up", x, y).

Turned: a display mounted upside down (device.conf ROTATE=1: Settings > Device › > Display › > Rotate screen).
The apps that draw with vacfx (vfx_rotate) wrap their touch in it (turned()), so presses land where the
turned picture is. Presses are turned whatever they came from: the Remote shows the screen as it is.
"""
import fcntl, os, struct, sys, time


class Touch:
    I2C_SLAVE = 0x0703                 # ioctl: set the address for read/write
    ADDRESS = 0x48
    CMD_X, CMD_Y, CMD_Z1, CMD_Z2 = 0xC0, 0xD0, 0xE0, 0xF0
    PRESS_Z1 = 150                     # pressure: idle reads <60, a press 300+
    MIN_SAMPLES = 3                    # a press counts after 3 steady readings
    MAX_SPREAD = 300                   # (raw units, ~60px): noise jumps around
    RELEASE_SECS = 0.12                # no pressure for this long = released

    def __init__(self, bus, conf, width=800, height=480):
        self.fd = os.open(bus, os.O_RDWR)
        fcntl.ioctl(self.fd, self.I2C_SLAVE, self.ADDRESS)
        self._measure(self.CMD_Z1)     # raises OSError if the chip doesn't answer
        self.width, self.height = width, height
        self.samples, self.down, self.quiet, self.last_pressed, self.pos = [], False, 0, 0.0, (0, 0)
        self.raw = (0, 0)                  # the raw reading behind the last press (for calibrating)
        def num(k, d):
            try: return int(conf.get(k, d))
            except ValueError: return d
        self.cfg = {k: num(k, d) for k, d in (("TOUCH_X_MIN", 0), ("TOUCH_X_MAX", 4095), ("TOUCH_Y_MIN", 0),
                                               ("TOUCH_Y_MAX", 4095), ("TOUCH_SWAP_XY", 0))}

    @classmethod
    def open(cls, conf):
        if os.environ.get("VACATION_TOUCH_SCRIPT"):
            return ScriptTouch(os.environ["VACATION_TOUCH_SCRIPT"])
        if os.environ.get("VACATION_TOUCH_PIPE"):
            return PipeTouch(os.environ["VACATION_TOUCH_PIPE"])
        bus = os.environ.get("VACATION_TOUCH_BUS", "/dev/i2c-0")
        try:
            real = cls(bus, conf)
        except OSError as e:
            print("vacation: no touch chip on %s: %s" % (bus, e), file=sys.stderr, flush=True)
            real = EvdevTouch(conf) if os.path.isdir("/sys/class/input") else None
        # (the Mac's Remote, over USB: presses written into REMOTE_TOUCH, beside the real ones)
        return WithRemote(real, RemoteTouch(REMOTE_TOUCH)) if os.path.isdir("/apps/system") else real

    def _measure(self, cmd):
        os.write(self.fd, bytes([cmd]))
        hi, lo = os.read(self.fd, 2)
        return (hi << 4) | (lo >> 4)   # 12-bit result

    def to_screen(self, rx, ry):
        c = self.cfg
        if c["TOUCH_SWAP_XY"]: rx, ry = ry, rx
        x = (rx - c["TOUCH_X_MIN"]) * self.width / ((c["TOUCH_X_MAX"] - c["TOUCH_X_MIN"]) or 1)
        y = (ry - c["TOUCH_Y_MIN"]) * self.height / ((c["TOUCH_Y_MAX"] - c["TOUCH_Y_MIN"]) or 1)
        return min(self.width - 1, max(0, int(x))), min(self.height - 1, max(0, int(y)))

    def poll(self, now=None):
        try:
            # X, Y, Z1, Z2 in this order (reading pressure alone straight after idle misses presses)
            x, y = self._measure(self.CMD_X), self._measure(self.CMD_Y)
            pressed = self._measure(self.CMD_Z1) >= self.PRESS_Z1
            self._measure(self.CMD_Z2)
        except OSError:
            return []
        now = time.monotonic()
        if pressed:
            self.quiet, self.last_pressed = 0, now
            self.samples = (self.samples + [(x, y)])[-8:]
            if len(self.samples) < self.MIN_SAMPLES: return []
            recent = self.samples[-self.MIN_SAMPLES:]
            xs, ys = sorted(p[0] for p in recent), sorted(p[1] for p in recent)
            if not self.down:
                if max(xs[-1] - xs[0], ys[-1] - ys[0]) <= self.MAX_SPREAD:
                    self.down = True; self.raw = (xs[1], ys[1]); self.pos = self.to_screen(xs[1], ys[1])
                    return [("down",) + self.pos]
                return []
            sx, sy = self.to_screen(xs[1], ys[1])
            if abs(sx - self.pos[0]) + abs(sy - self.pos[1]) >= 4:      # ignore jitter
                self.pos = (sx, sy); return [("move",) + self.pos]
            return []
        if not self.samples: return []
        # pressure dips briefly mid-press: only call it released after a short quiet spell
        self.quiet += 1
        if self.quiet < 2 or now - self.last_pressed < self.RELEASE_SECS: return []
        was_down, self.down, self.samples, self.quiet = self.down, False, [], 0
        return [("up",) + self.pos] if was_down else []


class EvdevTouch:
    """A touch screen that's a Linux input device (see the module docstring): its absolute X/Y (or the
    first multi-touch contact's) and BTN_TOUCH (or BTN_LEFT: a controller that says it's a mouse), as
    down/move/up in screen pixels."""
    EV_SYN, EV_KEY, EV_ABS = 0, 1, 3
    ABS_X, ABS_Y, ABS_MT_X, ABS_MT_Y = 0x00, 0x01, 0x35, 0x36
    BTN_LEFT, BTN_TOUCH = 0x110, 0x14A
    EVENT = struct.Struct("llHHi")                 # struct input_event: time (two longs), type, code, value
    RESCAN_SECS = 3

    def __init__(self, conf, width=800, height=480):
        self.width, self.height = width, height
        self.fd, self.name, self.next_scan = None, None, 0.0
        self.x = self.y = 0; self.touching = self.down = False
        self.pos, self.raw, self.buf = (0, 0), (0, 0), b""
        self.conf = conf
        self.cfg = self._cfg(0, 4095, 0, 4095)
        self._find()

    def _cfg(self, x0, x1, y0, y1):
        def num(k, d):
            try: return int(self.conf.get(k, d))
            except (ValueError, TypeError): return d
        return {k: num(k, d) for k, d in (("TOUCH_X_MIN", x0), ("TOUCH_X_MAX", x1), ("TOUCH_Y_MIN", y0),
                                           ("TOUCH_Y_MAX", y1), ("TOUCH_SWAP_XY", 0))}

    @staticmethod
    def _absinfo(fd, code):
        """(min, max) of an absolute axis: EVIOCGABS(code), struct input_absinfo (six ints)."""
        buf = bytearray(24)
        fcntl.ioctl(fd, (2 << 30) | (24 << 16) | (ord("E") << 8) | (0x40 + code), buf)
        return struct.unpack("6i", buf)[1:3]

    def _find(self):
        """Open the first input device with absolute X and Y (a touch screen, not a keyboard or the HDMI's
        remote control)."""
        self.next_scan = time.monotonic() + self.RESCAN_SECS
        base = "/sys/class/input"
        for ev in sorted(os.listdir(base) if os.path.isdir(base) else [], key=lambda n: (len(n), n)):
            if not ev.startswith("event"): continue
            try:
                bits = int(open(os.path.join(base, ev, "device", "capabilities", "abs")).read().split()[-1], 16)
            except (OSError, ValueError, IndexError): continue
            if bits & 3 != 3: continue
            try:
                fd = os.open("/dev/input/" + ev, os.O_RDONLY | os.O_NONBLOCK)
                (x0, x1), (y0, y1) = self._absinfo(fd, self.ABS_X), self._absinfo(fd, self.ABS_Y)
            except OSError: continue
            try: self.name = open(os.path.join(base, ev, "device", "name")).read().strip()
            except OSError: self.name = ev
            self.fd, self.cfg = fd, self._cfg(x0, x1, y0, y1)
            print("vacation: touch: %s (/dev/input/%s, x %d-%d, y %d-%d)" % (self.name, ev, x0, x1, y0, y1), file=sys.stderr, flush=True)
            return True
        return False

    def to_screen(self, rx, ry):
        return Touch.to_screen(self, rx, ry)

    def poll(self, now=None):
        if self.fd is None:
            if time.monotonic() < self.next_scan or not self._find(): return []
        try:
            data = os.read(self.fd, self.EVENT.size * 64)
        except BlockingIOError:
            return []
        except OSError:                                              # (unplugged: look for it again)
            try: os.close(self.fd)
            except OSError: pass
            self.fd = None; self.buf = b""
            was_down, self.down, self.touching = self.down, False, False
            print("vacation: touch: %s went away" % self.name, file=sys.stderr, flush=True)
            return [("up",) + self.pos] if was_down else []
        self.buf += data
        out, n = [], self.EVENT.size
        while len(self.buf) >= n:
            _, _, typ, code, value = self.EVENT.unpack(self.buf[:n]); self.buf = self.buf[n:]
            if typ == self.EV_ABS:
                if code in (self.ABS_X, self.ABS_MT_X): self.x = value
                elif code in (self.ABS_Y, self.ABS_MT_Y): self.y = value
            elif typ == self.EV_KEY and code in (self.BTN_TOUCH, self.BTN_LEFT):
                self.touching = value != 0
            elif typ == self.EV_SYN and code == 0:                   # (SYN_REPORT: one whole reading)
                p = self.to_screen(self.x, self.y)
                if self.touching and not self.down:
                    self.down, self.raw, self.pos = True, (self.x, self.y), p; out.append(("down",) + p)
                elif self.touching and abs(p[0] - self.pos[0]) + abs(p[1] - self.pos[1]) >= 4:
                    self.pos = p; out.append(("move",) + p)
                elif not self.touching and self.down:
                    self.down = False; out.append(("up",) + self.pos)
        return out


class ScriptTouch:
    """Presses played back from a file, on the preview clock (see the module docstring)."""

    def __init__(self, path):
        self.presses = []
        for line in open(path):
            line = line.split("#", 1)[0].split()
            if len(line) == 4: self.presses.append(tuple(float(v) for v in line))
        self.active = None
        self.raw = (0, 0)
        self.cfg = {"TOUCH_X_MIN": 0, "TOUCH_X_MAX": 4096, "TOUCH_Y_MIN": 0, "TOUCH_Y_MAX": 4096, "TOUCH_SWAP_XY": 0}

    def poll(self, now):
        if self.active is not None:
            t0, x, y, hold = self.active
            if now >= t0 + hold: self.active = None; return [("up", int(x), int(y))]
            return []
        for p in self.presses:
            if p[0] <= now < p[0] + p[3]:
                self.presses.remove(p); self.active = p; self.raw = (int(p[1] * 4096 / 800), int(p[2] * 4096 / 480))
                return [("down", int(p[1]), int(p[2]))]
        return []


REMOTE_TOUCH = "/tmp/remote-touch"


class RemoteTouch:
    """Presses from the Mac's Remote (tools/preview/remote.py, over the USB console): "down X Y", "move X Y"
    and "up X Y" lines appended to a file in RAM (a file, not a pipe: writing to it never waits, whether
    or not an app is reading). Lines already there when it starts are left: they were for an app before."""

    def __init__(self, path):
        self.path = path
        try: self.at = os.path.getsize(path)
        except OSError: self.at = 0
        self.buf = b""

    def poll(self, now=None):
        try: size = os.path.getsize(self.path)
        except OSError: return []
        if size < self.at: self.at, self.buf = 0, b""          # (emptied by the Mac: from the start again)
        if size == self.at: return []
        with open(self.path, "rb") as f:
            f.seek(self.at); data = f.read(size - self.at)
        self.at = size; self.buf += data
        out = []
        while b"\n" in self.buf:
            line, self.buf = self.buf.split(b"\n", 1)
            p = line.split()
            if len(p) == 3 and p[0] in (b"down", b"move", b"up") and p[1].isdigit() and p[2].isdigit():
                out.append((p[0].decode(), min(int(p[1]), 799), min(int(p[2]), 479)))
        return out


class WithRemote:
    """The touch screen, and the Mac's Remote beside it: either one's presses."""

    def __init__(self, real, remote):
        self.real, self.remote = real, remote

    def poll(self, now=None):
        return (self.real.poll(now) if self.real else []) + self.remote.poll(now)

    def __getattr__(self, name):                                   # (raw, cfg, ...: the real screen's, for calibrating)
        if self.real is None: raise AttributeError(name)
        return getattr(self.real, name)


class PipeTouch:
    """Presses from the desktop previewer (tools/preview/preview.py): "down X Y", "move X Y" and
    "up X Y" lines, in screen pixels, from a named pipe (VACATION_TOUCH_PIPE)."""

    def __init__(self, path):
        self.fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK)
        self.buf = b""
        self.raw = (0, 0)
        self.cfg = {"TOUCH_X_MIN": 0, "TOUCH_X_MAX": 4096, "TOUCH_Y_MIN": 0, "TOUCH_Y_MAX": 4096, "TOUCH_SWAP_XY": 0}

    def poll(self, now=None):
        try: self.buf += os.read(self.fd, 4096)
        except (BlockingIOError, OSError): pass
        out = []
        while b"\n" in self.buf:
            line, self.buf = self.buf.split(b"\n", 1)
            p = line.split()
            if len(p) == 3 and p[0] in (b"down", b"move", b"up"):
                x, y = int(p[1]), int(p[2])
                self.raw = (x * 4096 // 800, y * 4096 // 480)
                out.append((p[0].decode(), x, y))
        return out


def rotation(conf):
    """The device's ROTATE setting (device.conf, in every app's settings): True, the screen is upside down."""
    return str((conf or {}).get("ROTATE", "0")).strip() == "1"


def turned(tp, on):
    """tp, its presses turned round while .on (for an app that draws with vfx_rotate); None stays None."""
    return Turned(tp, on) if tp is not None else None


class Turned:
    """A touch screen's presses, turned round (the screen upside down) while .on. Everything else (raw, cfg,
    down: for calibrating) is the screen's own."""

    def __init__(self, tp, on, width=800, height=480):
        self.tp, self.on, self.width, self.height = tp, bool(on), width, height

    def poll(self, now=None):
        evs = self.tp.poll(now)
        if not self.on or not evs: return evs
        return [(ev, self.width - 1 - x, self.height - 1 - y) for ev, x, y in evs]

    def __getattr__(self, name):
        return getattr(self.tp, name)
