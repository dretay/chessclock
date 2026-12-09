"""A hands-off pinball machine that builds a new table every round."""
import ctypes
import math
import os
import random
from functools import lru_cache
from pathlib import Path
import sys
import time

HERE = Path(__file__).resolve().parent
# A packaged app has its own copy. The source preview uses the same helper as Marble run.
if not (HERE / "appkit.py").is_file():
    sys.path.insert(1, str(HERE.parent / "marbles"))
import appkit
from PIL import Image, ImageColor, ImageDraw

W, H = appkit.W, appkit.H
_, DATA, PICKER, DEVICE = appkit.paths(str(HERE))
DEVICE_CONF = str(Path(DATA).resolve().parent / "device.conf")

INK = "#151823"
PANEL = "#242334"
WHITE = "#fff5df"
MUTED = "#c7ccc9"
GOLD = "#ffcf75"
TEAL = "#84d6ca"

PALETTES = (
    ("Boardwalk", "#163642", "#572e47"),
    ("Copperworks", "#363d3c", "#60412f"),
    ("Meteor Field", "#252c4c", "#513458"),
    ("Jade Arcade", "#254238", "#4a4230"),
)

# The back two shots, midfield banks, and lower bumper area each have their
# own layout choices. The shooter lane and the flipper end stay in place.
REAR_SHOTS = (
    (("Raised ramp", 146, 91, -1), ("Raised ramp", 368, 94, 1), ("Spinner", 254, 126, 1)),
    (("Raised ramp", 147, 98, 1), ("Raised ramp", 357, 89, -1), ("Targets", 253, 94, 1)),
    (("Raised ramp", 157, 94, 1), ("Raised ramp", 367, 101, 1), ("Spinner", 267, 116, 1)),
)
MIDFIELD = (
    (("Targets", 100, 188, 1), ("Spinner", 416, 172, 1), ("Guide rail", 432, 244, 1),
     ("Bonus pad", 174, 215, 1), ("Bonus pad", 268, 202, 1), ("Bonus pad", 359, 216, 1)),
    (("Guide rail", 112, 222, -1), ("Targets", 401, 191, -1), ("Spinner", 161, 165, 1),
     ("Bonus pad", 212, 225, 1), ("Bonus pad", 282, 201, 1), ("Bonus pad", 347, 232, 1)),
    (("Targets", 108, 185, 1), ("Spinner", 397, 169, -1), ("Guide rail", 106, 251, -1),
     ("Bonus pad", 169, 207, 1), ("Bonus pad", 258, 189, 1), ("Bonus pad", 342, 208, 1)),
)
BUMPER_BANKS = (
    (("Bumper", 210, 266, 1), ("Bumper", 261, 262, 1), ("Bumper", 236, 304, 1)),
    (("Bumper", 282, 266, 1), ("Bumper", 332, 274, 1), ("Bumper", 305, 308, 1)),
    (("Bumper", 238, 255, 1), ("Bumper", 285, 275, 1), ("Bumper", 240, 304, 1)),
)
LOWER_FIELD = (
    ("Slingshot", 178, 323, 1), ("Slingshot", 391, 323, -1),
    ("Bonus pad", 284, 352, 1),
)


WORDS = {"Boardwalk": "PIER", "Copperworks": "COGS", "Meteor Field": "STAR", "Jade Arcade": "JADE"}

SIGNATURES = {
    "Boardwalk": ("Raised ramp", "Cross-table ramp", REAR_SHOTS[0]),
    "Copperworks": ("Targets", "Target bank", MIDFIELD[1]),
    "Meteor Field": ("Bumper", "Bumper cluster", BUMPER_BANKS[1]),
    "Jade Arcade": ("Spinner", "Spinner lane", MIDFIELD[2]),
}


def make_table(rng, previous=None):
    palette = rng.choice([palette for palette in PALETTES if palette != previous])
    # Keep the approach to the featured shot open. Each variation pairs the
    # midfield with a compatible bumper bank instead of sampling them separately.
    plans = {
        "Boardwalk": ((0, 0, 0), (0, 2, 0)),
        "Copperworks": ((1, 1, 0), (2, 1, 2)),
        "Meteor Field": ((1, 0, 1), (2, 2, 1)),
        "Jade Arcade": ((0, 2, 0), (2, 2, 2)),
    }
    rear, middle, front = rng.choice(plans[palette[0]])
    parts = []
    for arrangement in (REAR_SHOTS[rear], MIDFIELD[middle], BUMPER_BANKS[front]):
        dx, dy = rng.randint(-6, 6), rng.randint(-4, 4)
        parts.extend((kind, x + dx, y + dy, direction) for kind, x, y, direction in arrangement)
    return palette, parts + list(LOWER_FIELD)


# Rails are drawn and registered with the solver from the same centerlines.
RAILS = (
    (25, 72, 72, 23), (72, 23, 443, 23), (443, 23, 544, 89),
    (25, 72, 25, 331), (25, 331, 217, 391),
    (544, 89, 544, 443), (497, 137, 497, 328), (497, 328, 351, 391),
    (67, 253, 72, 303),
    (459, 253, 454, 303),
)
PIVOTS = ((217, 395), (351, 395))
BUMP_RADIUS, RAMP_RADIUS = 17, 4
FPS = 30
# Keep 30 display updates per second while advancing only 0.6 simulation seconds per second.
PHYSICS_HZ = 50
PLAYBACK_RATE = FPS / PHYSICS_HZ

BALLS_PER_TABLE = 3
MAX_BALL_TIME = 35
BUILD_INTERVAL = 0.16


def raised_ramp(x, y, direction):
    # A rear shot banks outward around the back wall and spills into its own inlane.
    left = x < 260
    return (x + (20 if left else -20) + 8 * direction, y + 45,
            34 if left else 487, y - 118, 48 if left else 480, 293, 25)


def target_centers(x, y, direction):
    return [(x + offset * direction, y + offset // 3) for offset in (-18, 0, 18)]


def rail(d, coords, radius, color):
    x, y, xx, yy = coords
    width = radius * 2
    d.line(coords, fill=color, width=width)
    for cx, cy in ((x, y), (xx, yy)):
        d.ellipse((cx - radius, cy - radius, cx + radius, cy + radius), fill=color)


def disk(d, x, y, radius, color):
    d.ellipse((x - radius, y - radius, x + radius, y + radius), fill=color)


def screw(d, x, y):
    disk(d, x, y + 1, 4, "#141624")
    disk(d, x, y, 3, "#d6ae7e")
    d.line((x - 2, y + 1, x + 2, y - 1), fill="#4d3431")


def raised_ramp_picture(d, x, y, direction):
    x0, y0, cx, cy, x1, y1, height = raised_ramp(x, y, direction)
    deck, ground = [], []
    for i in range(17):
        t = i / 16
        u = 1 - t
        px = round(u * u * x0 + 2 * u * t * cx + t * t * x1)
        py = round(u * u * y0 + 2 * u * t * cy + t * t * y1)
        ground.append((px, py))
        deck.append((px, py - round(4 * height * t * u)))
    d.line([(px + 3, py + 4) for px, py in ground], fill="#183034", width=12)
    for i in (4, 8, 12):
        px, py = deck[i]
        floor = ground[i][1]
        d.line((px, py, px, floor + 3), fill="#24313d", width=7)
        d.line((px - 1, py, px - 1, floor + 2), fill="#c19165", width=2)
        disk(d, px, floor + 3, 4, "#634b48")
    wires = [[], []]
    for i, (px, py) in enumerate(deck):
        ax, ay = deck[max(0, i - 1)]
        bx, by = deck[min(i + 1, len(deck) - 1)]
        length = math.hypot(bx - ax, by - ay)
        nx, ny = (ay - by) / length, (bx - ax) / length
        for wire, offset in zip(wires, (-6, 6)):
            wire.append((round(px + nx * offset), round(py + ny * offset)))
        if i % 2 == 0:
            d.line((wires[0][-1], wires[1][-1]), fill="#bd956d", width=3)
    for wire in wires:
        d.line(wire, fill="#33464b", width=5, joint="curve")
        d.line([(px, py - 1) for px, py in wire], fill="#e7d3ac", width=2, joint="curve")
    for px, py in (deck[0], deck[-1]):
        screw(d, px, py + 4)
    d.line(((x0 - 7 * direction, y0 - 4), (x0 - 3 * direction, y0),
            (x0 - 7 * direction, y0 + 4)), fill=TEAL, width=2)


def part_picture(d, kind, x, y, direction):
    if kind == "Bumper":
        disk(d, x + 3, y + 6, 19, "#11212b")
        for offset, radius, color in ((2, 18, "#78465a"), (0, 17, "#ee7765"),
                                      (-2, 14, "#f7ab7f"), (-2, 11, "#72384d"),
                                      (-3, 9, "#ab4c57"), (-3, 4, "#ffce8c")):
            disk(d, x, y + offset, radius, color)
        d.arc((x - 15, y - 17, x + 15, y + 13), 195, 325, fill="#ffe0b4", width=2)
        for dx in (-10, 10):
            disk(d, x + dx, y + 6, 2, "#ffe0b4")
    elif kind == "Bonus pad":
        disk(d, x, y + 1, 19, "#0c252b")
        disk(d, x, y, 17, "#5ea8a3")
        disk(d, x, y, 15, "#23767a")
        d.arc((x - 14, y - 14, x + 14, y + 14), 185, 335, fill="#9af2d6", width=2)
        d.polygon(((x, y - 10), (x + 8, y), (x, y + 10), (x - 8, y)), fill="#9bf2d7")
        d.polygon(((x, y - 7), (x + 4, y), (x, y + 4), (x - 4, y)), fill="#edffe4")
    elif kind == "Spinner":
        disk(d, x + 2, y + 4, 16, "#152136")
        disk(d, x, y, 15, "#ad8acc")
        disk(d, x, y, 13, "#503960")
        d.line((x - 12, y + 2, x + 12, y + 2), fill="#251f41", width=5)
        d.line((x - 12, y, x + 12, y), fill="#e3b9fb", width=4)
        disk(d, x, y, 3, WHITE)
    elif kind == "Targets":
        centers = target_centers(x, y, direction)
        rail(d, (*centers[0], *centers[-1]), 7, "#462f40")
        for cx, cy in centers:
            d.rounded_rectangle((cx - 7, cy - 6, cx + 7, cy + 10), radius=3, fill="#a45c43")
            d.rounded_rectangle((cx - 7, cy - 8, cx + 7, cy + 6), radius=3,
                                fill="#ffbc71", outline="#ffe6a8")
            d.line((cx - 3, cy + 1, cx + 3, cy + 1), fill="#be7149", width=2)
    elif kind == "Raised ramp":
        raised_ramp_picture(d, x, y, direction)
    elif kind == "Slingshot":
        points = slingshot(x, y, direction)
        d.polygon([(px + 2, py + 4) for px, py in points], fill="#15232e")
        d.polygon(points, fill="#9d4d60", outline="#f1ac80", width=2)
        d.line((points[0], points[2]), fill="#fff0bc", width=3)
        for px, py in points:
            screw(d, px, py)
    else:
        x0, y0, x1, y1 = guide_rail(x, y, direction)
        rail(d, (x0 + 3, y0 + 5, x1 + 3, y1 + 5), 6, "#0d222c")
        rail(d, (x0, y0, x1, y1), RAMP_RADIUS + 1, "#416c78")
        rail(d, (x0, y0 - 1, x1, y1 - 1), 3, "#6eafb3")
        d.line((x0, y0 - 3, x1, y1 - 3), fill="#c1eddb", width=2)
        for px, py in ((x0, y0), (x1, y1)):
            screw(d, px, py)


def guide_rail(x, y, direction):
    return x - 28 * direction, y + 11, x + 28 * direction, y - 11



def slingshot(x, y, direction):
    return ((x - 25 * direction, y - 15),
            (x + 13 * direction, y - 9),
            (x + 6 * direction, y + 20))


def print_backglass(d, theme):
    if theme == "Boardwalk":
        # Ferris wheel, distant pier, and water reflections.
        cx, cy, radius = 248, 106, 63
        for r in (radius, radius - 6, 18):
            d.ellipse((cx-r, cy-r, cx+r, cy+r), outline="#a67d66", width=2)
        for i in range(14):
            a = math.tau * i / 14
            x, y = cx + radius * math.cos(a), cy + radius * math.sin(a)
            d.line((cx, cy, x, y), fill="#846e61")
            d.rounded_rectangle((x-4, y, x+4, y+6), radius=2, fill="#bc8065")
        d.line(((220, 181), (cx, cy), (276, 181)), fill="#a18b73", width=4)
        d.line((62, 182, 449, 182), fill="#ab8c6b", width=3)
        for x in range(72, 450, 28):
            d.line((x, 184, x, 198), fill="#706c62", width=2)
        for i in range(34):
            x = 65 + (i * 83) % 377
            y = 201 + (i * 11) % 51
            d.line((x, y, x+12+i%18, y), fill="#467376")
    elif theme == "Copperworks":
        for cx, cy, r, teeth in ((198, 110, 54, 14), (283, 137, 42, 12), (340, 83, 30, 10)):
            pts = []
            for k in range(teeth * 4):
                a = math.tau * k / (teeth * 4)
                radius = r if k % 4 in (1, 2) else r-5
                pts.append((cx+radius*math.cos(a), cy+radius*math.sin(a)))
            d.polygon(pts, fill="#765d50", outline="#b58a61")
            disk(d, cx, cy, r-12, "#384342")
            for k in range(5):
                a = math.tau * k / 5
                d.line((cx, cy, cx+(r-13)*math.cos(a), cy+(r-13)*math.sin(a)),
                       fill="#796352", width=5)
            disk(d, cx, cy, 7, "#a17757")
    elif theme == "Meteor Field":
        for i in range(70):
            x, y = 51+(i*113)%419, 37+(i*i*7+i*13)%192
            disk(d, x, y, 1 if i%6 else 2, "#7e8cab")
        d.ellipse((203, 58, 306, 161), fill="#655476", outline="#b58ba3", width=2)
        for y, w in ((80, 32), (88, 41), (110, 47), (123, 41), (136, 31)):
            d.line((255-w, y, 255+w, y+4), fill="#94718a", width=3)
        for k in (0, 5):
            d.arc((164-k, 92-k, 344+k, 139+k), 0, 180, fill="#cca684", width=3)
    else:
        # Layered mountain silhouettes and the tiled roof of a pavilion.
        disk(d, 304, 87, 34, "#ad936e")
        d.polygon(((40,169),(123,90),(166,127),(223,71),(304,154),(365,102),
                   (457,157),(457,184),(40,184)), fill="#486960")
        d.polygon(((45,184),(125,136),(175,161),(250,108),(348,169),
                   (397,131),(469,178),(469,192),(45,192)), fill="#365650")
        for x in (216, 241, 266):
            d.rectangle((x,139,x+4,176), fill="#b48a69")
        d.polygon(((193,142),(216,132),(243,107),(267,131),(290,142),
                   (274,147),(208,147)), fill="#754c4f", outline="#d5a575")
        d.line((205,177,278,177), fill="#c69b77", width=4)


@lru_cache(maxsize=1)
def cabinet(palette):
    _, felt, trim = palette
    img = Image.new("RGB", (556, H), INK)
    d = ImageDraw.Draw(img)
    d.rounded_rectangle((9, 8, 552, 472), radius=27, fill="#111822", outline="#795040", width=2)
    d.rounded_rectangle((12, 10, 549, 467), radius=24, fill=trim, outline="#d79a68", width=2)
    d.rounded_rectangle((17, 14, 544, 462), radius=20, outline="#f0c487", width=1)
    d.rounded_rectangle((21, 18, 540, 457), radius=17, fill="#272230", outline="#7a4d45", width=2)

    outline = ((25, 72), (72, 23), (443, 23), (544, 89), (544, 443),
               (515, 458), (55, 458), (25, 420))
    mask = Image.new("L", img.size)
    ImageDraw.Draw(mask).polygon(outline, fill=255)
    surface = Image.new("RGB", img.size)
    art = ImageDraw.Draw(surface)
    base = ImageColor.getrgb(felt)
    for y in range(H):
        light = 1.44 - 0.76 * y / H
        art.line((0, y, 555, y), fill=tuple(int(channel * light) for channel in base))
    # The printed back of the field establishes the theme before assembly.
    # Keep the lower half quiet so the chrome ball reads against it.
    print_backglass(art, palette[0])
    img.paste(surface, mask=mask)

    aprons = (((26, 332), (217, 395), (166, 451), (52, 448), (26, 416)),
              ((497, 328), (351, 395), (395, 451), (487, 448)))
    for polygon in aprons:
        d.polygon(polygon, fill="#262738", outline="#6a5863", width=2)
    for side, pivot in ((1, 217), (-1, 351)):
        for offset in (0, 8, 16):
            d.line(((pivot - side * 139, 387 + offset),
                    (pivot - side * 43, 412 + offset),
                    (pivot - side * 57, 441 + offset // 3)),
                   fill="#bb855e" if offset == 0 else "#705053", width=2)
    d.rounded_rectangle((504, 131, 537, 449), radius=12, fill="#101e27", outline="#887166", width=2)
    d.rounded_rectangle((509, 136, 533, 445), radius=9, fill="#2a4249", outline="#4f6268")
    d.line((513, 149, 513, 429), fill="#6e8381", width=2)
    d.line((529, 149, 529, 429), fill="#18282d", width=2)
    for y in (169, 183, 197):
        d.line(((516, y + 3), (521, y), (526, y + 3)), fill=TEAL, width=2)
    for y in range(421, 442, 4):
        d.line((516, y, 526, y), fill="#ca9a6c", width=2)

    for coords in RAILS:
        x, y, xx, yy = coords
        rail(d, (x + 2, y + 4, xx + 2, yy + 4), 7, "#151c26")
    for coords in RAILS:
        x, y, xx, yy = coords
        rail(d, coords, 5, "#9c6954")
        d.line((x, y - 2, xx, yy - 2), fill="#e6b581", width=3)
        d.line((x, y - 3, xx, yy - 3), fill="#ffdbac")
    for x, y in ((25, 72), (72, 23), (443, 23), (544, 89), (25, 331), (497, 328), (497, 137)):
        screw(d, x, y)

    d.polygon(((271, 422), (296, 422), (306, 455), (260, 455)),
              fill="#101823", outline="#66505c")
    d.arc((260, 410, 305, 444), 295, 245, fill="#bd8e68", width=2)
    d.line((253, 451, 313, 451), fill="#4d3441", width=3)
    return img


def board_picture(palette, parts):
    image = cabinet(palette).copy()
    draw = ImageDraw.Draw(image)
    letters = iter(WORDS[palette[0]])
    for part in sorted(parts, key=lambda part: part[0] == "Raised ramp"):
        part_picture(draw, *part)
        if part[0] == "Bonus pad" and palette[0] in ("Boardwalk", "Jade Arcade"):
            _, x, y, _ = part
            disk(draw, x, y, 12, "#235859")
            draw.text((x, y), next(letters), font=appkit.font(17, True), fill=WHITE, anchor="mm")
    return image


SEGMENTS = (
    (4, 0, 17, 0), (20, 3, 20, 16), (20, 22, 20, 35),
    (4, 38, 17, 38), (1, 22, 1, 35), (1, 3, 1, 16), (4, 19, 17, 19),
)
DIGITS = ("012345", "12", "01346", "01236", "1256", "02356", "023456", "012",
          "0123456", "012356")


def time_display(d, clock):
    hour = clock.tm_hour % 12 or 12
    digits = f"{hour:2d}{clock.tm_min:02d}"
    for x, digit in zip((47, 74, 116, 143), digits):
        y = 182
        lit = DIGITS[int(digit)] if digit != " " else ""
        for j, (x0, y0, x1, y1) in enumerate(SEGMENTS):
            coords = (x + x0, y + y0, x + x1, y + y1)
            rail(d, coords, 2, "#ffbd69" if str(j) in lit else "#432d29")
            if str(j) in lit:
                d.line(coords, fill="#ffdfa2")
    for y in (194, 209):
        disk(d, 104, y, 2, "#ffbd69")
    d.text((203, 216), "AM" if clock.tm_hour < 12 else "PM", font=appkit.font(13, True),
           fill=GOLD, anchor="rs")


class App:
    def __init__(self):
        appkit.stop_splash()
        self.fx = appkit.KFx(str(HERE), "pinballfx", "PINBALL")
        self.f = self.fx.f
        F, I = ctypes.c_float, ctypes.c_int
        for name, args, result in (
            ("mfx_seg", [F] * 6, None), ("mfx_get", [I, I], F),
            ("pfx_table", [], None), ("pfx_flipper", [I, F, F], None),
            ("pfx_rollover", [F, F, I], None), ("pfx_pin", [F, F, F, F, I], None),
            ("pfx_ramp", [F] * 7, None), ("pfx_rides", [], I),
            ("pfx_ball", [F, I], None), ("pfx_aim", [F, F], None),
            ("pfx_sling", [F] * 4, None), ("pfx_flips", [], I), ("pfx_shot_made", [], I),
            ("pfx_test_ball", [F, I, I, I], I), ("pfx_theme", [I], None),
            ("pfx_bank", [F, F], None), ("pfx_goal", [], I),
            ("pfx_capture", [F, I], I), ("pfx_replay", [I], None),
            ("pfx_score", [], I), ("pfx_bonuses", [], I), ("pfx_letters", [], I), ("pfx_jackpot", [], I),
            ("pfx_step", [F], None), ("pfx_draw", [I], None),
        ):
            func = getattr(self.f, name)
            func.argtypes, func.restype = args, result
        self.clock = appkit.Clock()
        self.touch = appkit.open_touch(DEVICE_CONF, "pinball")
        self.presses = appkit.Presses(self.touch, self.clock)
        self.backlight = appkit.Backlight(DEVICE_CONF)
        self.rng = random.Random(os.environ.get("APP_SEED"))
        self.palette = None
        self.hold = 0.0
        self.next_table()

    def set_physics(self, palette, parts):
        self.f.pfx_table()
        self.f.pfx_theme(PALETTES.index(palette))
        for coords in RAILS:
            self.f.mfx_seg(*coords, 5, 0.8)
        for i, (x, y) in enumerate(PIVOTS):
            self.f.pfx_flipper(i, x, y)
        for kind, x, y, direction in parts:
            if kind == "Bumper":
                self.f.pfx_pin(x, y, BUMP_RADIUS, 1.48, 100)
            elif kind == "Targets":
                for cx, cy in target_centers(x, y, direction):
                    self.f.pfx_pin(cx, cy, 7, 1.05, 200)
            elif kind in ("Bonus pad", "Spinner"):
                self.f.pfx_rollover(x, y, int(kind == "Spinner"))
            elif kind == "Raised ramp":
                self.f.pfx_ramp(*raised_ramp(x, y, direction))
            elif kind == "Slingshot":
                outer, top, tip = slingshot(x, y, direction)
                self.f.mfx_seg(*outer, *top, 3, 0.76)
                self.f.pfx_sling(*top, *tip)
                self.f.mfx_seg(*tip, *outer, 3, 0.76)
            else:
                self.f.mfx_seg(*guide_rail(x, y, direction), RAMP_RADIUS, 0.8)

        kind, _, arrangement = SIGNATURES[palette[0]]
        # Select the shot from its signature group, even if another group uses the same part.
        _, ref_x, ref_y, _ = next(part for part in arrangement if part[0] == kind)
        _, x, y, direction = min((part for part in parts if part[0] == kind),
                                 key=lambda part: abs(part[1] - ref_x) + abs(part[2] - ref_y))
        if kind == "Raised ramp":
            x, y = raised_ramp(x, y, direction)[:2]
        self.f.pfx_aim(x, y)
        if palette[0] == "Copperworks":
            self.f.pfx_bank(x, y)

    def next_table(self):
        best = None
        for _ in range(6):
            palette, parts = make_table(self.rng, self.palette)
            launches = [(self.rng.uniform(755, 860), self.rng.randint(1, 4))
                        for _ in range(BALLS_PER_TABLE)]
            self.set_physics(palette, parts)
            drains = sum(self.f.pfx_test_ball(speed, saves, PHYSICS_HZ, MAX_BALL_TIME)
                         for speed, saves in launches)
            rank = (drains, self.f.pfx_jackpot(), self.f.pfx_letters().bit_count(), bool(self.f.pfx_shot_made()), bool(self.f.pfx_rides()), bool(self.f.pfx_flips()))
            if best is None or rank > best[0]:
                best = rank, palette, parts, launches
            if all(rank) and drains == BALLS_PER_TABLE:
                break
        _, self.palette, self.parts, self.launches = best
        for launch in self.launches:
            self.set_physics(self.palette, self.parts)
            self.replay_frames = self.f.pfx_capture(*launch)
            if self.f.pfx_flips():
                break
        self.replay_time = 0.0
        self.replaying = False
        self.set_physics(self.palette, self.parts)
        self.balls = 0
        self.active = False
        self.wait = BUILD_INTERVAL
        self.installed = 0
        self.f.pfx_ball(0, 0)
        self.draw_board()
        self.panel_key = None

    def draw_board(self):
        self.fx.blit(board_picture(self.palette, self.parts[:self.installed]), 0, 0)

    def advance(self, dt):
        if self.replaying:
            self.replay_time += dt
            if self.replay_time < self.replay_duration:
                return
            self.replaying = False
        physics_dt = dt * PLAYBACK_RATE
        self.f.pfx_step(physics_dt)
        if not self.active:
            self.wait -= dt
            if self.wait > 0:
                return
            if self.installed < len(self.parts):
                self.installed += 1
                self.wait += BUILD_INTERVAL
                self.draw_board()
                if self.installed == len(self.parts) and self.replay_frames:
                    self.replaying = True
                    self.replay_duration = self.replay_frames / (FPS * PLAYBACK_RATE)
                return
            if self.balls == BALLS_PER_TABLE:
                self.next_table()
                return
            self.balls += 1
            self.active = True
            self.elapsed = self.still = 0.0
            self.f.pfx_ball(*self.launches[self.balls - 1])
            return

        self.elapsed += physics_dt
        self.still = self.still + physics_dt if self.f.mfx_get(0, 3) < 23 else 0
        if self.f.mfx_get(0, 2) != 0 or self.still >= 1.5 or self.elapsed >= MAX_BALL_TIME:
            self.active = False
            self.wait = 2.5 if self.balls == BALLS_PER_TABLE else 1.3
            self.f.pfx_ball(0, 0)

    def settings(self):
        appkit.settings_loop(self.fx.page, self.touch, self.clock, [], PICKER, DEVICE,
                             (255, 207, 117), (21, 22, 40), title="Pinball settings")
        self.draw_board()
        self.panel_key = None

    def draw_panel(self):
        clock = time.localtime(self.clock.wall())
        letters, jackpot = self.f.pfx_letters(), self.f.pfx_jackpot()
        goal = self.f.pfx_goal()
        theme = self.palette[0]
        key = (self.replaying, goal, clock.tm_hour, clock.tm_min, letters, jackpot, self.balls, self.active, self.installed)
        if key == self.panel_key:
            return
        self.panel_key = key
        img = Image.new("RGB", (W - 556, H), INK)
        d = ImageDraw.Draw(img)

        def label(x, y, text, size, fill=WHITE, bold=False, anchor="lt"):
            d.text((x, y), text, fill=fill, font=appkit.font(size, bold), anchor=anchor)

        d.rounded_rectangle((10, 10, 231, 467), radius=23, fill="#342937", outline="#9a6b55", width=2)
        d.rounded_rectangle((15, 15, 226, 462), radius=18, fill=PANEL, outline="#573e49", width=2)
        d.rounded_rectangle((24, 24, 217, 122), radius=10, fill="#713747", outline="#d5966b", width=2)
        d.line((32, 29, 209, 29), fill="#f1b882")
        label(120, 51, "Pinball", 34, "#4a273a", True, "mm")
        label(120, 48, "Pinball", 34, "#ffe2a5", True, "mm")
        d.line((49, 79, 191, 79), fill="#b87262")
        label(120, 99, self.palette[0], 20, WHITE, True, "mm")
        d.rounded_rectangle((24, 134, 217, 237), radius=9, fill="#3c2b34", outline="#946350", width=2)
        d.rounded_rectangle((30, 140, 211, 231), radius=6, fill="#211a22", outline="#120f17", width=2)
        label(42, 153, "Local time", 16, GOLD)
        time_display(d, clock)
        d.line((31, 283, 210, 283), fill="#6b4f57")
        if theme == "Copperworks":
            label(120, 260, f"Targets down  {goal}/3", 18, GOLD, True, "mm")
        elif theme == "Meteor Field":
            label(120, 260, f"Bumper hits  {goal}", 18, GOLD, True, "mm")
        for i, letter in enumerate(WORDS[theme] if theme in ("Boardwalk", "Jade Arcade") else ""):
            x = 43 + 44 * i
            lit = letters & (1 << i)
            d.rounded_rectangle((x-11, 245, x+21, 275), radius=5,
                                fill="#935c38" if lit else "#253a40")
            label(x+5, 260, letter, 20, GOLD if lit else MUTED, True, "mm")
        label(31, 303, "Balls", 17, MUTED)
        for i in range(BALLS_PER_TABLE):
            x = 109 + i * 32
            live = self.active and i == self.balls - 1
            disk(d, x, 311, 11, "#181a24")
            disk(d, x, 310, 9, "#b77659")
            disk(d, x, 310, 7, GOLD if live else "#4c535b" if i >= self.balls else "#302830")
            if live or i >= self.balls:
                disk(d, x - 2, 308, 2, "#fff0c3" if live else "#9bb0aa")
        if self.installed < len(self.parts):
            label(31, 350, "Building table", 17, WHITE, True)
            if self.installed:
                label(31, 377, self.parts[self.installed - 1][0], 16, MUTED)
        elif self.replaying:
            label(31, 350, "Shot replay", 17, GOLD, True)
        elif not self.active:
            label(31, 350, "Changing tables" if self.balls == BALLS_PER_TABLE else "Launching next ball", 17)
        if self.active:
            if theme == "Copperworks":
                message = "Bank cleared!" if goal == 3 else "Drop all three targets"
            elif theme == "Meteor Field":
                message = f"Next shower in {5 - goal % 5} hits"
            elif theme == "Boardwalk" and goal:
                message = ("Locking ball", "Ramp releases lock", "Multiball awarded!")[goal-1]
            elif letters == 15:
                message = "Jackpot collected!" if jackpot else SIGNATURES[theme][1]
            else:
                message = "Light all four letters"
            label(31, 350, message, 16, GOLD)
        label(120, 446, "Hold for Settings", 15, MUTED, anchor="mm")
        self.fx.blit(img, 556, 0)

    def step(self, dt):
        self.advance(dt)
        self.draw_panel()
        self.fx.clear()
        if self.replaying:
            self.f.pfx_replay(int(self.replay_frames * self.replay_time / self.replay_duration))
        else:
            self.f.pfx_draw(int(not self.active and self.balls < BALLS_PER_TABLE))
        if self.hold:
            self.fx.group()
            self.fx.line(585, 459, 585 + self.hold * 181, 459, 2, (255, 207, 117))
        self.fx.frame()

    def draw_hold(self, fraction):
        self.hold = fraction

    def run(self):
        appkit.hands_off_loop(self.clock, self.presses, self.backlight, FPS,
                              self.step, self.settings, self.draw_hold)


if __name__ == "__main__":
    try:
        App().run()
    except KeyboardInterrupt:
        pass
