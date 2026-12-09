"""A hands-off pinball machine that builds a new table every round."""
import ctypes
from dataclasses import dataclass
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

GOALS = ("lock", "bank", "shower", "spell")         # (fx/pinballfx.c's enum, in this order)
EFFECTS = ("streaks", "confetti", "bubbles", "embers", "snow")
# fx/pinballfx.c's color slots, in order: what the C side draws (flippers, flashes, the celebration).
COLOR_SLOTS = ("flip_body", "flip_top", "flip_shine", "flip_pivot", "bump_flash", "bump_core", "hit_ring",
               "pad_flash", "spin_body", "spin_blade", "lit_ring", "aim_on", "aim_off", "fx_head", "fx_tail",
               "gate", "bank_down")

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


def mix(a, b, t):
    """Color a moved fraction t of the way toward b."""
    a, b = ImageColor.getrgb(a), ImageColor.getrgb(b)
    return "#%02x%02x%02x" % tuple(round(x + (y - x) * t) for x, y in zip(a, b))


def lighter(color, t): return mix(color, "#ffffff", t)
def darker(color, t): return mix(color, "#000000", t)


def part_picture(d, kind, x, y, direction, look):
    if kind == "Bumper":
        main, glow = look["bumper"], look["glow"]
        disk(d, x + 3, y + 6, 19, "#11212b")
        for offset, radius, color in ((2, 18, darker(main, 0.5)), (0, 17, main),
                                      (-2, 14, lighter(main, 0.3)), (-2, 11, darker(main, 0.55)),
                                      (-3, 9, darker(main, 0.3)), (-3, 4, glow)):
            disk(d, x, y + offset, radius, color)
        d.arc((x - 15, y - 17, x + 15, y + 13), 195, 325, fill=lighter(glow, 0.5), width=2)
        for dx in (-10, 10):
            disk(d, x + dx, y + 6, 2, lighter(glow, 0.5))
    elif kind == "Bonus pad":
        main = look["pad"]
        disk(d, x, y + 1, 19, darker(main, 0.7))
        disk(d, x, y, 17, lighter(main, 0.3))
        disk(d, x, y, 15, main)
        d.arc((x - 14, y - 14, x + 14, y + 14), 185, 335, fill=lighter(main, 0.65), width=2)
        d.polygon(((x, y - 10), (x + 8, y), (x, y + 10), (x - 8, y)), fill=lighter(main, 0.62))
        d.polygon(((x, y - 7), (x + 4, y), (x, y + 4), (x - 4, y)), fill=lighter(main, 0.9))
    elif kind == "Spinner":
        main = look["spinner"]
        disk(d, x + 2, y + 4, 16, "#152136")
        disk(d, x, y, 15, main)
        disk(d, x, y, 13, darker(main, 0.55))
        d.line((x - 12, y + 2, x + 12, y + 2), fill=darker(main, 0.75), width=5)
        d.line((x - 12, y, x + 12, y), fill=lighter(main, 0.5), width=4)
        disk(d, x, y, 3, WHITE)
    elif kind == "Targets":
        main = look["target"]
        centers = target_centers(x, y, direction)
        rail(d, (*centers[0], *centers[-1]), 7, darker(main, 0.7))
        for cx, cy in centers:
            d.rounded_rectangle((cx - 7, cy - 6, cx + 7, cy + 10), radius=3, fill=darker(main, 0.35))
            d.rounded_rectangle((cx - 7, cy - 8, cx + 7, cy + 6), radius=3,
                                fill=main, outline=lighter(main, 0.5))
            d.line((cx - 3, cy + 1, cx + 3, cy + 1), fill=darker(main, 0.25), width=2)
    elif kind == "Raised ramp":
        raised_ramp_picture(d, x, y, direction)
    elif kind == "Slingshot":
        main = look["sling"]
        points = slingshot(x, y, direction)
        d.polygon([(px + 2, py + 4) for px, py in points], fill="#15232e")
        d.polygon(points, fill=main, outline=mix(main, look["glow"], 0.6), width=2)
        d.line((points[0], points[2]), fill=lighter(look["glow"], 0.5), width=3)
        for px, py in points:
            screw(d, px, py)
    else:
        main = look["guide"]
        x0, y0, x1, y1 = guide_rail(x, y, direction)
        rail(d, (x0 + 3, y0 + 5, x1 + 3, y1 + 5), 6, "#0d222c")
        rail(d, (x0, y0, x1, y1), RAMP_RADIUS + 1, main)
        rail(d, (x0, y0 - 1, x1, y1 - 1), 3, lighter(main, 0.3))
        d.line((x0, y0 - 3, x1, y1 - 3), fill=lighter(main, 0.65), width=2)
        for px, py in ((x0, y0), (x1, y1)):
            screw(d, px, py)


def guide_rail(x, y, direction):
    return x - 28 * direction, y + 11, x + 28 * direction, y - 11


def slingshot(x, y, direction):
    return ((x - 25 * direction, y - 15),
            (x + 13 * direction, y - 9),
            (x + 6 * direction, y + 20))


# ---------------------------------------------------------------------- the printed playfield art
# Each draws the back of the field (above about y 250) in quiet colors: the parts go on top, and the
# lower half stays plain so the chrome ball reads against it.

def art_boardwalk(d):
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


def gear(d, cx, cy, r, teeth, fill, edge, hub, spoke):
    pts = []
    for k in range(teeth * 4):
        a = math.tau * k / (teeth * 4)
        radius = r if k % 4 in (1, 2) else r-5
        pts.append((cx+radius*math.cos(a), cy+radius*math.sin(a)))
    d.polygon(pts, fill=fill, outline=edge)
    disk(d, cx, cy, r-12, hub)
    for k in range(5):
        a = math.tau * k / 5
        d.line((cx, cy, cx+(r-13)*math.cos(a), cy+(r-13)*math.sin(a)), fill=spoke, width=5)
    disk(d, cx, cy, 7, edge)


def art_copperworks(d):
    for cx, cy, r, teeth in ((198, 110, 54, 14), (283, 137, 42, 12), (340, 83, 30, 10)):
        gear(d, cx, cy, r, teeth, "#765d50", "#b58a61", "#384342", "#796352")


def art_meteor(d):
    for i in range(70):
        x, y = 51+(i*113)%419, 37+(i*i*7+i*13)%192
        disk(d, x, y, 1 if i%6 else 2, "#7e8cab")
    d.ellipse((203, 58, 306, 161), fill="#655476", outline="#b58ba3", width=2)
    for y, w in ((80, 32), (88, 41), (110, 47), (123, 41), (136, 31)):
        d.line((255-w, y, 255+w, y+4), fill="#94718a", width=3)
    for k in (0, 5):
        d.arc((164-k, 92-k, 344+k, 139+k), 0, 180, fill="#cca684", width=3)


def art_jade(d):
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


def light_string(d, x0, y0, x1, y1, sag, colors, wire="#6a5a5a"):
    """A drooping wire of bulbs from (x0, y0) to (x1, y1)."""
    points = []
    for i in range(17):
        t = i / 16
        points.append((x0 + (x1 - x0) * t, y0 + (y1 - y0) * t + sag * 4 * t * (1 - t)))
    d.line(points, fill=wire, width=1)
    for i, (x, y) in enumerate(points[1:-1:2]):
        disk(d, x, y + 2, 2, colors[i % len(colors)])


def art_circus(d):
    # The big top: striped canvas under strings of lights.
    apex, left, right, base = (255, 40), 150, 360, 176
    stripes = 8
    for i in range(stripes):
        x0 = left + (right - left) * i / stripes
        x1 = left + (right - left) * (i + 1) / stripes
        d.polygon((apex, (x0, base), (x1, base)), fill="#7c3a55" if i % 2 else "#a8876c")
    for i in range(stripes):
        x = left + (right - left) * (i + 0.5) / stripes
        d.chord((x - 14, base - 9, x + 14, base + 11), 0, 180, fill="#5e2c48")
    d.rectangle((236, 150, 274, 186), fill="#2c1a2c")
    d.line((255, 40, 255, 22), fill="#c9a37a", width=2)
    d.polygon(((256, 22), (274, 27), (256, 32)), fill="#b85a60")
    bulbs = ("#d9ad6a", "#c4676a", "#86a7c4")
    light_string(d, 48, 70, 255, 44, 26, bulbs)
    light_string(d, 255, 44, 472, 70, 26, bulbs)
    light_string(d, 60, 120, 470, 120, 40, bulbs)
    for x, h in ((100, 34), (410, 30)):
        d.polygon(((x - 18, 205), (x, 205 - h), (x + 18, 205)), fill="#4e2b45")
        d.line((x, 205 - h, x, 205 - h - 10), fill="#a58a6a")


def art_reef(d):
    # A little submarine among kelp and rising bubbles.
    for x in (110, 200, 330, 420):
        d.polygon(((x - 16, 30), (x + 16, 30), (x + 60, 240), (x + 22, 240)), fill="#174b57")
    for base, height in ((52, 150), (78, 110), (440, 140), (470, 100)):
        stem = [(base + 9 * math.sin(i * 0.7 + base), 250 - height * i / 12) for i in range(13)]
        d.line(stem, fill="#2c6a58", width=5, joint="curve")
        for i, (x, y) in enumerate(stem[2::2]):
            side = 1 if i % 2 else -1
            d.ellipse((x + (2 if side > 0 else -14), y - 4, x + (14 if side > 0 else -2), y + 3), fill="#3a7d63")
    d.ellipse((186, 88, 330, 140), fill="#3b6f76", outline="#86b6b0", width=2)
    d.rounded_rectangle((236, 62, 274, 94), radius=8, fill="#3b6f76", outline="#86b6b0", width=2)
    d.line((262, 62, 262, 46, 276, 46), fill="#86b6b0", width=3)
    for x in (214, 246, 278, 306):
        disk(d, x, 113, 8, "#86b6b0")
        disk(d, x, 113, 6, "#a9d6c8")
    d.line((330, 104, 342, 124), fill="#86b6b0", width=4)
    d.line((342, 104, 330, 124), fill="#86b6b0", width=4)
    for i in range(24):
        x, y = 70 + (i * 97) % 380, 40 + (i * 53) % 200
        r = 2 + i % 4
        d.ellipse((x - r, y - r, x + r, y + r), outline="#5aa0a4", width=1)


def art_gold_rush(d):
    # Mesas at sunset and a train crossing a timber trestle.
    disk(d, 330, 92, 30, "#c28a55")
    d.polygon(((40, 150), (70, 96), (150, 96), (178, 150)), fill="#7c4f37")
    d.polygon(((300, 150), (322, 112), (420, 112), (470, 150)), fill="#6e4532")
    d.polygon(((150, 150), (170, 124), (226, 124), (246, 150)), fill="#8c5c3d")
    d.rectangle((40, 150, 470, 158), fill="#5c3c2c")
    deck = 172
    d.line((50, deck, 460, deck), fill="#a07850", width=4)
    for x in range(60, 460, 40):
        d.line((x, deck, x - 14, 236), fill="#6a4a36", width=3)
        d.line((x, deck, x + 14, 236), fill="#6a4a36", width=3)
        d.line((x - 10, 214, x + 10, 214), fill="#6a4a36", width=2)
    x = 170
    d.rectangle((x, deck - 24, x + 54, deck - 4), fill="#3a2a24")
    d.rectangle((x + 34, deck - 38, x + 54, deck - 24), fill="#3a2a24")
    d.rectangle((x + 6, deck - 36, x + 14, deck - 24), fill="#3a2a24")
    d.polygon(((x - 10, deck - 4), (x, deck - 14), (x, deck - 4)), fill="#3a2a24")
    for k in range(3):
        d.rectangle((x + 62 + 46 * k, deck - 20, x + 100 + 46 * k, deck - 4), fill="#4a342a")
    for k in range(9):
        disk(d, x + 6 + 22 * k, deck - 3, 4, "#b07a46")
    for k, (px, py) in enumerate(((180, 120), (166, 104), (150, 92), (132, 84))):
        disk(d, px, py, 7 + 2 * k, "#7a6658")


def art_volcano(d):
    # An island volcano glowing at the crater, with palms on the shore.
    for k, (x, y, r) in enumerate(((268, 52, 16), (284, 36, 20), (306, 26, 14), (246, 40, 12))):
        disk(d, x, y, r, "#4c4042" if k % 2 else "#564648")
    d.polygon(((130, 210), (226, 72), (290, 72), (390, 210)), fill="#3e3234")
    d.polygon(((160, 210), (232, 96), (284, 96), (360, 210)), fill="#4a3a3a")
    d.ellipse((222, 64, 294, 82), fill="#b4532c")
    d.ellipse((234, 67, 282, 78), fill="#e08a3a")
    for path in (((238, 80), (222, 104), (214, 128), (196, 156)), ((278, 80), (292, 102), (298, 124), (318, 150))):
        d.line(path, fill="#8a3e26", width=3, joint="curve")
    d.line((40, 210, 470, 210), fill="#3c5c60", width=3)
    for x, lean in ((80, 1), (430, -1)):
        trunk = [(x + lean * 10 * (i / 6) ** 2, 230 - 70 * i / 6) for i in range(7)]
        d.line(trunk, fill="#5a4636", width=5, joint="curve")
        tx, ty = trunk[-1]
        for a in (-150, -110, -60, -20, 200):
            r = math.radians(a)
            d.line((tx, ty, tx + 30 * math.cos(r), ty + 16 * math.sin(r) + 8), fill="#3c5a3a", width=4)


def art_alpine(d):
    # Snowy peaks, a chairlift and the pine line.
    for peak, color in (((60, 200, 160, 70, 260, 200), "#3e526a"), ((200, 200, 320, 52, 450, 200), "#4a607a"),
                        ((330, 200, 420, 100, 480, 200), "#3a4c62")):
        x0, y0, px, py, x1, y1 = peak
        d.polygon(((x0, y0), (px, py), (x1, y1)), fill=color)
        d.polygon(((px - (px - x0) * 0.3, py + (y0 - py) * 0.3), (px, py), (px + (x1 - px) * 0.3, py + (y1 - py) * 0.3),
                   (px + 6, py + (y0 - py) * 0.24), (px - 8, py + (y0 - py) * 0.27)), fill="#b4c4cc")
    d.line((80, 196, 430, 70), fill="#8c8478", width=2)
    for k in range(1, 8):
        t = k / 8
        x, y = 80 + 350 * t, 196 - 126 * t
        d.line((x, y, x, y + 12), fill="#8c8478")
        d.rounded_rectangle((x - 6, y + 12, x + 6, y + 18), radius=2, fill="#a86a50")
    for x in range(48, 470, 22):
        h = 22 + (x * 7) % 16
        d.polygon(((x - 10, 236), (x, 236 - h), (x + 10, 236)), fill="#2c4a3e")
    d.rectangle((214, 206, 262, 232), fill="#5a4436")
    d.polygon(((206, 208), (238, 188), (270, 208)), fill="#b4c4cc")
    for x in (224, 246):
        d.rectangle((x, 214, x + 8, 222), fill="#d6a85c")


def art_holiday(d):
    # A snowy village at night around a lit tree.
    disk(d, 400, 64, 18, "#c9c2a4")
    disk(d, 408, 58, 15, "#26384a")
    for i in range(40):
        x, y = 50 + (i * 89) % 410, 34 + (i * 37) % 170
        disk(d, x, y, 1, "#9aaab8")
    for x, w, h in ((60, 60, 44), (126, 52, 54), (330, 56, 50), (394, 64, 40)):
        top = 222 - h
        d.rectangle((x, top, x + w, 222), fill="#3a3640")
        d.polygon(((x - 6, top + 2), (x + w // 2, top - 22), (x + w + 6, top + 2)), fill="#c6ccd2")
        for wx in (x + 10, x + w - 20):
            d.rectangle((wx, top + 12, wx + 10, top + 22), fill="#d6a85c")
    for k, (w, y) in enumerate(((70, 200), (56, 168), (42, 138), (28, 110))):
        d.polygon(((255 - w, y), (255, y - 46), (255 + w, y)), fill="#25493a" if k % 2 else "#2b5240")
    d.rectangle((248, 200, 262, 222), fill="#4a3428")
    bulbs = ("#d9ad6a", "#c4676a", "#86a7c4")
    for k, (w, y) in enumerate(((60, 190), (46, 158), (32, 128))):
        for i in range(5):
            x = 255 - w + 2 * w * i / 4
            disk(d, x, y - 4 - 6 * math.sin(math.pi * i / 4), 2, bulbs[(i + k) % 3])
    d.polygon([(255 + 9 * math.cos(math.tau * k / 10 - math.pi / 2) * (1 if k % 2 == 0 else 0.45),
                64 + 9 * math.sin(math.tau * k / 10 - math.pi / 2) * (1 if k % 2 == 0 else 0.45)) for k in range(10)],
              fill="#e8c86a")
    d.line((40, 224, 470, 224), fill="#c6ccd2", width=3)


def art_haunted(d):
    # The manor against a full moon, bats, and a crooked fence.
    disk(d, 330, 96, 52, "#a89a74")
    disk(d, 330, 96, 46, "#b6a77e")
    d.rectangle((150, 120, 330, 210), fill="#1e1a2a")
    d.polygon(((140, 122), (240, 70), (340, 122)), fill="#1e1a2a")
    for x, top in ((150, 64), (300, 80)):
        d.rectangle((x, top, x + 30, 210), fill="#1e1a2a")
        d.polygon(((x - 6, top), (x + 15, top - 34), (x + 36, top)), fill="#1e1a2a")
    for wx, wy in ((176, 140), (212, 140), (248, 140), (284, 140), (212, 176), (284, 176), (160, 96), (310, 110)):
        d.rectangle((wx, wy, wx + 12, wy + 16), fill="#c08a3c" if (wx + wy) % 3 else "#3a3046")
    d.rectangle((236, 180, 256, 210), fill="#3a3046")
    for i, (x, y) in enumerate(((110, 70), (140, 52), (400, 150), (380, 60), (430, 90))):
        s = 6 + i % 3
        d.line(((x - 2 * s, y - s), (x - s, y), (x, y - s * 0.4), (x + s, y), (x + 2 * s, y - s)), fill="#2a2234", width=3)
    branches = (((70, 230), (74, 160), (60, 120)), ((74, 170), (100, 140), (118, 132)), ((72, 150), (48, 128)),
                ((440, 230), (436, 150), (452, 112)), ((438, 170), (410, 144)))
    for path in branches:
        d.line(path, fill="#2a2234", width=4, joint="curve")
    for x in range(48, 470, 14):
        d.line((x, 216, x, 232 - (x * 3) % 5), fill="#3c3446", width=3)
        d.polygon(((x - 3, 216), (x, 209), (x + 3, 216)), fill="#3c3446")
    d.line((44, 222, 470, 222), fill="#3c3446", width=2)


# ---------------------------------------------------------------------- the themes

@dataclass(frozen=True, eq=False)
class Theme:
    name: str
    felt: str                  # the playfield (lit from the back)
    trim: str                  # the cabinet's frame and the panel's sign
    goal: str                  # one of GOALS
    word: str                  # four letters on the bonus pads, for the lock and spell goals
    shot: tuple                # the featured shot: (part, its name on the panel, the arrangement it's in)
    plans: tuple               # (rear, middle, front) arrangements that keep the shot open
    art: object                # draws the printed art at the back of the field
    look: dict                 # the parts' colors
    effect: str                # one of EFFECTS, played when the goal is made
    counter: str = ""          # bank and shower: what the panel counts
    task: str = ""             # bank and shower: the goal on the panel ({n}: hits to go)
    months: tuple = ()         # only in these months (1-12); empty: all year


ORIGINAL = dict(bumper="#ee7765", pad="#23767a", spinner="#ad8acc", target="#ffbc71", sling="#9d4d60",
                guide="#416c78", flipper="#9b4656", glow="#ffdf80", fx=("#ffe2ab", "#d19b85"))


def look(**colors):
    return {**ORIGINAL, **colors}


RAMP_PLANS, BANK_PLANS = ((0, 0, 0), (0, 2, 0)), ((1, 1, 0), (2, 1, 2))
BUMPER_PLANS, SPINNER_PLANS = ((1, 0, 1), (2, 2, 1)), ((0, 2, 0), (2, 2, 2))
RAMP_SHOT = ("Raised ramp", "Cross-table ramp", REAR_SHOTS[0])
BANK_SHOT = ("Targets", "Target bank", MIDFIELD[1])
BUMPER_SHOT = ("Bumper", "Bumper cluster", BUMPER_BANKS[1])
SPINNER_SHOT = ("Spinner", "Spinner lane", MIDFIELD[2])

THEMES = (
    Theme("Boardwalk", "#163642", "#572e47", "lock", "PIER", RAMP_SHOT, RAMP_PLANS, art_boardwalk,
          look(), "confetti"),
    Theme("Copperworks", "#363d3c", "#60412f", "bank", "", BANK_SHOT, BANK_PLANS, art_copperworks,
          look(bumper="#e0884f", spinner="#b98d6a", target="#ffb35c", sling="#7c4a32", guide="#6d7a70",
               flipper="#8a4b35", glow="#ffc977", fx=("#ffd28a", "#c07a48")),
          "embers", "Targets down", "Drop all three targets"),
    Theme("Meteor Field", "#252c4c", "#513458", "shower", "", BUMPER_SHOT, BUMPER_PLANS, art_meteor,
          look(pad="#3b6aa0", sling="#6a4a8a", flipper="#5a4a8a", guide="#5a6a9a", glow="#ffe2ab"),
          "streaks", "Bumper hits", "Next shower in {n} hits"),
    Theme("Jade Arcade", "#254238", "#4a4230", "spell", "JADE", SPINNER_SHOT, SPINNER_PLANS, art_jade,
          look(bumper="#4fb08a", pad="#b5473a", spinner="#d4b067", target="#e9c27a", sling="#a33a34",
               guide="#7a8a5a", flipper="#2f7a5a", glow="#f3e0a0", fx=("#f3e0a0", "#c04a3a")),
          "confetti"),
    Theme("Night Circus", "#33203c", "#5c2a3a", "spell", "RING", BUMPER_SHOT, BUMPER_PLANS, art_circus,
          look(bumper="#e8505b", pad="#3a62b0", spinner="#e7b33d", target="#f6d06a", sling="#2f6d9a",
               guide="#b08840", flipper="#c43c4a", glow="#ffe08a", fx=("#ff6b6b", "#6bb7ff")),
          "confetti"),
    Theme("Deep Reef", "#103844", "#4e4a2e", "spell", "DIVE", SPINNER_SHOT, SPINNER_PLANS, art_reef,
          look(bumper="#ff8a5c", pad="#c99a3a", spinner="#7fd0e0", target="#f08a9a", sling="#2f6c8a",
               guide="#5b9aa8", flipper="#c8902c", glow="#bff3ff", fx=("#d8f4ff", "#7fc6d8")),
          "bubbles"),
    Theme("Gold Rush", "#3a2c24", "#6b3b24", "lock", "GOLD", RAMP_SHOT, RAMP_PLANS, art_gold_rush,
          look(bumper="#d9a03a", pad="#3f8aa0", spinner="#c06a3a", target="#f0c45a", sling="#7a3c26",
               guide="#8a7a6a", flipper="#9a5a2c", glow="#ffd36a", fx=("#ffd36a", "#e8a03a")),
          "confetti"),
    Theme("Volcano Isle", "#2a2224", "#5e2a1c", "shower", "", BUMPER_SHOT, BUMPER_PLANS, art_volcano,
          look(bumper="#ff6a2a", pad="#2f8a86", spinner="#e0a040", target="#ffb050", sling="#7a2a22",
               guide="#6a5a5a", flipper="#8a2e22", glow="#ffc060", fx=("#ffcf6a", "#ff6a2a")),
          "embers", "Lava hits", "Next eruption in {n} hits"),
    Theme("Alpine Lodge", "#22344a", "#3a4a34", "bank", "", BANK_SHOT, BANK_PLANS, art_alpine,
          look(bumper="#d9463e", pad="#3f8a6a", spinner="#d8e2e6", target="#e0574a", sling="#3a5a7a",
               guide="#8aa0b0", flipper="#c23a32", glow="#fff4d0", fx=("#ffffff", "#cfe2ee")),
          "snow", "Gates down", "Clear all three gates"),
    Theme("Snowy Village", "#1c2c3c", "#6a2430", "spell", "SNOW", RAMP_SHOT, RAMP_PLANS, art_holiday,
          look(bumper="#d63a3a", pad="#2f7a4a", spinner="#e8c35a", target="#f2e0b0", sling="#2f5a3a",
               guide="#c9b38a", flipper="#b02a30", glow="#fff0b0", fx=("#ffffff", "#d8e6f0")),
          "snow", months=(12,)),
    Theme("Haunted Manor", "#262034", "#3e2a4a", "bank", "", BANK_SHOT, BANK_PLANS, art_haunted,
          look(bumper="#e8853a", pad="#6a4a9a", spinner="#8ac04a", target="#c8c0b0", sling="#4a2a5a",
               guide="#6a6a7a", flipper="#d9762a", glow="#f0d070", fx=("#b8f070", "#a070e0")),
          "embers", "Graves down", "Topple all three graves", months=(10,)),
)
SEASONAL_SHARE = 0.4          # in its month, how often a seasonal theme is picked


def pick_theme(rng, previous=None, month=0):
    """A theme for the next table: APP_THEME names one (preview); else any but the last, and in October
    or December, often that month's own."""
    wanted = os.environ.get("APP_THEME", "").strip().lower()
    if wanted:
        for theme in THEMES:
            if theme.name.lower() == wanted:
                return theme
        sys.exit("pinball: APP_THEME: no theme %r (have: %s)" % (wanted, ", ".join(t.name for t in THEMES)))
    seasonal = [t for t in THEMES if month in t.months and t is not previous]
    regular = [t for t in THEMES if not t.months and t is not previous]
    return rng.choice(seasonal if seasonal and rng.random() < SEASONAL_SHARE else regular)


def make_table(rng, previous=None, month=0):
    theme = pick_theme(rng, previous, month)
    # Keep the approach to the featured shot open. Each variation pairs the
    # midfield with a compatible bumper bank instead of sampling them separately.
    rear, middle, front = rng.choice(theme.plans)
    parts = []
    for arrangement in (REAR_SHOTS[rear], MIDFIELD[middle], BUMPER_BANKS[front]):
        dx, dy = rng.randint(-6, 6), rng.randint(-4, 4)
        parts.extend((kind, x + dx, y + dy, direction) for kind, x, y, direction in arrangement)
    return theme, parts + list(LOWER_FIELD)


def featured(theme, parts):
    """The part the flippers aim for: the theme's kind of shot, nearest where its arrangement puts it."""
    kind, _, arrangement = theme.shot
    _, ref_x, ref_y, _ = next(part for part in arrangement if part[0] == kind)
    return min((part for part in parts if part[0] == kind),
               key=lambda part: abs(part[1] - ref_x) + abs(part[2] - ref_y))


def c_colors(theme):
    """fx/pinballfx.c's colors (COLOR_SLOTS) for this theme."""
    lk = theme.look
    flipper, glow, (head, tail) = lk["flipper"], lk["glow"], lk["fx"]
    colors = dict(flip_body=flipper, flip_top=lighter(flipper, 0.3), flip_shine=lighter(glow, 0.3),
                  flip_pivot=darker(flipper, 0.35), bump_flash=lighter(lk["bumper"], 0.25), bump_core=glow,
                  hit_ring=glow, pad_flash=lighter(lk["pad"], 0.7), spin_body=darker(lk["spinner"], 0.5),
                  spin_blade=lighter(lk["spinner"], 0.55), lit_ring=glow, aim_on=lighter(glow, 0.2),
                  aim_off=darker(glow, 0.45), fx_head=head, fx_tail=tail, gate=glow,
                  bank_down=darker(lk["target"], 0.2))
    return [int(colors[slot][1:], 16) for slot in COLOR_SLOTS]


@lru_cache(maxsize=1)
def cabinet(theme):
    felt, trim = theme.felt, theme.trim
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
    theme.art(art)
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


INSERT_GAP = {"Bumper": 25, "Targets": 19, "Spinner": 21, "Raised ramp": 13}


def shot_insert(d, theme, part):
    """Lit arrows on the playfield pointing up at the featured shot (drawn under the parts)."""
    kind, x, y, direction = part
    if kind == "Raised ramp":
        x, y = raised_ramp(x, y, direction)[:2]
    if kind == "Targets":
        centers = target_centers(x, y, direction)
        d.rounded_rectangle((min(c[0] for c in centers) - 13, min(c[1] for c in centers) - 13,
                             max(c[0] for c in centers) + 13, max(c[1] for c in centers) + 15),
                            radius=8, fill=darker(theme.look["glow"], 0.62))
    glow = theme.look["glow"]
    top = y + INSERT_GAP[kind]
    for k in range(3):
        cy = top + 11 * k
        d.polygon(((x, cy), (x + 9, cy + 9), (x + 5, cy + 9), (x, cy + 4), (x - 5, cy + 9), (x - 9, cy + 9)),
                  fill=mix(glow, theme.felt, 0.25 + 0.25 * k))


def board_picture(theme, parts, shot=None):
    image = cabinet(theme).copy()
    draw = ImageDraw.Draw(image)
    if shot in parts:
        shot_insert(draw, theme, shot)
    letters = iter(theme.word)
    for part in sorted(parts, key=lambda part: part[0] == "Raised ramp"):
        part_picture(draw, *part, theme.look)
        if part[0] == "Bonus pad" and theme.word:
            _, x, y, _ = part
            disk(draw, x, y, 12, darker(theme.look["pad"], 0.25))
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
            ("pfx_color", [I, I], None), ("pfx_effect", [I], None),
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
        self.theme = None
        self.hold = 0.0
        self.next_table()

    def set_physics(self, theme, parts):
        self.f.pfx_table()
        self.f.pfx_theme(GOALS.index(theme.goal))
        for slot, rgb in enumerate(c_colors(theme)):
            self.f.pfx_color(slot, rgb)
        self.f.pfx_effect(EFFECTS.index(theme.effect))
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

        # Select the shot from its signature group, even if another group uses the same part.
        kind, x, y, direction = featured(theme, parts)
        if kind == "Raised ramp":
            x, y = raised_ramp(x, y, direction)[:2]
        self.f.pfx_aim(x, y)
        if theme.goal == "bank":
            self.f.pfx_bank(x, y)

    def next_table(self):
        best = None
        month = time.localtime(self.clock.wall()).tm_mon
        for _ in range(6):
            theme, parts = make_table(self.rng, self.theme, month)
            launches = [(self.rng.uniform(755, 860), self.rng.randint(1, 4))
                        for _ in range(BALLS_PER_TABLE)]
            self.set_physics(theme, parts)
            drains = sum(self.f.pfx_test_ball(speed, saves, PHYSICS_HZ, MAX_BALL_TIME)
                         for speed, saves in launches)
            rank = (drains, self.f.pfx_jackpot(), self.f.pfx_letters().bit_count(), bool(self.f.pfx_shot_made()), bool(self.f.pfx_rides()), bool(self.f.pfx_flips()))
            if best is None or rank > best[0]:
                best = rank, theme, parts, launches
            if all(rank) and drains == BALLS_PER_TABLE:
                break
        _, self.theme, self.parts, self.launches = best
        self.shot = featured(self.theme, self.parts)
        for launch in self.launches:
            self.set_physics(self.theme, self.parts)
            self.replay_frames = self.f.pfx_capture(*launch)
            if self.f.pfx_flips():
                break
        self.replay_time = 0.0
        self.replaying = False
        self.set_physics(self.theme, self.parts)
        self.balls = 0
        self.active = False
        self.wait = BUILD_INTERVAL
        self.installed = 0
        self.f.pfx_ball(0, 0)
        self.draw_board()
        self.panel_key = None

    def draw_board(self):
        self.fx.blit(board_picture(self.theme, self.parts[:self.installed], self.shot), 0, 0)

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
        theme = self.theme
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
        d.rounded_rectangle((24, 24, 217, 122), radius=10, fill=lighter(theme.trim, 0.12), outline="#d5966b", width=2)
        d.line((32, 29, 209, 29), fill="#f1b882")
        label(120, 51, "Pinball", 34, darker(theme.trim, 0.4), True, "mm")
        label(120, 48, "Pinball", 34, "#ffe2a5", True, "mm")
        d.line((49, 79, 191, 79), fill="#b87262")
        label(120, 99, theme.name, 20 if len(theme.name) < 14 else 18, WHITE, True, "mm")
        d.rounded_rectangle((24, 134, 217, 237), radius=9, fill="#3c2b34", outline="#946350", width=2)
        d.rounded_rectangle((30, 140, 211, 231), radius=6, fill="#211a22", outline="#120f17", width=2)
        label(42, 153, "Local time", 16, GOLD)
        time_display(d, clock)
        d.line((31, 283, 210, 283), fill="#6b4f57")
        if theme.goal == "bank":
            label(120, 260, f"{theme.counter}  {goal}/3", 18, GOLD, True, "mm")
        elif theme.goal == "shower":
            label(120, 260, f"{theme.counter}  {goal}", 18, GOLD, True, "mm")
        for i, letter in enumerate(theme.word):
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
            if theme.goal == "bank":
                message = "Bank cleared!" if goal == 3 else theme.task
            elif theme.goal == "shower":
                message = theme.task.format(n=5 - goal % 5)
            elif theme.goal == "lock" and goal:
                message = ("Locking ball", "Ramp releases lock", "Multiball awarded!")[goal-1]
            elif letters == 15:
                message = "Jackpot collected!" if jackpot else theme.shot[1]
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
