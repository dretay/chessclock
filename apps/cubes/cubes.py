"""Cube school: twisty puzzles solved step by step on the screen, with the method explained as it goes.

The left of the screen is the puzzle, turning (drawn by fx/cubefx.c); the right is the lesson: which
step of the method this is and what it's for, the caption for what's happening now, and the turns
it takes as chips, the one turning lit. It plays by itself: scramble, solve, celebrate, again.

Touch: a tap pauses (and shows prev / play / next: step back or on a part at a time, the turns run
backwards or forwards); a tap on the cube while paused plays on. Press and hold two seconds for
Settings (speed; Device settings and Apps, the system package's).

On a desktop (tools/preview/preview.py runs it with its own screen file and touch pipe):
  CUBES_FB          the screen: /dev/fb0, or a plain file (800x480 XRGB)
  CUBES_LIB         fx/libcubefx.so (.dylib on a Mac)
  CUBES_FONTS       the DejaVu fonts' folder (else FBCLOCK_FONTS, else the board's)
  CUBES_SIM=SECS    don't wait: run SECS of simulated time as fast as possible, then exit (tools/snap.py)
  CUBES_SEED        the scrambles' random seed
"""
import ctypes, math, os, random, signal, subprocess, sys, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
SYSTEM = os.environ.get("APP_SYSTEM") or ("/apps/system" if os.path.isdir("/apps/system") else os.path.join(HERE, "..", "system"))
sys.path.insert(0, HERE)
sys.path.insert(1, SYSTEM)

from PIL import Image, ImageDraw, ImageFont   # noqa: E402
import cfop, ortega, roux, yau, fto, megaminx, puzzle, square1, pyraminx, skewb, solve2, solve3, solve4, solve5   # noqa: E402

# the puzzles: what Settings > Puzzles offers, and what each plays (in turn)
PUZZLES = {"all": (3, 2, 4, 5, "P", "S", "M", "O", "Q"), "3": (3,), "2": (2,), "4": (4,), "5": (5,), "P": ("P",), "S": ("S",), "M": ("M",), "O": ("O",), "Q": ("Q",)}
PUZZLE_LABELS = {"all": "All", "3": "3\u00d73 only", "2": "2\u00d72 only", "4": "4\u00d74 only", "5": "5\u00d75 only", "P": "Pyraminx only",
                 "S": "Skewb only", "M": "Megaminx only", "O": "Octahedron only", "Q": "Square-1 only"}
# Settings > Methods: the beginner methods, the speedcubers' (advanced), or both in turn, for the puzzles
# that have both. In the play order, "3C" is a 3x3 solved by CFOP, "3R" by Roux, "2O" a 2x2 by Ortega, "4Y"
# a 4x4 by Yau.
ADVANCED = {"3C": (3, cfop), "3R": (3, roux), "2O": (2, ortega), "4Y": (4, yau)}
METHOD_ORDER = {"beginner": {}, "advanced": {3: ("3C", "3R"), 2: ("2O",), 4: ("4Y",)},
                "both": {3: (3, "3C", 3, "3R"), 2: (2, "2O"), 4: (4, "4Y")}}
METHOD_LABELS = {"beginner": "Beginner", "advanced": "Advanced", "both": "Both, in turn"}
METHODS = {2: solve2, 3: solve3, 4: solve4, 5: solve5, "P": pyraminx, "S": skewb, "M": megaminx, "O": fto, "Q": square1}

W, H = 800, 480
DATA = os.environ.get("APP_DATA") or os.path.join(HERE, ".data")
CONF = os.path.join(DATA, "cubes.conf")
PICKER = os.environ.get("APP_PICKER", os.path.join(SYSTEM, "pick"))
DEVICE = os.environ.get("APP_DEVICE", os.path.join(SYSTEM, "device"))
SIM = float(os.environ.get("CUBES_SIM", "0") or 0)

# colours
BG_TOP, BG_BOTTOM = (48, 57, 74), (12, 14, 19)
PANEL = (24, 28, 38)
TEXT, DIM, FAINT = (245, 247, 250), (200, 206, 218), (130, 140, 158)
GOLD, GOLD_TEXT = (255, 196, 0), (20, 20, 24)
CHIP, CHIP_DONE, CHIP_DONE_TEXT = (58, 66, 82), (36, 42, 54), (112, 120, 136)
GREEN = (90, 190, 120)

# the layout: the puzzle on the left, the lesson's panel on the right
CUBE_BOX = (0, 98, 470, 422)                     # (below the clock)
CUBE_CX, CUBE_CY = 238, 250
CUBE_SPAN = 186                                  # the puzzle's width, in pixels (before perspective)
CLOCK_BOX = (18, 14, 300, 92)                    # the time, as a speedcube timer's display
HOLD_BAR = (99, 100, 219, 103)                    # press and hold: a bar fills under the clock (as in the countdown apps)
TAP_SECS = 0.3                                    # (the bar only shows after this: a tap shows nothing)
PX0, PY0, PX1, PY1 = 470, 14, 786, 466          # the panel
TX = PX0 + 22                                    # its text's left edge
TW = PX1 - 22 - TX                               # and width
AREA_HEAD = (PX0 + 6, 22, PX1 - 6, 226)          # puzzle + step + title + what the step is for
AREA_CAPTION = (PX0 + 6, 226, PX1 - 6, 272)      # what's happening now
AREA_CHIPS = (PX0 + 6, 274, PX1 - 6, 378)        # the turns, as chips (up to three rows)
AREA_DOTS = (PX0 + 6, 380, PX1 - 6, 410)         # the method's steps, as dots
AREA_CONTROLS = (PX0 + 6, 410, PX1 - 6, 462)     # prev / play / next (paused), else a hint
AREA_MOVE = (20, 424, 466, 476)                  # under the puzzle: the turn, big, and in words

SPEEDS = {  # move, whole-cube turn, gap after a move, a step's reading time, a part's
    "slow": (1.3, 1.6, 0.6, 9.0, 2.2),          # (about 1.9 s a turn, gap included)
    "normal": (0.85, 1.1, 0.35, 6.0, 1.5),      # (1.2 s)
    "fast": (0.5, 0.7, 0.18, 4.0, 0.9),         # (0.7 s)
    "veryfast": (0.26, 0.36, 0.08, 2.5, 0.5),   # (0.35 s)
}
SPEED_LABELS = {"slow": "Slow", "normal": "Normal", "fast": "Fast", "veryfast": "Very fast"}
SCRAMBLE_MOVE, SEEK_MOVE = 0.16, 0.14
HOLD_SECS = 2.0                                  # press this long for Settings
# Settings > Wizard: one puzzle by one method, picked, then Again or Done
WIZ_PUZZLES = [(2, "2\u00d72"), (3, "3\u00d73"), (4, "4\u00d74"), (5, "5\u00d75"), ("P", "Pyraminx"), ("S", "Skewb"),
               ("M", "Megaminx"), ("O", "Octahedron"), ("Q", "Square-1")]
WIZ_METHODS = {2: [(2, "Beginner"), ("2O", "Ortega")], 3: [(3, "Beginner"), ("3C", "CFOP"), ("3R", "Roux")],
               4: [(4, "Beginner"), ("4Y", "Yau")]}
WIZARD_SECS = 30                                 # a wizard screen with nothing picked: back to the usual loop
WIZARD_END_SECS = 60                             # solved: Again or Done, this long
RESUME_SECS = 90                                 # paused this long without a touch: play on

FACE_WORDS = {"R": "right face", "L": "left face", "U": "top face", "D": "bottom face", "F": "front face", "B": "back face"}


def describe(m):
    """A turn in words, under the big notation."""
    base, q = m.rstrip("'2"), ("2" if m.endswith("2") else ("'" if m.endswith("'") else ""))
    if base in ("x", "y", "z"):
        return {("y", ""): "whole cube: turn it left", ("y", "'"): "whole cube: turn it right", ("y", "2"): "whole cube: turn it around",
                ("x", ""): "whole cube: tip the front up", ("x", "'"): "whole cube: tip the front down", ("x", "2"): "whole cube: turn it over",
                ("z", ""): "whole cube: roll it right", ("z", "'"): "whole cube: roll it left", ("z", "2"): "whole cube: roll it over"}[(base, q)]
    if base in ("M", "E", "S"):                     # (the middle slices turn as L, D and F do)
        return {("M", ""): "middle slice: the front goes down", ("M", "'"): "middle slice: the front goes up",
                ("M", "2"): "middle slice, half turn", ("E", ""): "equator slice: the front goes right",
                ("E", "'"): "equator slice: the front goes left", ("E", "2"): "equator slice, half turn",
                ("S", ""): "standing slice, clockwise", ("S", "'"): "standing slice, counter-clockwise",
                ("S", "2"): "standing slice, half turn"}[(base, q)]
    if base[0].isdigit():
        return FACE_WORDS[base[1]].replace(" face", "") + " %s layers" % {"3": "three"}.get(base[0], base[0]) + \
            {"": ", clockwise", "'": ", counter-clockwise", "2": ", half turn"}[q]
    face = FACE_WORDS.get(base[0].upper(), base)
    if base.endswith("w"): face = face.replace(" face", "") + " two layers"
    elif base.islower(): face = face.replace(" face", "") + " inner slice"
    return face + {"": ", clockwise", "'": ", counter-clockwise", "2": ", half turn"}[q]


class CubeKind:
    """What the app needs to know about one puzzle: an n-cube."""
    def __init__(self, n):
        self.n, self.method, self.name = n, METHODS[n], "%d\u00d7%d" % (n, n)
        self.scale, self.persp = float(CUBE_SPAN) / n, 9.0 + 2 * n
        self.view, self.dy = None, 0
        self.intro = {2: " A 2\u00d72 is a 3\u00d73 with only its corners: the same steps, fewer of them.",
                      4: " A 4\u00d74: build its centres, pair its edges, then it's a 3\u00d73.",
                      5: " A 5\u00d75: build its centres, pair its edges, then it's a 3\u00d73."}.get(n, "")
    def new_puzzle(self):
        c = puzzle.Cube(self.n)
        if self.n % 2 == 0: c.ref = ("U", "F", "R")        # (no centres: which way up it is, for after the solve)
        return c
    def geometry(self): return puzzle.cube_geometry(self.n)
    def describe(self, m): return describe(m)
    def invert(self, m): return puzzle.invert(m)
    def is_rotation(self, m): return m[0] in "xyz"


class PyraminxKind:
    method, name, n = pyraminx, "Pyraminx", "P"
    scale, persp = 100.0, 15.0
    view, dy = (-0.85, 0.42), 40                         # (green towards you, blue to the right; lower: its middle is a quarter up)
    intro = " A Pyraminx: four tips, four centres, six edges, and only a few steps."
    def new_puzzle(self): return pyraminx.Pyraminx()
    def geometry(self): return pyraminx.geometry()
    def describe(self, m): return pyraminx.describe(m)
    def invert(self, m): return pyraminx.invert(m)
    def is_rotation(self, m): return pyraminx.is_rotation(m)


class SkewbKind:
    method, name, n = skewb, "Skewb", "S"
    scale, persp = float(CUBE_SPAN) / 2, 10.0             # (a cube two units across)
    view, dy = None, 0
    intro = " A Skewb: a cube cut through its corners. Every turn moves half of it."
    def new_puzzle(self): return skewb.Skewb()
    def geometry(self): return skewb.geometry()
    def describe(self, m): return skewb.describe(m)
    def invert(self, m): return skewb.invert(m)
    def is_rotation(self, m): return skewb.is_rotation(m)


class MegaminxKind:
    method, name, n = megaminx, "Megaminx", "M"
    scale, persp = 110.0, 14.0
    view, dy = (-0.3, 0.45), 10
    intro = " A Megaminx: twelve faces, each turning a fifth."
    def new_puzzle(self): return megaminx.Megaminx()
    def geometry(self): return megaminx.geometry()
    def describe(self, m): return megaminx.describe(m)
    def invert(self, m): return megaminx.invert(m)
    def is_rotation(self, m): return megaminx.is_rotation(m)


class FTOKind:
    method, name, n = fto, "Octahedron", "O"
    scale, persp = 78.0, 14.0
    view, dy = (-0.5, 0.3), 10
    intro = " A Face Turning Octahedron: eight faces, each turning a third."
    def new_puzzle(self): return fto.FTO()
    def geometry(self): return fto.geometry()
    def describe(self, m): return fto.describe(m)
    def invert(self, m): return fto.invert(m)
    def is_rotation(self, m): return fto.is_rotation(m)


class Square1Kind:
    method, name, n = square1, "Square-1", "Q"
    scale, persp = float(CUBE_SPAN) / 2, 10.0             # (a cube two units across)
    view, dy = None, 0
    layers = (0.0, 1.0, 0.0, -square1.H, square1.H)       # (drawn a layer at a time: they stick out)
    intro = " A Square-1: the slash (/) turns half of it over."
    def new_puzzle(self): return square1.Square1()
    def geometry(self): return square1.geometry()
    def describe(self, m): return square1.describe(m)
    def invert(self, m): return square1.invert(m)
    def is_rotation(self, m): return square1.is_rotation(m)


KINDS = {"P": PyraminxKind, "S": SkewbKind, "M": MegaminxKind, "O": FTOKind, "Q": Square1Kind}
def kind_of(n): return KINDS[n]() if n in KINDS else CubeKind(n)


# ---------------------------------------------------------------------- fonts and text

FONT_DIR = os.environ.get("CUBES_FONTS") or os.environ.get("FBCLOCK_FONTS") or "/usr/share/fonts/dejavu"
_fonts = {}


def font(size, bold=False):
    k = (size, bold)
    if k not in _fonts:
        _fonts[k] = ImageFont.truetype(os.path.join(FONT_DIR, "DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf"), size)
    return _fonts[k]


def wrap(d, text, fnt, width):
    lines, line = [], ""
    for w in text.split():
        t = (line + " " + w).strip()
        if line and d.textlength(t, font=fnt) > width: lines.append(line); line = w
        else: line = t
    if line: lines.append(line)
    return lines


# ---------------------------------------------------------------------- the screen

def rotated(device):
    """The screen upside down (the device's ROTATE: Device settings > Display > Rotate screen), when the system
    package can turn presses round too."""
    if SIM: return False
    try:
        import vacation_touch
    except ImportError:
        return False
    return hasattr(vacation_touch, "turned") and vacation_touch.rotation(device)


class Screen:
    """The drawing library (fx/cubefx.c) and the background it draws over."""

    def __init__(self, rotated=False):
        lib = os.environ.get("CUBES_LIB") or os.path.join(HERE, "fx", "libcubefx.so")
        fx = self.fx = ctypes.CDLL(lib)
        F, I = ctypes.c_float, ctypes.c_int
        fx.cfx_open.argtypes = [ctypes.c_char_p]
        fx.cfx_blit.argtypes = [I, I, I, I, ctypes.c_char_p, I]
        fx.cfx_region.argtypes = [I, I, I, I]
        fx.cfx_view.argtypes = [F, F, F, I, I, F]
        fx.cfx_piece.argtypes = [F, F, F]
        fx.cfx_face.argtypes = [I, I, ctypes.POINTER(F), ctypes.c_uint32, I]
        fx.cfx_turn.argtypes = [F, F, F, F, F, F]
        fx.cfx_turn_angle.argtypes = [F]
        fx.cfx_layers.argtypes = [F, F, F, F, F]
        fx.cfx_highlight.argtypes = [I]
        fx.cfx_show.argtypes = [I, I, I, I]
        if fx.cfx_open(os.environ.get("CUBES_FB", "/dev/fb0").encode()) != 0:
            sys.exit("cubes: couldn't open the screen")
        fx.cfx_rotate(int(rotated))                              # (the screen upside down: presses turned too)
        fx.cfx_region(*CUBE_BOX)

    def blit(self, img, x, y, to_screen=True):
        img = img.convert("RGB")
        self.fx.cfx_blit(x, y, img.width, img.height, img.tobytes(), 1 if to_screen else 0)

    def load(self, geometry):
        """A puzzle's pieces (puzzle.cube_geometry)."""
        fx = self.fx
        fx.cfx_clear()
        for centre, faces in geometry:
            i = fx.cfx_piece(*centre)
            for corners, rgb, sticker in faces:
                flat = [c for v in corners for c in v]
                fx.cfx_face(i, len(corners), (ctypes.c_float * len(flat))(*flat), (rgb[0] << 16) | (rgb[1] << 8) | rgb[2], int(sticker))


def background():
    """The screen's background: a soft light behind the puzzle, and its shadow; and the panel."""
    small = Image.new("RGB", (200, 120))
    g = Image.radial_gradient("L").resize((440, 300))              # (bright in the middle, around the puzzle)
    cx, cy = CUBE_CX * 200 // W, CUBE_CY * 120 // H
    mask = g.crop((220 - cx, 150 - cy, 220 - cx + 200, 150 - cy + 120))
    small = Image.composite(Image.new("RGB", small.size, BG_BOTTOM), Image.new("RGB", small.size, BG_TOP), mask)
    from PIL import ImageFilter
    sh = Image.new("L", small.size, 0)
    sx, sy = CUBE_CX * 200 / W, (CUBE_CY + 168) * 120 / H
    ImageDraw.Draw(sh).ellipse((sx - 38, sy - 5, sx + 38, sy + 5), fill=170)
    sh = sh.filter(ImageFilter.GaussianBlur(4))
    small.paste((0, 0, 0), (0, 0), sh)
    img = small.resize((W, H), Image.BILINEAR)
    d = ImageDraw.Draw(img)
    d.rounded_rectangle((PX0, PY0, PX1, PY1), radius=18, fill=PANEL)
    return img


# ---------------------------------------------------------------------- the clock

LCD_ON, LCD_OFF, LCD_WINDOW = (150, 255, 200), (30, 44, 40), (18, 26, 24)
DIGITS = {"0": "abcdef", "1": "bc", "2": "abged", "3": "abgcd", "4": "fgbc", "5": "afgcd", "6": "afgedc", "7": "abc",
          "8": "abcdefg", "9": "abcdfg"}


def lcd(d, x, y, text, h, on, off=None):
    """Text (digits, ':', ' ') as slanted seven-segment digits, h pixels high, from (x, y); unlit
    segments in off (a real LCD shows them faintly), or not at all. Returns the width used."""
    w, t = h * 0.52, max(3.0, h * 0.13)
    g, k = t * 0.18, 0.10                                    # (the hairline between segments; the slant)
    def P(px, py): return (x + px + (h - py) * k, y + py)
    def hseg(py):
        xa, xb = t / 2 + g, w - t / 2 - g
        return [P(xa, py), P(xa + t / 2, py - t / 2), P(xb - t / 2, py - t / 2), P(xb, py), P(xb - t / 2, py + t / 2), P(xa + t / 2, py + t / 2)]
    def vseg(px, ya, yb):
        ya, yb = ya + g, yb - g
        return [P(px, ya), P(px + t / 2, ya + t / 2), P(px + t / 2, yb - t / 2), P(px, yb), P(px - t / 2, yb - t / 2), P(px - t / 2, ya + t / 2)]
    top, mid, bot, l, r = t / 2, h / 2, h - t / 2, t / 2, w - t / 2
    x0 = x
    for ch in text:
        if ch == ":":
            for py in (h * 0.3, h * 0.7):
                cx, cy = P(t * 0.7, py); rr = t * 0.5
                d.ellipse((cx - rr, cy - rr, cx + rr, cy + rr), fill=on)
            x += t * 1.4 + h * 0.12
            continue
        segs = {"a": hseg(top), "g": hseg(mid), "d": hseg(bot), "f": vseg(l, top, mid), "b": vseg(r, top, mid),
                "e": vseg(l, mid, bot), "c": vseg(r, mid, bot)}
        lit = DIGITS.get(ch, "")
        for sg, poly in segs.items():
            if sg in lit: d.polygon(poly, fill=on)
            elif off: d.polygon(poly, fill=off)
        x += w + h * 0.16
    return x - x0


class Clock:
    """The time, top left, as a speedcube timer's display: a black case, an LCD window, the hours and
    minutes big, the seconds small (and AM/PM, or nothing at 24-hour).

    The digits are drawn once, four times over size and scaled down (smooth slanted edges: Pillow's
    polygons have none), each on the LCD window with its unlit segments behind it, and kept: showing
    the time is pasting them. The case is drawn when the minute changes, the seconds every second."""
    BIG, SMALL, SS = 52, 26, 4

    def __init__(self, screen, bg):
        self.scr, self.bg = screen, bg
        self.shown_min = self.shown_sec = None
        self.h24 = False
        self.big = {c: self.glyph(c, self.BIG) for c in "0123456789 :"}
        self.small = {c: self.glyph(c, self.SMALL) for c in "0123456789"}
        x0, y0, x1, y1 = CLOCK_BOX
        self.win = (x0 + 10, y0 + 9, x1 - 10, y1 - 9)
        widths = [self.big["8"].width] * 4 + [self.big[":"].width]
        tw = sum(widths) - 4 * self.pad(self.BIG)
        sw = 2 * self.small["8"].width - self.pad(self.SMALL)
        self.tx = int((self.win[0] + self.win[2]) / 2 - (tw + 6 + sw) / 2)
        self.ty = int((self.win[1] + self.win[3]) / 2 - self.big["8"].height / 2)
        self.sx = self.tx + tw + 6
        self.sy = self.ty + self.big["8"].height - self.small["8"].height
        self.sec_box = (self.sx, self.sy, self.sx + sw + self.small["8"].width, self.sy + self.small["8"].height)

    def pad(self, h): return int(h * 0.08)                     # (glyphs overlap a little: their slant)

    def glyph(self, ch, h):
        """One character on the LCD window: unlit segments, then lit ones, smoothed."""
        k = self.SS; H = h * k
        probe = ImageDraw.Draw(Image.new("RGB", (1, 1)))
        w = int(lcd(probe, 0, 0, ch if ch != " " else "8", H, LCD_ON) + H * 0.12)
        img = Image.new("RGB", (w, int(H + 2 * k)), LCD_WINDOW); d = ImageDraw.Draw(img)
        if ch != ":": lcd(d, k, k, "8", H, LCD_OFF, LCD_OFF)
        if ch != " ": lcd(d, k, k, ch, H, LCD_ON)
        return img.resize((max(1, w // k), int(H + 2 * k) // k), Image.LANCZOS)

    def update(self, force=False):
        now = time.localtime()
        minute = (now.tm_hour, now.tm_min, self.h24)
        if force or minute != self.shown_min:
            self.draw_all(now); self.shown_min = minute; self.shown_sec = now.tm_sec
        elif now.tm_sec != self.shown_sec:
            self.draw_seconds(now); self.shown_sec = now.tm_sec

    def draw_all(self, now):
        img = self.bg.crop(CLOCK_BOX); d = ImageDraw.Draw(img)
        ox, oy = CLOCK_BOX[0], CLOCK_BOX[1]
        d.rounded_rectangle((0, 0, img.width - 1, img.height - 1), radius=14, fill=(10, 11, 14), outline=(52, 58, 70), width=2)
        w = self.win
        d.rounded_rectangle((w[0] - ox, w[1] - oy, w[2] - ox, w[3] - oy), radius=8, fill=LCD_WINDOW)
        if self.h24: text, tag = "%2d:%02d" % (now.tm_hour, now.tm_min), ""
        else: text, tag = "%2d:%02d" % (now.tm_hour % 12 or 12, now.tm_min), ("PM" if now.tm_hour >= 12 else "AM")
        x = self.tx - ox
        for ch in text:
            g = self.big[ch]
            img.paste(g, (x, self.ty - oy))
            x += g.width - (self.pad(self.BIG) if ch != ":" else 0)
        if tag:
            d.text((self.sx - ox + self.small["8"].width, self.sy - oy - 13), tag, font=font(12, True), fill=LCD_ON, anchor="mm")
        self.paste_seconds(img, now, ox, oy)
        self.bg.paste(img, CLOCK_BOX[:2])
        self.scr.blit(img, ox, oy)

    def paste_seconds(self, img, now, ox, oy):
        x = self.sx - ox
        for ch in "%02d" % now.tm_sec:
            g = self.small[ch]; img.paste(g, (x, self.sy - oy)); x += g.width - self.pad(self.SMALL)

    def draw_seconds(self, now):
        b = self.sec_box
        img = self.bg.crop(b)
        self.paste_seconds(img, now, b[0], b[1])
        self.bg.paste(img, b[:2])
        self.scr.blit(img, b[0], b[1])


# ---------------------------------------------------------------------- settings file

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

class Backlight:
    """Day and night brightness (the device's settings, Settings > Device), on the chess clock's curve."""

    def __init__(self):
        self.path, self.max, self.level = None, 0, None
        base = "/sys/class/backlight"
        for d in sorted(os.listdir(base)) if os.path.isdir(base) else []:
            try: self.max = int(open(os.path.join(base, d, "max_brightness")).read()); self.path = os.path.join(base, d, "brightness"); break
            except (OSError, ValueError): pass

    def update(self, device):
        if not self.path: return
        def minutes(t, d):
            try: h, m = (int(v) for v in t.split(":")); return h * 60 + m
            except (ValueError, AttributeError): return d
        now = time.localtime(); m = now.tm_hour * 60 + now.tm_min
        start, end = minutes(device.get("NIGHT_START"), 21 * 60), minutes(device.get("NIGHT_END"), 7 * 60)
        night = (m >= start or m < end) if start > end else (start <= m < end)
        try: p = int(device.get("NIGHT_BRIGHTNESS" if night else "DAY_BRIGHTNESS", 30 if night else 100))
        except ValueError: p = 100
        level = max(1, round(self.max * p * p / 10000))
        if level != self.level:
            try:
                with open(self.path, "w") as f: f.write(str(level))
                self.level = level
            except OSError: pass


# ---------------------------------------------------------------------- the lesson

class Lesson:
    """One puzzle's run: scramble, then the method's stages, as a timeline the player steps through.
    Items: ("stage", si), ("part", si, pi), ("move", si, pi, mi, name), ("end",)."""

    def __init__(self, n, rng):
        self.n = n
        advanced = ADVANCED.get(n)
        self.kind = kind = kind_of(advanced[0] if advanced else n)
        self.name = kind.name
        method = advanced[1] if advanced else kind.method
        self.method = "%s method" % (method.METHOD_NAME if advanced else "Beginner")
        scr = method.scramble(rng)
        mixed = kind.new_puzzle().apply(" ".join(scr))
        sc = solve3.Stage.__new__(solve3.Stage)
        sc.key, sc.title = "scramble", "Scrambling"
        if advanced:
            sc.body = ("A fresh random mix: %d turns. Then it's solved the way speedcubers do it: %s, in far "
                       "fewer turns, with an algorithm learned for each case." % (len(scr), method.METHOD_NAME))
        else:
            sc.body = "A fresh random mix: %d turns. Then it's solved one step at a time, the way a beginner learns it." % len(scr)
            sc.body += kind.intro
        sc.parts = [("%d random turns" % len(scr), scr, None)]
        self.stages = [sc] + method.solve(mixed)
        self.steps = self.stages[1:]                          # (the method's own, for the dots)
        self.items = []
        for si, st in enumerate(self.stages):
            self.items.append(("stage", si))
            for pi, (cap, ms, focus) in enumerate(st.parts):
                self.items.append(("part", si, pi))
                for mi, m in enumerate(ms): self.items.append(("move", si, pi, mi, m))
        self.items.append(("end",))
        self.total = sum(len(s.moves()) for s in self.steps)


# ---------------------------------------------------------------------- the app

class App:
    def __init__(self):
        os.makedirs(DATA, exist_ok=True)
        self.conf = read_conf(CONF)
        self.device_conf_path = os.path.join(os.path.dirname(os.path.abspath(DATA)), "device.conf")
        self.device = read_conf(self.device_conf_path)
        self.speed = self.conf.get("SPEED", "normal") if self.conf.get("SPEED") in SPEEDS else "normal"
        self.puzzles = self.conf.get("PUZZLES") if self.conf.get("PUZZLES") in PUZZLES else "all"
        m = self.conf.get("METHODS") or {"cfop": "advanced", "both": "both"}.get(self.conf.get("METHOD3"), "beginner")
        self.methods = m if m in METHOD_ORDER else "beginner"
        self.rng = random.Random(int(os.environ["CUBES_SEED"])) if os.environ.get("CUBES_SEED") else random.Random()
        self.clock = 0.0
        stop_splash()
        self.rotated = rotated(self.device)
        self.scr = Screen(self.rotated)
        self.bg = background()
        self.scr.blit(self.bg, 0, 0)
        self.clock_face = Clock(self.scr, self.bg)
        self.clock_face.h24 = self.conf.get("CLOCK_24H") == "1"
        self.clock_face.update(force=True)
        self.touch = self.open_touch()
        self.backlight = Backlight(); self.backlight.update(self.device); self.bl_at = self.now()
        self.view = [-0.62, 0.5]
        self.paused = False
        self.press = None                     # (when, x, y) of a press in progress
        self.last_touch = self.now()
        self.shown = {}                       # what each panel area shows now (to redraw only changes)
        self.chip_boxes = []
        self.new_lesson()

    # -- time

    def now(self):
        return self.clock if SIM else time.monotonic()

    # -- touch

    def open_touch(self):
        if SIM: return None
        try:
            import vacation_touch
        except ImportError:
            print("cubes: no touch (the system package isn't there)", flush=True); return None
        conf = dict(self.device)
        try:
            t = vacation_touch.Touch.open(conf)
            return vacation_touch.turned(t, self.rotated) if hasattr(vacation_touch, "turned") else t
        except Exception as e:                                   # (no touch: it still plays)
            print("cubes: no touch: %s" % e, flush=True); return None

    # -- a new puzzle

    def new_lesson(self, lesson=None):
        """The next puzzle in the loop, or lesson (the wizard's: then Again or Done at its end)."""
        self.wizard_on = lesson is not None
        if lesson is not None:
            self.lesson = lesson
        else:
            order = self.order()
            self.turn = getattr(self, "turn", -1) + 1
            n = order[self.turn % len(order)]
            ahead = getattr(self, "ahead", None)
            if ahead: ahead[0].join()                         # (made while the last one played: a 4x4 takes the Pi a second or two)
            self.lesson = ahead[1][0] if ahead and ahead[2] == n and ahead[1] else Lesson(n, self.rng)
            nxt = order[(self.turn + 1) % len(order)]
            out = []
            t = threading.Thread(target=lambda: out.append(Lesson(nxt, self.rng)), daemon=True)
            self.ahead = (t, out, nxt); t.start()
        self.kind = kind = self.lesson.kind
        self.model = kind.new_puzzle()
        geom, self.piece_index = kind.geometry()
        self.scr.load(geom)
        if getattr(kind, "layers", None): self.scr.fx.cfx_layers(*kind.layers)
        yaw, pitch = kind.view or self.view
        self.scr.fx.cfx_view(yaw, pitch, kind.scale, CUBE_CX, CUBE_CY + kind.dy, kind.persp)
        self.pos = 0                          # the timeline item running
        self.applied = 0                      # moves applied to the model (and the screen)
        self.anim_rest = []                   # (the rest of a move shown as several turns)
        self.anim = None                      # a turn in progress: (move name, Move, start, duration, inverse?)
        self.item_start = self.now()
        self.seek = None                      # stepping back or on: the item to stop at
        self.homing, self.home = False, []    # (after a solve: turning it back to how it's held)
        self.shown = {}
        self.draw_move_label(None)            # (the last puzzle's last turn, gone)
        self.redraw_panel()
        self.scr.fx.cfx_draw()

    # -- where we are

    def place(self, pos=None):
        """(stage, part, move) of a timeline position: the part's move about to run (or running)."""
        it = self.lesson.items[self.pos if pos is None else pos]
        if it[0] == "stage": return it[1], -1, -1
        if it[0] == "part": return it[1], it[2], 0
        if it[0] == "move": return it[1], it[2], it[3]
        return len(self.lesson.stages), -1, -1

    # -- the panel

    def redraw_panel(self):
        si, pi, mi = self.place()
        L = self.lesson
        if self.lesson.items[self.pos][0] == "end":
            self.draw_area("head", AREA_HEAD, ("end",), self.draw_end)
            self.draw_area("caption", AREA_CAPTION, None, lambda d, b: None)
            self.draw_area("chips", AREA_CHIPS, None, lambda d, b: None)
            self.draw_area("dots", AREA_DOTS, ("dots", len(L.steps)), self.draw_dots)
            self.draw_controls()
            return
        self.draw_area("head", AREA_HEAD, ("head", id(L), si), self.draw_head)
        self.draw_area("caption", AREA_CAPTION, ("cap", id(L), si, pi), self.draw_caption)
        self.draw_chips(si, pi, mi)
        self.draw_area("dots", AREA_DOTS, ("dots", id(L), si), self.draw_dots)
        self.draw_controls()
        st = L.stages[si]
        focus = st.parts[pi][2] if pi >= 0 and pi < len(st.parts) else None
        self.scr.fx.cfx_highlight(self.piece_for(focus))

    def piece_for(self, focus):
        if not focus: return -1
        if hasattr(self.model, "piece_of"): return self.piece_index.get(self.model.piece_of(focus), -1)
        k2 = self.model.k2
        pos = tuple(sum(puzzle.FACE_NORMAL[c][i] for c in focus) * k2 for i in range(3))
        return self.piece_index.get(pos, -1)

    def draw_area(self, key, box, state, painter):
        """Redraw one area of the panel if what it shows has changed."""
        if state is not None and self.shown.get(key) == state: return
        self.shown[key] = state
        x0, y0, x1, y1 = box
        img = self.bg.crop(box)
        d = ImageDraw.Draw(img)
        if state is not None: painter(d, box)
        self.scr.blit(img, x0, y0)

    def draw_head(self, d, box):
        si, _, _ = self.place()
        L = self.lesson; st = L.stages[si]; ox, oy = box[0], box[1]
        x = TX - ox
        d.text((x, 30 - oy), "%s  ·  %s" % (L.name, L.method), font=font(14), fill=(150, 160, 178))
        step = "GETTING READY" if si == 0 else "STEP %d OF %d" % (si, len(L.steps))
        d.text((x, 54 - oy), step, font=font(13, True), fill=GOLD)
        d.text((x, 74 - oy), st.title, font=font(25, True), fill=TEXT)
        y = 114 - oy
        body = st.body if st.parts else st.body + "  Already done this time: on to the next step."
        for line in wrap(d, body, font(15), TW)[:5]:
            d.text((x, y), line, font=font(15), fill=DIM); y += 22

    def draw_caption(self, d, box):
        si, pi, _ = self.place()
        if pi < 0: return
        cap = self.lesson.stages[si].parts[pi][0]
        y = 232 - box[1]
        for line in wrap(d, cap, font(15, True), TW)[:2]:
            d.text((TX - box[0], y), line, font=font(15, True), fill=TEXT); y += 20

    def chip_layout(self, moves):
        """Each chip's box (screen coordinates), filling rows across the panel; past three rows, a page
        more (each box: (x0, y0, x1, y1, page)); a long run of turns shows a page at a time."""
        f = font(15, True) if len(moves) <= 16 else font(13, True)
        h, gap = (30, 5) if len(moves) <= 16 else (26, 4)
        d = ImageDraw.Draw(self.bg)
        boxes, x, y, page = [], TX, AREA_CHIPS[1] + 4, 0
        for m in moves:
            w = int(d.textlength(m, font=f)) + 14
            if x + w > TX + TW:
                x = TX; y += h + gap
                if y + h > AREA_CHIPS[3]: y = AREA_CHIPS[1] + 4; page += 1
            boxes.append((x, y, x + w, y + h, page)); x += w + gap
        return boxes, f

    def draw_chips(self, si, pi, mi):
        key = (id(self.lesson), si, pi)
        if pi < 0:
            self.chip_boxes = []
            self.draw_area("chips", AREA_CHIPS, ("nochips", key), lambda d, b: None)
            self.chip_state = {}
            return
        moves = self.lesson.stages[si].parts[pi][1]
        if self.shown.get("chips", ("",))[0:2] != ("chips", key):
            self.chip_boxes, self.chip_font = self.chip_layout(moves)
        page = self.chip_boxes[min(max(mi, 0), len(moves) - 1)][4] if moves else 0
        if self.shown.get("chips") != ("chips", key, page):
            self.chip_state = {}
            self.draw_area("chips", AREA_CHIPS, ("chips", key, page), lambda d, b: None)
        for i, (m, box) in enumerate(zip(moves, self.chip_boxes)):
            if box[4] != page: continue
            box = box[:4]
            state = "done" if i < mi else ("on" if i == mi and self.lesson.items[self.pos][0] == "move" else "todo")
            if self.chip_state.get(i) == state: continue
            self.chip_state[i] = state
            img = self.bg.crop(box); d = ImageDraw.Draw(img)
            fill, col = {"done": (CHIP_DONE, CHIP_DONE_TEXT), "on": (GOLD, GOLD_TEXT), "todo": (CHIP, TEXT)}[state]
            d.rounded_rectangle((0, 0, img.width - 1, img.height - 1), radius=7, fill=fill)
            d.text((img.width / 2, img.height / 2), m, font=self.chip_font, anchor="mm", fill=col)
            self.scr.blit(img, box[0], box[1])

    def draw_dots(self, d, box):
        si, _, _ = self.place()
        L = self.lesson; ox, oy = box[0], box[1]
        n = len(L.steps); gap = min(39, (TW - 16) // max(1, n - 1))
        cy = 392 - oy
        for i in range(n):
            cx = TX - ox + 8 + i * gap
            done = i + 1 < si or si > n
            col = GOLD if i + 1 == si else (GREEN if done else (60, 68, 84))
            if i < n - 1: d.line((cx + 9, cy, cx + gap - 9, cy), fill=(60, 68, 84), width=2)
            d.ellipse((cx - 7, cy - 7, cx + 7, cy + 7), fill=col)

    def draw_controls(self):
        state = ("paused" if self.paused else "playing", self.paused and self.hold_frac() > 0)
        self.draw_area("controls", AREA_CONTROLS, state, self.paint_controls)

    def control_boxes(self):
        bw, gap, y0, y1 = 84, 12, 412, 460
        return {k: (TX + i * (bw + gap), y0, TX + i * (bw + gap) + bw, y1) for i, k in enumerate(("prev", "play", "next"))}

    def paint_controls(self, d, box):
        ox, oy = box[0], box[1]
        if not self.paused:
            d.text((TX - ox, 436 - oy), "Tap to pause and step through it", font=font(13), fill=FAINT, anchor="lm")
            return
        for k, (x0, y0, x1, y1) in self.control_boxes().items():
            x0, y0, x1, y1 = x0 - ox, y0 - oy, x1 - ox, y1 - oy
            on = k == "play"
            d.rounded_rectangle((x0, y0, x1, y1), radius=12, fill=GOLD if on else (48, 56, 72))
            mx, my = (x0 + x1) / 2, (y0 + y1) / 2; col = GOLD_TEXT if on else TEXT
            if k == "play":
                d.polygon([(mx - 8, my - 12), (mx + 12, my), (mx - 8, my + 12)], fill=col)
            else:
                s = -1 if k == "prev" else 1
                d.polygon([(mx - 6 * s, my - 11), (mx + 8 * s, my), (mx - 6 * s, my + 11)], fill=col)
                d.rectangle((mx + 9 * s - 2, my - 11, mx + 9 * s + 2, my + 11), fill=col)

    def draw_end(self, d, box):
        L = self.lesson; ox, oy = box[0], box[1]; x = TX - ox
        d.text((x, 30 - oy), "%s  ·  %s" % (L.name, L.method), font=font(14), fill=(150, 160, 178))
        d.text((x, 54 - oy), "DONE", font=font(13, True), fill=GREEN)
        d.text((x, 74 - oy), "Solved!", font=font(25, True), fill=TEXT)
        y = 114 - oy
        for line in wrap(d, "%d turns, in %d steps. Every one of them is something you can learn: start with the %s." % (L.total, len(L.steps), [st for st in L.steps if st.key != "hold"][0].title.lower()), font(15), TW):
            d.text((x, y), line, font=font(15), fill=DIM); y += 22

    def draw_move_label(self, name):
        state = ("move", name)
        if self.shown.get("move") == state: return
        self.shown["move"] = state
        img = self.bg.crop(AREA_MOVE); d = ImageDraw.Draw(img)
        if name:
            f = font(28, True)
            w = max(70, int(d.textlength(name, font=f)) + 28)
            cx = CUBE_CX - AREA_MOVE[0] - 60
            d.rounded_rectangle((cx - w // 2, 2, cx + w // 2, 48), radius=12, fill=GOLD)
            d.text((cx, 25), name, font=f, anchor="mm", fill=GOLD_TEXT)
            x = cx + w // 2 + 14
            lines = wrap(d, self.kind.describe(name), font(14), img.width - x - 4)[:2]
            for i, line in enumerate(lines):
                d.text((x, 25 + (i - (len(lines) - 1) / 2) * 18), line, font=font(14), anchor="lm", fill=(190, 198, 212))
        self.scr.blit(img, AREA_MOVE[0], AREA_MOVE[1])

    # -- turning

    def start_turn(self, name, inverse=False, duration=None, on_done=None):
        m = self.model.move(self.kind.invert(name) if inverse else name)
        if duration is None:
            mv, rot = SPEEDS[self.pace()][:2]
            duration = rot if self.kind.is_rotation(name) else mv
            if "2" in name: duration *= 1.4
        # (a move may be shown as turns one after another: the Square-1's (a,b), top then bottom)
        subs = self.model.parts(m) if hasattr(self.model, "parts") else [m]
        if len(subs) > 1: duration *= 1.5 / len(subs)
        self.anim_rest = subs[1:]
        self.begin_turn(subs[0], duration, on_done)
        self.draw_move_label(self.kind.invert(name) if inverse else name)

    def begin_turn(self, m, duration, on_done):
        axis, lo, hi, angle = self.model.turn_spec(m)
        self.scr.fx.cfx_turn(axis[0], axis[1], axis[2], lo, hi, 0.0)
        self.anim = (m, self.now(), duration, on_done, angle)

    def step_turn(self):
        """Move the turn on; when it's finished, make it part of the puzzle and say so (on_done)."""
        m, t0, dur, on_done, angle = self.anim
        t = min(1.0, (self.now() - t0) / dur)
        e = 0.5 - 0.5 * math.cos(math.pi * t)                 # (eased in and out)
        self.scr.fx.cfx_turn_angle(angle * e)
        if t >= 1:
            self.scr.fx.cfx_commit()
            self.model.apply(m)
            self.anim = None
            if self.anim_rest:
                self.begin_turn(self.anim_rest.pop(0), dur, on_done); return
            if on_done: on_done()

    # -- the timeline

    def item(self): return self.lesson.items[self.pos]

    def pace(self):
        """The speed playing now: the wizard's pick during its solve, else Settings'."""
        return getattr(self, "wiz_speed", None) if getattr(self, "wizard_on", False) and getattr(self, "wiz_speed", None) else self.speed

    def hold_for(self, it):
        _, _, _, stage_hold, part_hold = SPEEDS[self.pace()]
        if it[0] == "stage":
            if it[1] == 0: return 2.5
            return stage_hold if self.lesson.stages[it[1]].parts else 3.0
        if it[0] == "part":
            return 0.3 if it[1] == 0 else part_hold
        if it[0] == "end": return 10.0
        return 0

    def go(self, pos):
        self.pos = pos; self.item_start = self.now()
        if self.item()[0] != "move": self.draw_move_label(None)
        self.redraw_panel()

    def tick(self):
        """Run the timeline on (unless paused): holds, then turns."""
        if self.paused: return
        it, now = self.item(), self.now()
        if it[0] == "move":
            gap = 0.02 if it[1] == 0 else SPEEDS[self.pace()][2]
            if now - self.item_start >= gap:
                self.start_turn(it[4], duration=SCRAMBLE_MOVE if it[1] == 0 else None, on_done=self.after_turn)
                self.redraw_panel()
            return
        if it[0] == "end" and getattr(self, "wizard_on", False):
            self.wizard_end(); return
        if now - self.item_start >= self.hold_for(it):
            if it[0] == "end": self.finish()
            else: self.go(self.pos + 1)

    def after_turn(self):
        self.applied += 1
        self.go(self.pos + 1)

    # -- stepping back and on (paused): to the start of a part, turning the moves between

    def moves_before(self, pos):
        return sum(1 for it in self.lesson.items[:pos] if it[0] == "move")

    def step(self, direction):
        starts = [i for i, it in enumerate(self.lesson.items) if it[0] in ("part", "end")]
        if direction > 0:
            nxt = [i for i in starts if i > self.pos]
            self.seek = nxt[0] if nxt else self.pos
        else:
            here = [i for i in starts if i <= self.pos]
            cur = here[-1] if here else 0
            if self.applied > self.moves_before(cur) or not here: self.seek = cur
            else:
                prev = [i for i in starts if i < cur]
                self.seek = prev[-1] if prev else cur

    def seek_step(self):
        """One turn (fast) towards where we're stepping to, or arrive there."""
        need = self.moves_before(self.seek)
        moves = [i for i, it in enumerate(self.lesson.items) if it[0] == "move"]
        if self.applied < need:
            p = moves[self.applied]; self.pos = p; self.redraw_panel()
            self.start_turn(self.lesson.items[p][4], duration=SEEK_MOVE, on_done=lambda: self._applied(1))
        elif self.applied > need:
            p = moves[self.applied - 1]; self.pos = p; self.redraw_panel()
            self.start_turn(self.lesson.items[p][4], inverse=True, duration=SEEK_MOVE, on_done=lambda: self._applied(-1))
        else:
            target, self.seek = self.seek, None
            self.go(target)

    def _applied(self, d): self.applied += d

    # -- the end of a puzzle

    def finish(self):
        """Back to the way it's normally held (white up, green in front), then the next puzzle."""
        if hasattr(self.model, "home_moves"):
            self.home = self.model.home_moves(); self.homing = True; return
        best = None
        for a in ("", "x", "x'", "x2", "z", "z'"):
            for b in ("", "y", "y'", "y2"):
                seq = [m for m in (a, b) if m]
                t = self.model.copy()
                for m in seq: t.apply(m)
                if t.centre("U") == "U" and t.centre("F") == "F" and (best is None or len(seq) < len(best)): best = seq
        self.home = list(best or [])
        self.homing = True

    # -- touch

    def hold_frac(self):
        if not self.press: return 0
        return min(1.0, (self.now() - self.press[0]) / HOLD_SECS)

    def handle_touch(self):
        if not self.touch: return
        for ev in self.touch.poll(self.now()):
            kind, x, y = ev[0], ev[1], ev[2]
            self.last_touch = self.now()
            if kind == "down":
                self.press = (self.now(), x, y)
            elif kind == "up" and self.press:
                held = self.now() - self.press[0]
                self.press = None
                if held < 0.8: self.tap(x, y)

    def tap(self, x, y):
        if self.paused:
            for k, (x0, y0, x1, y1) in self.control_boxes().items():
                if x0 - 6 <= x <= x1 + 6 and y0 - 6 <= y <= y1 + 6:
                    if k == "play": self.set_paused(False)
                    elif self.seek is None and not self.homing and not self.anim: self.step(-1 if k == "prev" else 1)
                    return
            self.set_paused(False)
        else:
            self.set_paused(True)

    def set_paused(self, p):
        self.paused = p
        self.item_start = self.now()
        self.draw_controls()
        self.redraw_panel()

    def order(self):
        """The puzzles in turn, each by the method(s) the Methods setting says."""
        out = []
        for p in PUZZLES[self.puzzles]: out += METHOD_ORDER[self.methods].get(p, (p,))
        return out

    def check_hold(self):
        if self.press and self.now() - self.press[0] >= HOLD_SECS:
            self.press = None
            self.draw_hold(0)
            self.settings()
            return
        k = (self.now() - self.press[0] - TAP_SECS) / (HOLD_SECS - TAP_SECS) if self.press else 0
        self.draw_hold(max(0.0, min(1.0, k)))

    def draw_hold(self, k):
        """The hold bar, k of it filled (0: none): cream along a dimmed track, as the countdown apps draw it."""
        x0, y0, x1, y1 = HOLD_BAR
        fill = int(round((x1 - x0) * k)) if k > 0 else -1
        if fill == getattr(self, "hold_shown", -1): return
        self.hold_shown = fill
        img = self.bg.crop(HOLD_BAR)
        if fill >= 0:
            img = img.point(lambda v: v * 140 >> 8)
            if fill: ImageDraw.Draw(img).rectangle((0, 0, fill - 1, y1 - y0), fill=(244, 238, 222))
        self.scr.blit(img, x0, y0)

    # -- settings

    def settings(self):
        """Speed, Device settings, Apps, Close."""
        img = self.bg.copy(); d = ImageDraw.Draw(img)
        d.rectangle((0, 0, W, H), fill=(18, 21, 28))
        d.text((W // 2, 44), "Settings", font=font(30, True), anchor="mm", fill=TEXT)
        keys = ["wizard", "puzzles", "methods", "speed", "clock"] + (["device"] if os.access(DEVICE, os.X_OK) else []) + (["apps"] if os.access(PICKER, os.X_OK) else []) + ["close"]
        pitch = min(66, (H - 84 - 8) // len(keys))
        boxes = {k: (240, 84 + i * pitch, 560, 84 + i * pitch + pitch - 10) for i, k in enumerate(keys)}
        def paint(d):
            for k, (x0, y0, x1, y1) in boxes.items():
                d.rounded_rectangle((x0, y0, x1, y1), radius=14, fill=GOLD if k == "close" else (48, 56, 72))
                label = {"wizard": "Wizard \u203a", "puzzles": "Puzzles: %s" % PUZZLE_LABELS[self.puzzles], "speed": "Speed: %s" % SPEED_LABELS[self.speed],
                         "methods": "Methods: %s" % METHOD_LABELS[self.methods],
                         "clock": "Clock: %s" % ("24-hour" if self.clock_face.h24 else "12-hour"), "device": "Device settings ›",
                         "apps": "Apps ›", "close": "Close"}[k]
                d.text(((x0 + x1) / 2, (y0 + y1) / 2), label, font=font(22, True), anchor="mm", fill=GOLD_TEXT if k == "close" else TEXT)
        paint(d); self.scr.fx.cfx_hide(); self.scr.blit(img, 0, 0)
        opened = self.now(); wizard = None
        while True:
            if self.now() - opened > 60: break
            hit = None
            for ev in (self.touch.poll(self.now()) if self.touch else []):
                if ev[0] == "up":
                    for k, (x0, y0, x1, y1) in boxes.items():
                        if x0 - 8 <= ev[1] <= x1 + 8 and y0 - 8 <= ev[2] <= y1 + 8: hit = k
            if hit == "speed":
                order = list(SPEEDS); self.speed = order[(order.index(self.speed) + 1) % len(order)]
                write_conf_value(CONF, "SPEED", self.speed)
                paint(d); self.scr.blit(img, 0, 0); opened = self.now()
            elif hit == "puzzles":
                order = list(PUZZLES); self.puzzles = order[(order.index(self.puzzles) + 1) % len(order)]
                write_conf_value(CONF, "PUZZLES", self.puzzles)
                paint(d); self.scr.blit(img, 0, 0); opened = self.now()
            elif hit == "methods":
                order = list(METHOD_ORDER); self.methods = order[(order.index(self.methods) + 1) % len(order)]
                write_conf_value(CONF, "METHODS", self.methods)
                paint(d); self.scr.blit(img, 0, 0); opened = self.now()
            elif hit == "clock":
                self.clock_face.h24 = not self.clock_face.h24
                write_conf_value(CONF, "CLOCK_24H", "1" if self.clock_face.h24 else "0")
                paint(d); self.scr.blit(img, 0, 0); opened = self.now()
            elif hit in ("device", "apps"):
                subprocess.Popen([DEVICE if hit == "device" else PICKER], start_new_session=True, stdin=subprocess.DEVNULL,
                                 stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                time.sleep(30)                                   # (it stops this app)
                break
            elif hit == "wizard":
                wizard = self.wizard()                       # (nothing picked: back to the usual loop)
                break
            elif hit == "close":
                break
            time.sleep(0.03)
        if wizard is not None:
            self.start_wizard(wizard); return
        # back: a new lesson if the puzzle playing is no longer one of those chosen (Puzzles or 3x3 method
        # changed), else the lesson as it was
        order = self.order()
        if self.lesson.n not in order and not self.wizard_on:     # (the wizard's own puzzle plays on regardless)
            self.turn = -1; self.paused = False
            self.scr.blit(self.bg, 0, 0); self.clock_face.update(force=True)
            self.new_lesson(); self.draw_controls(); self.item_start = self.now()
            return
        if self.lesson.n in order: self.turn = order.index(self.lesson.n)
        self.restore()

    def restore(self):
        """The lesson's screen again, as it was (after a full-screen page)."""
        self.scr.blit(self.bg, 0, 0)
        self.clock_face.update(force=True)
        self.shown = {}
        self.redraw_panel()
        if self.item()[0] == "move": self.draw_move_label(self.item()[4])
        self.scr.fx.cfx_draw()
        self.item_start = self.now()

    # -- the wizard: one puzzle, one method

    def choose(self, title, sub, buttons, cols, timeout):
        """A full-screen page of buttons [(key, label)] (Cancel, and Back if "back" is a key, in a row
        at the bottom): the key tapped, or None when nothing is tapped for timeout seconds."""
        img = self.bg.copy(); d = ImageDraw.Draw(img)
        d.rectangle((0, 0, W, H), fill=(18, 21, 28))
        d.text((W // 2, 40), title, font=font(30, True), anchor="mm", fill=TEXT)
        d.text((W // 2, 76), sub, font=font(16), anchor="mm", fill=FAINT)
        main = [b for b in buttons if b[0] not in ("back", "cancel")]
        bw, bh, gap = (230, 74, 14) if cols == 3 else (300, 64, 14) if len(main) <= 3 else (300, 58, 12)
        x0 = (W - cols * bw - (cols - 1) * gap) // 2
        boxes = {}
        for i, (k, label) in enumerate(main):
            r, col = divmod(i, cols)
            boxes[k] = (x0 + col * (bw + gap), 104 + r * (bh + gap), x0 + col * (bw + gap) + bw, 104 + r * (bh + gap) + bh)
        low = [b for b in buttons if b[0] in ("back", "cancel")]
        lw = 220
        lx = (W - len(low) * lw - (len(low) - 1) * gap) // 2
        for i, (k, label) in enumerate(low): boxes[k] = (lx + i * (lw + gap), 404, lx + i * (lw + gap) + lw, 456)
        labels = dict(buttons)
        for k, (a, b, e, f) in boxes.items():
            d.rounded_rectangle((a, b, e, f), radius=14, fill=(48, 56, 72) if k in ("back", "cancel") else (62, 72, 92))
            d.text(((a + e) / 2, (b + f) / 2), labels[k], font=font(22, True), anchor="mm", fill=TEXT)
        self.scr.fx.cfx_hide(); self.scr.blit(img, 0, 0)
        start = self.now()
        while self.now() - start < timeout:
            for ev in (self.touch.poll(self.now()) if self.touch else []):
                if ev[0] != "up": continue
                for k, (a, b, e, f) in boxes.items():
                    if a - 6 <= ev[1] <= e + 6 and b - 6 <= ev[2] <= f + 6: return k
            time.sleep(0.03)
        return None

    def wizard(self):
        """Pick a puzzle, then (for those with more than one) a method, then a speed: (its play-order code
        ("3R": a 3x3 by Roux), the speed), or None (Cancel, or nothing picked for WIZARD_SECS)."""
        page, p, m = "puzzle", None, None
        while True:
            if page == "puzzle":
                p = self.choose("Wizard", "Pick a puzzle to watch solved", WIZ_PUZZLES + [("cancel", "Cancel")], 3, WIZARD_SECS)
                if p in (None, "cancel"): return None
                page = "method" if p in WIZ_METHODS else "speed"; m = p
            elif page == "method":
                m = self.choose(dict(WIZ_PUZZLES)[p], "Pick a method: the beginner's, or a speedcuber's",
                                WIZ_METHODS[p] + [("back", "\u2039 Back"), ("cancel", "Cancel")], 1, WIZARD_SECS)
                if m in (None, "cancel"): return None
                page = "puzzle" if m == "back" else "speed"
            else:
                sp = self.choose("Speed", "How fast to play it (Settings' speed is %s)" % SPEED_LABELS[self.speed],
                                 list(SPEED_LABELS.items()) + [("back", "\u2039 Back"), ("cancel", "Cancel")], 1, WIZARD_SECS)
                if sp in (None, "cancel"): return None
                if sp == "back": page = "method" if p in WIZ_METHODS else "puzzle"; continue
                return m, sp

    def start_wizard(self, pick):
        """The wizard's pick: worked out (a few seconds for the big cubes: the clock keeps going), then played."""
        self.scr.blit(self.bg, 0, 0); self.clock_face.update(force=True); self.shown = {}
        img = self.bg.crop((PX0, PY0, PX1, PY1)); d = ImageDraw.Draw(img)
        d.text(((PX1 - PX0) // 2, (PY1 - PY0) // 2), "Working out a solve\u2026", font=font(20, True), anchor="mm", fill=DIM)
        self.scr.blit(img, PX0, PY0)
        n, self.wiz_speed = pick
        out = []
        t = threading.Thread(target=lambda: out.append(Lesson(n, random.Random())), daemon=True); t.start()
        while t.is_alive():
            self.clock_face.update(); time.sleep(0.05)
        self.paused = False
        self.scr.blit(self.bg, 0, 0); self.clock_face.update(force=True)
        self.new_lesson(out[0]); self.draw_controls(); self.item_start = self.now()

    def wizard_end(self):
        """Solved: Again (the wizard once more) or Done (the usual loop), for a minute; then the loop."""
        box = (PX0 + 18, 290, PX1 - 18, 452)
        bw = (box[2] - box[0] - 14) // 2
        btn = {"again": (box[0], 380, box[0] + bw, 440), "done": (box[2] - bw, 380, box[2], 440)}
        def paint(left):
            img = self.bg.crop(box); d = ImageDraw.Draw(img)
            ox, oy = box[0], box[1]
            d.rounded_rectangle((0, 0, box[2] - ox - 1, box[3] - oy - 1), radius=16, fill=PANEL)
            d.text((14, 12), "Watch another?", font=font(18, True), fill=TEXT)
            d.text((14, 40), "Back to the usual loop in %d s" % left, font=font(14), fill=FAINT)
            for k, (a, b, e, f) in btn.items():
                d.rounded_rectangle((a - ox, b - oy, e - ox, f - oy), radius=14, fill=GOLD if k == "done" else (62, 72, 92))
                d.text(((a + e) / 2 - ox, (b + f) / 2 - oy), "Done" if k == "done" else "Again", font=font(22, True),
                       anchor="mm", fill=GOLD_TEXT if k == "done" else TEXT)
            self.scr.blit(img, ox, oy)
        start, shown, hit = self.now(), None, None
        while hit is None and self.now() - start < WIZARD_END_SECS:
            left = int(WIZARD_END_SECS - (self.now() - start)) + 1
            if left != shown: paint(left); shown = left
            for ev in (self.touch.poll(self.now()) if self.touch else []):
                if ev[0] != "up": continue
                for k, (a, b, e, f) in btn.items():
                    if a - 6 <= ev[1] <= e + 6 and b - 6 <= ev[2] <= f + 6: hit = k
            self.clock_face.update(); time.sleep(0.03)
        self.press = None
        self.wizard_on = False
        if hit == "again":
            n = self.wizard()
            if n is not None: self.start_wizard(n); return
        self.restore()
        self.finish()                                   # (turned back to how it's held, then the loop's next)

    # -- running

    def run(self):
        frame = 1 / 25
        while True:
            t0 = self.now()
            if SIM and self.clock >= SIM: break
            self.handle_touch()
            self.check_hold()
            turning = bool(self.anim)
            if self.anim:
                self.step_turn()
            elif self.homing:
                if self.home: self.start_turn(self.home.pop(0)); turning = True
                else: self.homing = False; self.new_lesson()
            elif self.seek is not None:
                self.seek_step()
            else:
                self.tick()
            turning = turning or bool(self.anim)
            if self.paused and self.seek is None and not self.anim and self.now() - self.last_touch > RESUME_SECS:
                self.set_paused(False)
            if turning: self.scr.fx.cfx_draw()
            self.clock_face.update()
            if not SIM and self.now() - self.bl_at > 60:
                self.device = read_conf(self.device_conf_path); self.backlight.update(self.device); self.bl_at = self.now()
            if SIM:
                self.clock += frame
            else:
                dt = frame - (time.monotonic() - t0)
                if dt > 0: time.sleep(dt if turning else 0.03)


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


def main():
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(0))
    App().run()


if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: sys.exit(0)
