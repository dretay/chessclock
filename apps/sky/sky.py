"""Night sky: tonight's stars, planets and Moon over where you live, as a round star map, with the stories
of the star pictures.

The left of the screen is the sky as you'd see it lying on your back: the edge of the circle is the
horizon (north at the top; east is on the left, because you're looking up), the middle is straight
up. The stars twinkle (more near the horizon) and the whole sky turns slowly with the Earth, as the real
one does. The right is a card: one star picture (its lines drawn in, dot to dot), planet or the Moon
at a time, with its story and how to find it, and the way to look. It goes round what's up by
itself, hands off (taps do nothing). In daytime it shows tonight's sky, after dark.

Press and hold two seconds for Settings (place, star names, how long each card stays; Device
settings, Apps).

On a desktop (tools/snap.py):
  SKY_FB      the screen: /dev/fb0, or a plain file (800x480 XRGB)
  SKY_LIB     fx/libskyfx.so (.dylib on a Mac)
  and appkit's APP_FONTS, APP_SIM, APP_NOW
"""
import ctypes, math, os, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import appkit                                                   # noqa: E402
from appkit import W, H, SIM, font, wrap                        # noqa: E402
SYSTEM, DATA, PICKER, DEVICE = appkit.paths(HERE)

from PIL import Image, ImageDraw, ImageFilter                    # noqa: E402
import astro, skydata, stories                                  # noqa: E402

CONF = os.path.join(DATA, "sky.conf")
DEVICE_CONF = os.path.join(os.path.dirname(os.path.abspath(DATA)), "device.conf")
ZONE_LINK = os.path.join(os.path.dirname(os.path.abspath(DATA)), "system", "localtime")

# the layout: the dome (the sky) on the left, the card on the right
DCX, DCY, DR = 240, 240, 214                    # the dome: centre and radius (the horizon)
PX0, PY0, PX1, PY1 = 482, 14, 786, 466          # the card's panel
TX, TW = PX0 + 20, PX1 - PX0 - 40               # its text
HOLD_BAR = (TX, 92, TX + 120, 95)               # press and hold: a bar fills (as in the other apps)

# colours
BG = (5, 8, 20)
SKY_TOP, SKY_EDGE = (6, 10, 30), (20, 32, 66)
PANEL = (16, 20, 38)
TEXT, DIM, FAINT = (240, 242, 250), (196, 202, 222), (120, 130, 160)
GOLD, GOLD_TEXT = (255, 206, 84), (24, 20, 10)
LINE_DIM, LINE_ON = (62, 86, 140), (255, 206, 84)
GROUND = (14, 18, 26)

# places: (name, latitude, longitude); "auto" is the time zone's city
PLACES = [("New York", 40.71, -74.01), ("Chicago", 41.88, -87.63), ("Denver", 39.74, -104.99), ("Phoenix", 33.45, -112.07),
          ("Los Angeles", 34.05, -118.24), ("Anchorage", 61.22, -149.90), ("Honolulu", 21.31, -157.86), ("Halifax", 44.65, -63.57),
          ("San Juan", 18.47, -66.11), ("Mexico City", 19.43, -99.13), ("Orlando", 28.54, -81.38), ("London", 51.51, -0.13),
          ("Paris", 48.86, 2.35), ("Athens", 37.98, 23.73), ("Dubai", 25.20, 55.27), ("Shanghai", 31.23, 121.47),
          ("Tokyo", 35.68, 139.69), ("Sydney", -33.87, 151.21)]
ZONE_PLACE = {"America/New_York": "New York", "America/Chicago": "Chicago", "America/Denver": "Denver", "America/Phoenix": "Phoenix",
              "America/Los_Angeles": "Los Angeles", "America/Anchorage": "Anchorage", "Pacific/Honolulu": "Honolulu",
              "America/Halifax": "Halifax", "America/Puerto_Rico": "San Juan", "America/Mexico_City": "Mexico City",
              "Europe/London": "London", "Europe/Paris": "Paris", "Europe/Athens": "Athens", "Asia/Dubai": "Dubai",
              "Asia/Shanghai": "Shanghai", "Asia/Tokyo": "Tokyo", "Australia/Sydney": "Sydney"}
CARD_SECS = {"short": 15, "normal": 25, "long": 40}
CARD_LABELS = {"short": "Short (15 s)", "normal": "Normal (25 s)", "long": "Long (40 s)"}
NAMES_LABELS = {"on": "On", "bright": "Bright stars only", "off": "Off"}
DRAW_IN = 3.0                                   # seconds to draw a star picture's lines, dot to dot
PLANET_RGB = {"Mercury": (200, 190, 175), "Venus": (255, 246, 214), "Mars": (255, 120, 80), "Jupiter": (250, 222, 180),
              "Saturn": (238, 214, 150)}
FPS = 12                                        # (the twinkling: plenty, and light on the board)


def star_rgb(bv):
    """A star's colour from its colour index: blue-white to orange-red."""
    t = max(-0.3, min(1.8, bv))
    if t < 0.4:  k = (t + 0.3) / 0.7; return (int(170 + 85 * k), int(196 + 59 * k), 255)
    k = (t - 0.4) / 1.4; return (255, int(255 - 95 * k), int(255 - 170 * k))


def project(alt, az):
    """A place in the sky on the dome (stereographic: shapes stay right): (x, y), or None well below the horizon."""
    if alt < -25: return None
    z = (90 - alt) * astro.RAD
    r = DR * math.tan(z / 2)
    a = az * astro.RAD
    return DCX - r * math.sin(a), DCY - r * math.cos(a)


class Fx:
    def __init__(self):
        lib = os.environ.get("SKY_LIB") or os.path.join(HERE, "fx", "libskyfx.so")
        fx = self.fx = ctypes.CDLL(lib)
        F, I, U = ctypes.c_float, ctypes.c_int, ctypes.c_uint32
        fx.sfx_open.argtypes = [ctypes.c_char_p]
        fx.sfx_blit.argtypes = [I, I, I, I, ctypes.c_char_p, I]
        fx.sfx_blend.argtypes = [I, I, I, I, ctypes.c_char_p]
        fx.sfx_show.argtypes = [I, I, I, I]
        fx.sfx_show_sky.argtypes = [I, I, I, I, F]
        fx.sfx_clip.argtypes = [F, F, F]
        fx.sfx_line.argtypes = [F, F, F, F, F, U, F, I]
        fx.sfx_star.argtypes = [F, F, F, U, F]
        fx.sfx_twinkle.argtypes = [F]
        if fx.sfx_open(os.environ.get("SKY_FB", "/dev/fb0").encode()) != 0: sys.exit("sky: couldn't open the screen")
        fx.sfx_rotate(int(appkit.rotated(DEVICE_CONF)))                 # (the screen upside down: Device settings > Display)

    def blit(self, img, x, y, to_screen=True):
        img = img.convert("RGB"); self.fx.sfx_blit(x, y, img.width, img.height, img.tobytes(), 1 if to_screen else 0)

    def blend(self, img, x, y):
        img = img.convert("RGBA"); self.fx.sfx_blend(int(x), int(y), img.width, img.height, img.tobytes())

    def line(self, a, b, width, rgb, alpha=1.0, to_screen=False):
        self.fx.sfx_line(a[0], a[1], b[0], b[1], width, (rgb[0] << 16) | (rgb[1] << 8) | rgb[2], alpha, 1 if to_screen else 0)


def base_picture():
    """What never changes: the background, the dome's sky (darkest straight up), the ground round it
    with the compass, the card's panel."""
    img = Image.new("RGB", (W, H), BG)
    small = Image.radial_gradient("L").resize((2 * DR, 2 * DR))               # (0 in the middle, 255 at the edge)
    sky = Image.composite(Image.new("RGB", small.size, SKY_EDGE), Image.new("RGB", small.size, SKY_TOP),
                          small.point(lambda v: min(255, int((v / 255) ** 2.2 * 330))))
    mask = Image.new("L", (4 * DR, 4 * DR), 0); ImageDraw.Draw(mask).ellipse((0, 0, 4 * DR - 1, 4 * DR - 1), fill=255)
    img.paste(sky, (DCX - DR, DCY - DR), mask.resize((2 * DR, 2 * DR), Image.LANCZOS))
    # the horizon's glow (a city's light, a little) and the ring of ground round it
    ring = Image.new("L", (W, H), 0); rd = ImageDraw.Draw(ring)
    rd.ellipse((DCX - DR - 2, DCY - DR - 2, DCX + DR + 2, DCY + DR + 2), outline=255, width=3)
    ring = ring.filter(ImageFilter.GaussianBlur(3))
    img.paste((70, 90, 140), (0, 0), ring.point(lambda v: v // 2))
    d = ImageDraw.Draw(img)
    for label, az in (("N", 0), ("E", 90), ("S", 180), ("W", 270)):
        a = az * astro.RAD
        x, y = DCX - (DR + 9) * math.sin(a), DCY - (DR + 9) * math.cos(a)
        if label in ("E", "W"): x += -6 if label == "E" else 6
        d.text((x, y), label, font=font(15, True), anchor="mm", fill=(150, 165, 205))
    d.rounded_rectangle((PX0, PY0, PX1, PY1), radius=18, fill=PANEL)
    return img


def label_picture(text, size=12, rgb=(170, 184, 220), bold=False):
    """A label with a soft dark edge (readable over stars and lines), as RGBA."""
    f = font(size, bold)
    probe = ImageDraw.Draw(Image.new("L", (1, 1)))
    w = int(probe.textlength(text, font=f)) + 8; h = size + 8
    a = Image.new("L", (w, h), 0); ImageDraw.Draw(a).text((4, 3), text, font=f, fill=255)
    halo = a.filter(ImageFilter.MaxFilter(3)).point(lambda v: v * 3 // 5)
    img = Image.new("RGBA", (w, h), BG + (0,))
    img.putalpha(halo)
    top = Image.new("RGBA", (w, h), rgb + (0,)); top.putalpha(a)
    return Image.alpha_composite(img, top)


def moon_picture(frac, waxing, size=26):
    """The Moon with its phase (lit side on the right when waxing, as seen from the north), as RGBA."""
    k = 4; S = size * k
    lit = Image.new("L", (S, S), 0); d = ImageDraw.Draw(lit)
    d.ellipse((0, 0, S - 1, S - 1), fill=255)
    # the terminator: an ellipse of half-width |1 - 2 frac| across the middle
    tw = abs(1 - 2 * frac) * S / 2
    dark = Image.new("L", (S, S), 0); dd = ImageDraw.Draw(dark)
    if waxing: dd.rectangle((0, 0, S // 2, S), fill=255)
    else: dd.rectangle((S // 2, 0, S, S), fill=255)
    if frac < 0.5: dd.ellipse((S / 2 - tw, 0, S / 2 + tw, S - 1), fill=255)
    else: dd.ellipse((S / 2 - tw, 0, S / 2 + tw, S - 1), fill=0)
    from PIL import ImageChops
    lit = ImageChops.subtract(lit, dark)
    disc = Image.new("L", (S, S), 0); ImageDraw.Draw(disc).ellipse((0, 0, S - 1, S - 1), fill=255)
    rgb = Image.composite(Image.new("RGB", (S, S), (250, 246, 228)), Image.new("RGB", (S, S), (46, 50, 66)), lit)
    img = rgb.convert("RGBA"); img.putalpha(disc)
    return img.resize((size, size), Image.LANCZOS)


def planet_picture(name, size=11):
    k = 4; S = size * k
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
    rgb = PLANET_RGB[name]
    if name == "Saturn":
        d.ellipse((S * 0.18, S * 0.18, S * 0.82, S * 0.82), fill=rgb + (255,))
        d.arc((0, S * 0.34, S - 1, S * 0.66), 160, 380, fill=(255, 240, 200, 255), width=k * 2)
    else:
        d.ellipse((S * 0.1, S * 0.1, S * 0.9, S * 0.9), fill=rgb + (255,))
        if name == "Jupiter":
            for yy in (0.4, 0.58): d.line((S * 0.15, S * yy, S * 0.85, S * yy), fill=(196, 150, 110, 255), width=k)
    return img.resize((size, size), Image.LANCZOS)


class App:
    def __init__(self):
        self.conf = appkit.read_conf(CONF)
        self.clock = appkit.Clock()
        appkit.stop_splash()
        self.fx = Fx()
        self.base = base_picture()
        self.fx.blit(self.base, 0, 0)
        self.fx.fx.sfx_clip(DCX, DCY, DR - 0.5)
        self.touch = appkit.open_touch(DEVICE_CONF, "sky")
        self.presses = appkit.Presses(self.touch, self.clock)
        self.backlight = appkit.Backlight(DEVICE_CONF)
        self.card = None                     # what the card shows: ("con", abbr) / ("planet", name) / ("moon",)
        self.card_at = -1e9
        self.tour_i = -1
        self.drawn_at = None                 # the minute the sky was last drawn for
        self.hold_shown = -1
        self.lit_done = 0.0                  # how much of the lit star picture is drawn (0..1)
        self.redraw_sky(force=True)
        self.next_card()

    # -- settings

    def place(self):
        p = self.conf.get("PLACE", "auto")
        names = dict((n, (n, la, lo)) for n, la, lo in PLACES)
        if p in names: return names[p], False
        zone = None
        for path in (ZONE_LINK, "/etc/localtime"):
            try:
                z = os.readlink(path)
                if "zoneinfo/" in z: zone = z.split("zoneinfo/", 1)[1]; break
            except OSError: pass
        if not zone: zone = os.environ.get("TZ", "").lstrip(":") or None
        return names.get(ZONE_PLACE.get(zone, ""), names["New York"]), True

    def card_secs(self):
        return CARD_SECS.get(self.conf.get("CARD", "normal"), 25)

    def names_mode(self):
        m = self.conf.get("NAMES", "bright"); return m if m in NAMES_LABELS else "bright"

    # -- the sky

    def sky_time(self):
        """The time the sky is shown for: now when it's dark (the Sun 6 degrees down), else tonight (an
        hour after dusk). Second: whether that's now."""
        t = self.clock.wall()
        (name, lat, lon), _ = self.place()
        ra, dec, _ = astro.sun(t)
        if astro.altaz(ra, dec, astro.lst(t, lon), lat)[0] < -6: return t, True
        dusk = astro.sun_down_at(t, lat, lon)
        return ((dusk + 3600) if dusk else t), False

    def redraw_sky(self, force=False):
        """The whole sky again, for the time it's showing (once a minute: it turns a quarter of a
        degree a minute), with the card's star picture lit."""
        t, live = self.sky_time()
        minute = int(t // 60)
        if not force and minute == self.drawn_at: return
        self.drawn_at = minute
        (pname, lat, lon), auto = self.place()
        self.live, self.t_sky, self.where = live, t, (pname, lat, lon)
        sky = astro.Sky(t, lat, lon)
        fx = self.fx
        dome = self.base.crop((DCX - DR - 2, DCY - DR - 2, DCX + DR + 2, DCY + DR + 2))
        fx.blit(dome, DCX - DR - 2, DCY - DR - 2, to_screen=False)
        # the star pictures' lines, and where each is (for taps, the tour, the card's direction)
        self.figs = {}
        for abbr, polys in skydata.LINES.items():
            segs, pts = [], []
            for pl in polys:
                prev = None
                for ra, dec in pl:
                    alt, az = sky.altaz(ra, dec)
                    p = project(alt, az)
                    if p: pts.append((p, alt, az))
                    if p and prev: segs.append((prev, p))
                    prev = p
            self.figs[abbr] = (segs, pts)
            lit = self.card == ("con", abbr)
            if not lit and abbr in stories.STORIES:             # (only the pictures with stories: the rest is clutter)
                for a, b in segs: fx.line(a, b, 1.2, LINE_DIM, 0.75)
        # the stars
        fx.fx.sfx_stars_clear()
        S = skydata.STARS
        named = []
        for i in range(0, len(S), 4):
            ra, dec, mag, bv = S[i] / 100, S[i + 1] / 100, S[i + 2] / 100, S[i + 3] / 100
            alt, az = sky.altaz(ra, dec)
            if alt < -1: continue
            p = project(alt, az)
            r = max(0.35, 3.0 - 0.55 * (mag + 0.5))               # (Sirius ~3.5 px, a 5th-magnitude star a dim dot)
            amp = 0.08 + 0.3 * max(0.0, 1 - alt / 35)             # (twinkling: more near the horizon)
            rgb = star_rgb(bv)
            fx.fx.sfx_star(p[0], p[1], r, (rgb[0] << 16) | (rgb[1] << 8) | rgb[2], amp)
            nm = skydata.NAMES.get(i // 4)
            if nm and alt > 5 and mag < (1.3 if self.names_mode() == "bright" else 2.1): named.append((p, nm, mag))
        # the lit star picture (drawn over everything, dot to dot when it's new)
        self.draw_lit(self.lit_done)
        # names: the bright stars', then the star pictures' (in capitals, as on a star chart), each only
        # where it doesn't cover one already placed
        placed = []
        def put(lab, x, y):
            box = (x, y, x + lab.width - 6, y + lab.height - 6)
            if any(box[0] < q[2] and q[0] < box[2] and box[1] < q[3] and q[1] < box[3] for q in placed): return
            if math.hypot((box[0] + box[2]) / 2 - DCX, (box[1] + box[3]) / 2 - DCY) > DR - 12: return
            placed.append(box); fx.blend(lab, x, y)
        # the Moon, the planets (and the Sun, when it's up)
        self.bodies = []
        for name in astro.NAKED_EYE + ("Moon",):                 # (the planets' and the Moon's dots: no label over them)
            ra, dec, _ = astro.moon(t) if name == "Moon" else astro.planet(name, t)
            alt, az = sky.altaz(ra, dec)
            if alt > -2:
                p = project(alt, az); r = 13 if name == "Moon" else 6
                placed.append((p[0] - r, p[1] - r, p[0] + r, p[1] + r))
        ra, dec, _ = astro.moon(t); alt, az = sky.altaz(ra, dec)
        frac, waxing, _ = astro.moon_phase(t)
        if alt > -2:
            p = project(alt, az); m = moon_picture(frac, waxing)
            fx.blend(m, p[0] - m.width / 2, p[1] - m.height / 2)
            put(label_picture("Moon", 12, (235, 232, 215), True), p[0] + 14, p[1] - 8)
            self.bodies.append((("moon",), p, alt, az))
        for name in astro.NAKED_EYE:
            ra, dec, _ = astro.planet(name, t); alt, az = sky.altaz(ra, dec)
            if alt < 0: continue
            p = project(alt, az); pic = planet_picture(name)
            fx.blend(pic, p[0] - pic.width / 2, p[1] - pic.height / 2)
            lab = label_picture(name, 12, PLANET_RGB[name], True)
            for dx, dy in ((8, -8), (8, 2), (-lab.width - 2, -8), (-lab.width - 2, 2)):   # (beside it, wherever there's room)
                n0 = len(placed); put(lab, p[0] + dx, p[1] + dy)
                if len(placed) > n0: break
            self.bodies.append((("planet", name), p, alt, az))
        if self.names_mode() != "off":
            for p, nm, mag in named:
                put(label_picture(nm, 11, (200, 205, 225) if mag < 1 else (150, 160, 190)), p[0] + 4, p[1] - 3)
            for abbr, (name, ra, dec) in skydata.CONS.items():
                alt, az = sky.altaz(ra, dec)
                if alt < 8 or abbr not in stories.STORIES or self.card == ("con", abbr): continue
                p = project(alt, az); lab = label_picture(name.upper(), 10, (100, 120, 170))
                put(lab, p[0] - lab.width / 2, p[1] - lab.height / 2)
        self.sky = sky
        fx.fx.sfx_show_sky(DCX - DR - 2, DCY - DR - 2, 2 * DR + 4, 2 * DR + 4, self.clock.now())
        self.paint_card()

    def draw_lit(self, upto, to_screen=False, frm=0.0):
        """The card's star picture's lines, from frm to upto of the way through them (0..1), in gold."""
        if not self.card or self.card[0] != "con" or self.card[1] not in getattr(self, "figs", {}): return
        segs = self.figs[self.card[1]][0]
        n = len(segs)
        if not n: return
        for k, (a, b) in enumerate(segs):
            s0, s1 = k / n, (k + 1) / n                       # (this line's share of the drawing)
            lo, hi = max(frm, s0), min(upto, s1)
            if hi <= lo: continue
            u0, u1 = (lo - s0) * n, (hi - s0) * n
            pa = (a[0] + (b[0] - a[0]) * u0, a[1] + (b[1] - a[1]) * u0)
            pb = (a[0] + (b[0] - a[0]) * u1, a[1] + (b[1] - a[1]) * u1)
            self.fx.line(pa, pb, 2.4, LINE_ON, 0.95, to_screen)

    # -- the card

    def candidates(self):
        """What the tour goes round: the star pictures with stories that are well up, the Moon and the
        planets that are up, in an order that mixes them."""
        cons = []
        for abbr in stories.STORIES:
            name, ra, dec = skydata.CONS.get(abbr, (None, 0, 0))
            alt, az = self.sky.altaz(ra, dec)
            if alt > 22: cons.append(abbr)                       # (in STORIES' order: the best known first)
        cons = [("con", a) for a in cons]
        others = [b[0] for b in self.bodies if b[2] > 4]
        out = []
        while cons or others:
            out += cons[:2]; cons = cons[2:]
            if others: out.append(others.pop(0))
        return out or [("moon",)]

    def next_card(self, pick=None):
        if pick is None:
            c = self.candidates()
            self.tour_i = (self.tour_i + 1) % len(c)
            pick = c[self.tour_i]
        old = self.card
        self.card, self.card_at, self.lit_done = pick, self.clock.now(), 0.0
        if old != pick and (old and old[0] == "con" or pick[0] == "con"):
            self.redraw_sky(force=True)                      # (the old picture back to plain, the new one from nothing)
        else:
            self.paint_card()

    def direction(self):
        """(alt, az) of what the card shows."""
        c = self.card
        if c[0] == "con":
            _, ra, dec = skydata.CONS[c[1]]; return self.sky.altaz(ra, dec)
        for b in self.bodies:
            if b[0] == c: return b[2], b[3]
        return None

    def paint_card(self):
        c = self.card
        if c is None: return
        img = self.base.crop((PX0, PY0, PX1, PY1)); d = ImageDraw.Draw(img)
        ox, oy = PX0, PY0
        x = TX - ox
        # the time and the place, at the top
        lt = time.localtime(self.clock.wall())
        d.text((x, 30 - oy), "%d:%02d %s" % (lt.tm_hour % 12 or 12, lt.tm_min, "PM" if lt.tm_hour >= 12 else "AM"), font=font(30, True), fill=TEXT)
        st = time.localtime(self.t_sky)
        when = "Right now" if self.live else "Tonight at %d:%02d %s" % (st.tm_hour % 12 or 12, st.tm_min, "PM" if st.tm_hour >= 12 else "AM")
        d.text((x, 70 - oy), "%s  ·  %s" % (when, self.where[0]), font=font(13), fill=FAINT)
        y = 112 - oy
        if not self.live:
            for line in wrap(d, stories.SUN_UP, font(13), TW)[:3]:
                d.text((x, y), line, font=font(13), fill=(150, 170, 210)); y += 17
            y += 8
        if c[0] == "con":
            title, story, find = stories.STORIES[c[1]]
            kicker, name = "STAR PICTURE", title
            sub = skydata.CONS[c[1]][0] if skydata.CONS[c[1]][0] not in title else None
        elif c[0] == "planet":
            kicker, name, sub, story, find = "PLANET", c[1], None, stories.PLANETS[c[1]], None
        else:
            f, wax, age = astro.moon_phase(self.t_sky)
            kicker, name, sub, story, find = "THE MOON", astro.phase_name(f, wax), "%d%% lit, %d days old" % (round(f * 100), round(age)), stories.MOON, None
        d.text((x, y), kicker, font=font(13, True), fill=GOLD); y += 20
        d.text((x, y), name, font=font(24 if d.textlength(name, font=font(24, True)) <= TW else 19, True), fill=TEXT); y += 32
        if sub: d.text((x, y), sub, font=font(13), fill=FAINT); y += 20
        y += 4
        for line in wrap(d, story, font(15), TW)[:8]:
            d.text((x, y), line, font=font(15), fill=DIM); y += 21
        bottom = PY1 - oy - 14
        da = self.direction()
        look = None
        if da: look = "Look %s, %s." % (astro.height_words(da[0]), "in the " + astro.compass(da[1]) if da[0] < 75 else "overhead")
        lines = []
        if find: lines += [(l, (200, 220, 255)) for l in wrap(d, find, font(14), TW)[:3]]
        if look: lines += [(look, GOLD)]
        yy = bottom - 19 * len(lines)
        if yy > y + 6:
            for l, col in lines:
                d.text((x, yy), l, font=font(14, True) if col == GOLD else font(14), fill=col); yy += 19
        self.fx.blit(img, PX0, PY0)

    # -- touch

    def settings(self):
        self.fx.fx.sfx_stars_clear()
        def show(img): self.fx.blit(img, 0, 0)
        order = ["auto"] + [p[0] for p in PLACES]
        def place_label():
            (n, _, _), auto = self.place(); return "Place: %s%s" % (n, " (auto)" if auto else "")
        def place_tap():
            cur = self.conf.get("PLACE", "auto"); cur = cur if cur in order else "auto"
            v = order[(order.index(cur) + 1) % len(order)]; self.conf["PLACE"] = v; appkit.write_conf_value(CONF, "PLACE", v)
        def names_tap():
            o = list(NAMES_LABELS); v = o[(o.index(self.names_mode()) + 1) % len(o)]; self.conf["NAMES"] = v; appkit.write_conf_value(CONF, "NAMES", v)
        def card_tap():
            o = list(CARD_SECS); cur = self.conf.get("CARD", "normal"); cur = cur if cur in o else "normal"
            v = o[(o.index(cur) + 1) % len(o)]; self.conf["CARD"] = v; appkit.write_conf_value(CONF, "CARD", v)
        options = [("place", place_label, place_tap),
                   ("names", lambda: "Star names: %s" % NAMES_LABELS[self.names_mode()], names_tap),
                   ("card", lambda: "Each card: %s" % CARD_LABELS.get(self.conf.get("CARD", "normal"), "Normal (25 s)"), card_tap)]
        appkit.settings_loop(show, self.touch, self.clock, options, PICKER, DEVICE, GOLD, GOLD_TEXT)
        self.fx.blit(self.base, 0, 0)
        self.tour_i = -1
        self.redraw_sky(force=True)

    def draw_hold(self, k):
        fill = int(round((HOLD_BAR[2] - HOLD_BAR[0]) * k)) if k > 0 else -1
        if fill == self.hold_shown: return
        self.hold_shown = fill
        self.fx.blit(appkit.hold_bar(self.base, HOLD_BAR, k), HOLD_BAR[0], HOLD_BAR[1])

    # -- running

    def run(self):
        frame = 1.0 / FPS
        last_min = None
        while True:
            t0 = self.clock.now()
            if SIM and self.clock.t >= SIM: break
            for ev in self.presses.poll():
                if ev[0] == "hold": self.draw_hold(0); self.settings()
            self.draw_hold(self.presses.hold_frac())
            # the lit picture, drawing in
            k = min(1.0, (self.clock.now() - self.card_at) / DRAW_IN)
            if k > self.lit_done:
                self.draw_lit(k, to_screen=True, frm=self.lit_done); self.lit_done = k
            if self.clock.now() - self.card_at >= self.card_secs(): self.next_card()
            self.redraw_sky()
            m = int(self.clock.wall() // 60)
            if m != last_min: last_min = m; self.paint_card()        # (the time on the card)
            self.fx.fx.sfx_twinkle(self.clock.now())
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
