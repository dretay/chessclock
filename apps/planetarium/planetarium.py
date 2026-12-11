"""Planetarium: the solar system, going round. The left of the screen is the Sun and its planets seen from
a little above, each where it really is today and moving on (sped up: a year every 20 seconds), Pluto, the
asteroid belt between Mars and Jupiter, and comet Encke, its tail growing as it swings in past the Sun. The
right is a card. It goes round the Sun, the planets, Pluto and the comets one at a time: first that one's
orbit is lit up in the solar system, then the left shows it close up, with its moons going round it (in
front, and behind) and the Earth beside it to scale. It's hands off: taps do nothing.

Press and hold two seconds for Settings (how fast the planets go round, how long each card stays; Device
settings, Apps).

The pictures (art/) are made on a desktop by tools/make_art.py.

On a desktop (tools/snap.py):
  PLANET_FB      the screen: /dev/fb0, or a plain file (800x480 XRGB)
  PLANET_LIB     fx/libplanetfx.so (.dylib on a Mac)
  and appkit's APP_FONTS, APP_SIM, APP_NOW
"""
import gzip, json, math, os, random, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import appkit                                                   # noqa: E402
from appkit import W, H, SIM, font, wrap                        # noqa: E402
SYSTEM, DATA, PICKER, DEVICE = appkit.paths(HERE)

from PIL import Image, ImageDraw, ImageFilter                    # noqa: E402
import orbits                                                    # noqa: E402
from bodies import TOUR                                          # noqa: E402

CONF = os.path.join(DATA, "planetarium.conf")
DEVICE_CONF = os.path.join(os.path.dirname(os.path.abspath(DATA)), "device.conf")
ART = os.path.join(HERE, "art")

FPS = 15
LW = 476                                         # the left: the solar system
CX, CY, TILT = 238, 244, 0.70                    # the Sun; the orbits seen from above at a slant (their height / width)
R_IN, R_OUT, AU_IN, AU_OUT = 24, 212, 0.25, 50.0  # distances squeezed: 0.25 AU at 24 px out, 50 AU at 212 (a logarithm)
PX0, PY0, PX1, PY1 = 482, 14, 786, 466           # the card
TX, TW = PX0 + 20, PX1 - PX0 - 40
HOLD_BAR = (TX, 82, TX + 160, 85)
PLANETS = ("Mercury", "Venus", "Earth", "Mars", "Jupiter", "Saturn", "Uranus", "Neptune", "Pluto")
ANGLES = 12                                       # (the little planets' pictures: lit from 12 directions)
ASTEROIDS = 44

BG = (4, 6, 16)
PANEL = (16, 20, 38)
TEXT, DIM, FAINT = (240, 242, 250), (196, 202, 222), (120, 130, 160)
GOLD, GOLD_TEXT = (255, 206, 84), (24, 20, 10)
ORBIT = (58, 74, 120)

SPEEDS = {"slow": 60, "normal": 20, "fast": 8}   # seconds for an Earth year
SPEED_LABELS = {"slow": "Slow (a year a minute)", "normal": "Normal (a year in 20 s)", "fast": "Fast (a year in 8 s)"}
CARD_SECS = {"short": 22, "normal": 32, "long": 48}
CARD_LABELS = {"short": "Short (22 s)", "normal": "Normal (32 s)", "long": "Long (48 s)"}

# sprite numbers (fx/kidfx.c's): the little planets, the comet's head, names, the close-up's moons and their names
SPR_PLANET, SPR_COMET, SPR_LABEL, SPR_GOLD, SPR_MOON = 0, 108, 110, 120, 130


def rgb32(c): return (int(c[0]) << 16) | (int(c[1]) << 8) | int(c[2])


def to_screen(x, y):
    """A place round the Sun (AU, ecliptic) on the screen: the distance squeezed (a logarithm, so Mercury and
    Pluto both fit), the direction kept, the plane seen at a slant."""
    rho = math.hypot(x, y); th = math.atan2(y, x)
    R = R_IN + (R_OUT - R_IN) * math.log(max(rho, AU_IN) / AU_IN) / math.log(AU_OUT / AU_IN)
    return CX + R * math.cos(th), CY - R * math.sin(th) * TILT


class Art:
    """The pictures tools/make_art.py made: art/index.json, and the files (loaded when first wanted)."""
    def __init__(self):
        self.index = json.load(open(os.path.join(ART, "index.json")))
        self.files = {}

    def get(self, name):
        f, off, w, h = self.index[name]
        if f not in self.files:
            if f != "mini.rgba.gz": self.files = {k: v for k, v in self.files.items() if k == "mini.rgba.gz"}   # (one close-up at a time)
            self.files[f] = gzip.open(os.path.join(ART, f)).read()
        return Image.frombytes("RGBA", (w, h), self.files[f][off:off + w * h * 4])


def label_picture(text, size=12, rgb=(170, 184, 220), bold=False):
    """A name with a soft dark edge (readable over stars and orbits), as RGBA."""
    f = font(size, bold)
    probe = ImageDraw.Draw(Image.new("L", (1, 1)))
    w = int(probe.textlength(text, font=f)) + 8; h = size + 8
    a = Image.new("L", (w, h), 0); ImageDraw.Draw(a).text((4, 3), text, font=f, fill=255)
    halo = a.filter(ImageFilter.MaxFilter(3)).point(lambda v: v * 3 // 4)
    img = Image.new("RGBA", (w, h), BG + (0,)); img.putalpha(halo)
    top = Image.new("RGBA", (w, h), tuple(rgb) + (0,)); top.putalpha(a)
    return Image.alpha_composite(img, top)


def starfield(seed=3):
    """The left's black sky: faint stars, a few bright ones, a hint of the Milky Way across it."""
    rng = random.Random(seed)
    img = Image.new("RGB", (LW, H), BG)
    band = Image.new("L", (LW // 4, H // 4), 0); bd = ImageDraw.Draw(band)       # (blurred small, then enlarged: quick on the board)
    bd.polygon([(0, 330 // 4), (LW // 4, 70 // 4), (LW // 4, 170 // 4), (0, 440 // 4)], fill=26)
    band = band.filter(ImageFilter.GaussianBlur(10)).resize((LW, H), Image.BILINEAR)
    img.paste((70, 80, 120), (0, 0), band)
    d = ImageDraw.Draw(img)
    for _ in range(420):
        x, y = rng.uniform(0, LW), rng.uniform(0, H); b = rng.random() ** 3
        c = int(60 + 190 * b); tint = rng.choice(((0, 0, 0), (-20, -10, 10), (10, 0, -20)))
        col = tuple(max(0, min(255, c + t)) for t in tint)
        if b > 0.7: d.ellipse((x - 1, y - 1, x + 1, y + 1), fill=col)
        else: d.point((x, y), fill=col)
    return img


def draw_path(img, pts, rgb, width, alpha=255, dash=None):
    """An orbit (screen points) drawn smooth: on a twice-size layer over its box, shrunk."""
    xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
    x0, y0 = max(0, int(min(xs)) - 4), max(0, int(min(ys)) - 4)
    x1, y1 = min(img.width, int(max(xs)) + 5), min(img.height, int(max(ys)) + 5)
    if x1 <= x0 or y1 <= y0: return
    k = 2
    layer = Image.new("L", ((x1 - x0) * k, (y1 - y0) * k), 0); d = ImageDraw.Draw(layer)
    q = [((x - x0) * k, (y - y0) * k) for x, y in pts]
    if dash:
        for i in range(0, len(q) - 1, dash * 2): d.line(q[i:i + dash + 1], fill=alpha, width=int(width * k))
    else: d.line(q, fill=alpha, width=int(width * k), joint="curve")
    layer = layer.resize((x1 - x0, y1 - y0), Image.LANCZOS)
    img.paste(rgb, (x0, y0), layer)


class App:
    def __init__(self):
        self.conf = appkit.read_conf(CONF)
        self.clock = appkit.Clock()
        self.rng = random.Random(int(os.environ["APP_SEED"])) if os.environ.get("APP_SEED") else random.Random()
        appkit.stop_splash()
        self.fx = appkit.KFx(HERE, "planetfx", "PLANET")
        self.touch = appkit.open_touch(DEVICE_CONF, "planetarium")
        self.presses = appkit.Presses(self.touch, self.clock)
        self.backlight = appkit.Backlight(DEVICE_CONF)
        self.art = Art()
        self.stars = starfield()
        self.hold_shown = -1
        self.load_sprites()
        self.base_unix = self.clock.wall(); self.days = 0.0
        rr = random.Random(11)
        self.asteroids = [(rr.uniform(2.15, 3.3), rr.uniform(0, 2 * math.pi), rr.choice(((150, 140, 128), (120, 116, 110), (176, 160, 140)))) for _ in range(ASTEROIDS)]
        self.overview_base = self.make_overview_base()
        self.card_i = -1; self.card_img = None; self.footer = None
        self.next_card()

    # -- settings

    def year_secs(self):
        return SPEEDS.get(self.conf.get("SPEED", "normal"), 20)

    def card_secs(self):
        return CARD_SECS.get(self.conf.get("CARD", "normal"), 32)

    # -- the pictures

    def load_sprites(self):
        fx = self.fx
        for pi, name in enumerate(PLANETS):
            for k in range(ANGLES):
                fx.sprite(SPR_PLANET + pi * ANGLES + k, self.art.get("%s_%d" % (name.lower(), k)))
        self.planet_wh = [self.art.get("%s_0" % n.lower()).size for n in PLANETS]
        head = self.art.get("comet_head"); fx.sprite(SPR_COMET, head); self.head_wh = head.size
        self.label_wh = []
        for i, name in enumerate(PLANETS + ("Comet Encke",)):
            lab = label_picture(name, 11, (150, 164, 205)); fx.sprite(SPR_LABEL + i, lab)
            gold = label_picture(name, 13, GOLD, True); fx.sprite(SPR_GOLD + i, gold)
            self.label_wh.append((lab.size, gold.size))

    def T(self):
        return orbits.T_of(self.base_unix + self.days * 86400)

    def make_overview_base(self):
        """The solar system's background: the stars, every orbit (faint), the belt's dust, the Sun, the words."""
        img = self.stars.copy()
        T = orbits.T_of(self.base_unix)
        dust = Image.new("RGBA", (LW, H), (0, 0, 0, 0)); dd = ImageDraw.Draw(dust); rr = random.Random(5)
        for _ in range(700):
            a, th = rr.uniform(2.1, 3.35), rr.uniform(0, 2 * math.pi)
            x, y = to_screen(a * math.cos(th), a * math.sin(th)); v = rr.randint(70, 130)
            dd.point((x, y), fill=(v, v - 8, v - 16, rr.randint(90, 200)))
        img.paste(dust, (0, 0), dust)
        for name in PLANETS:
            pts = [to_screen(x, y) for x, y, _ in orbits.path(name, T, 360)]
            draw_path(img, pts, ORBIT, 1.0, 200)
        pts = [to_screen(x, y) for x, y, _ in orbits.path("Encke", T, 360)]
        draw_path(img, pts, (60, 100, 130), 1.0, 150, dash=4)
        sun = self.art.get("sun_small")
        img.paste(sun, (CX - sun.width // 2, CY - sun.height // 2), sun)
        d = ImageDraw.Draw(img)
        d.text((18, 14), "THE SOLAR SYSTEM", font=font(13, True), fill=GOLD)
        d.text((18, 32), "Seen from above, sped up", font=font(12), fill=FAINT)
        return img

    def overview_picture(self):
        """The background with this card's orbit lit (or the Sun ringed)."""
        img = self.overview_base.copy()
        b = self.body
        if b["orbit"]:
            pts = [to_screen(x, y) for x, y, _ in orbits.path(b["orbit"], self.T(), 360)]
            draw_path(img, pts, GOLD, 2.0, 230)
        return img

    def closeup_picture(self):
        """This card's close-up: its picture on the stars, its moons' paths, the Earth beside it to scale."""
        b = self.body
        img = self.stars.copy()
        pic = self.art.get(b["art"])
        if b["key"] == "comet": img.paste(pic, (3, 5), pic)
        else: img.paste(pic, (CX - pic.width // 2, CY - pic.height // 2), pic)
        for m in b["moons"]:
            rx = m[3]; ry = rx * b["k"]
            ring = [(CX + rx * math.cos(a), CY - ry * math.sin(a)) for a in [2 * math.pi * i / 180 for i in range(181)]]
            # (the path, faint; not drawn across the planet's face where it goes behind)
            seg = []
            for p in ring:
                if p[1] < CY and math.hypot(p[0] - CX, p[1] - CY) < b["R"]:
                    if len(seg) > 1: draw_path(img, seg, (90, 104, 150), 1.0, 120)
                    seg = []
                else: seg.append(p)
            if len(seg) > 1: draw_path(img, seg, (90, 104, 150), 1.0, 120)
        if b.get("scale"):
            name, x, y = b["scale"]; e = self.art.get(name)
            img.paste(e, (x - e.width // 2, y - e.height // 2), e)
            if e.width < 8:                                                # (a speck: a ring round it, to find it by)
                ImageDraw.Draw(img).ellipse((x - 7, y - 7, x + 7, y + 7), outline=(110, 124, 170))
                y += 5
            lab = label_picture("Earth, to scale", 11, (170, 184, 220))
            lx = min(LW - lab.width - 4, max(4, x - lab.width // 2))
            img.paste(lab, (lx, y + e.height // 2 + 2), lab)
        d = ImageDraw.Draw(img)
        d.text((18, 14), b["name"].upper(), font=font(13, True), fill=GOLD)
        d.text((18, 32), b["caption"], font=font(12), fill=FAINT)
        if b["moons"]: d.text((LW - 14, H - 24), "Moons drawn bigger, and closer in, than they are", font=font(11), fill=(96, 104, 136), anchor="ra")
        return img

    def show_left(self, img):
        """A new picture on the left: the whole screen drawn again (nothing of the last one's left anywhere)."""
        self.left = img
        full = Image.new("RGB", (W, H), BG); full.paste(img, (0, 0))
        if self.card_img is not None: full.paste(self.card_img, (PX0, PY0))
        self.fx.blit(full, 0, 0, to_screen=True); self.fx.forget()
        self.footer = None

    # -- the card

    def next_card(self):
        self.card_i = (self.card_i + 1) % len(TOUR)
        if self.card_i == 0: self.base_unix, self.days = self.clock.wall(), 0.0     # (back to today, each time round)
        self.body = TOUR[self.card_i]
        self.card_at = self.clock.now(); self.phase = "overview"
        self.show_left(self.overview_picture())
        self.paint_card()

    def start_closeup(self):
        self.phase = "close"
        b = self.body
        for j, m in enumerate(b["moons"]):
            self.fx.sprite(SPR_MOON + 2 * j, self.art.get("moon_" + m[0]))
            self.fx.sprite(SPR_MOON + 2 * j + 1, label_picture(m[1], 11, (176, 188, 222)))
        self.moon_wh = [(self.art.get("moon_" + m[0]).size, label_picture(m[1], 11).size) for m in b["moons"]]
        quickest = min([m[2] for m in b["moons"]] or [1])
        self.moon_secs = [6.0 * (m[2] / quickest) ** 0.55 for m in b["moons"]]   # (the quickest round in 6 s; the others slower, in turn)
        self.moon_start = [self.rng.uniform(0, 2 * math.pi) for _ in b["moons"]]
        self.close_at = self.clock.now()
        if b["key"] == "comet":
            self.bits = [(self.rng.random() < 0.45, self.rng.random(), self.rng.uniform(0.05, 0.11), self.rng.uniform(-1, 1)) for _ in range(46)]
        self.show_left(self.closeup_picture())

    def paint_card(self):
        b = self.body
        img = Image.new("RGB", (PX1 - PX0, PY1 - PY0), BG)
        d = ImageDraw.Draw(img)
        d.rounded_rectangle((0, 0, img.width - 1, img.height - 1), radius=18, fill=PANEL)
        x = TX - PX0
        lt = time.localtime(self.clock.wall())
        d.text((x - 2, 2), "%d:%02d %s" % (lt.tm_hour % 12 or 12, lt.tm_min, "PM" if lt.tm_hour >= 12 else "AM"), font=font(48, True), fill=TEXT)
        y = 80
        d.text((x, y), b["kicker"], font=font(13, True), fill=GOLD); y += 18
        d.text((x, y), b["name"], font=font(28, True), fill=TEXT); y += 36
        d.text((x, y), b["tagline"], font=font(14), fill=FAINT); y += 26
        for label, value in b["facts"]:
            d.text((x, y), label, font=font(13), fill=FAINT)
            d.text((x + TW, y), value, font=font(13, True), fill=TEXT, anchor="ra"); y += 21
        y += 6; d.line((x, y, x + TW, y), fill=(44, 52, 84), width=1); y += 10
        for line in wrap(d, b["story"], font(14), TW)[:7]:
            d.text((x, y), line, font=font(14), fill=DIM); y += 19
        # where the tour is: a dot each, this one gold
        n = len(TOUR); gap = TW / (n - 1); cy = img.height - 22
        for i in range(n):
            cx = x + i * gap
            d.ellipse((cx - 4, cy - 4, cx + 4, cy + 4), fill=GOLD if i == self.card_i else (60, 70, 104))
        self.card_img = img
        self.fx.blit(img, PX0, PY0)

    def draw_footer(self):
        """The overview's date (it's sped up: the month it's showing), redrawn when it changes."""
        lt = time.gmtime(self.base_unix + self.days * 86400)
        text = "%s %d  ·  a year every %d seconds" % (time.strftime("%B", lt), lt.tm_year, self.year_secs())
        if text == self.footer: return
        self.footer = text
        box = (0, H - 30, LW, H)
        img = self.left.crop(box); d = ImageDraw.Draw(img)
        d.text((18, 6), text, font=font(13), fill=(150, 160, 196))
        self.fx.blit(img, box[0], box[1])

    def draw_hold(self, k):
        fill = int(round((HOLD_BAR[2] - HOLD_BAR[0]) * k)) if k > 0 else -1
        if fill == self.hold_shown or self.card_img is None: return
        self.hold_shown = fill
        box = (HOLD_BAR[0] - PX0, HOLD_BAR[1] - PY0, HOLD_BAR[2] - PX0, HOLD_BAR[3] - PY0)
        self.fx.blit(appkit.hold_bar(self.card_img, box, k), HOLD_BAR[0], HOLD_BAR[1])

    # -- each frame

    def step(self, dt):
        now = self.clock.now()
        self.days += dt * 365.25 / self.year_secs()
        el = now - self.card_at
        if el >= self.card_secs(): self.next_card(); el = 0
        elif self.phase == "overview" and el >= max(9.0, self.card_secs() * 0.34): self.start_closeup()
        m = int(self.clock.wall() // 60)
        if m != getattr(self, "card_min", None): self.card_min = m; self.paint_card()
        if self.phase == "overview": self.draw_footer(); self.draw_overview(now)
        else: self.draw_closeup(now)

    def draw_overview(self, now):
        fx = self.fx; f = fx.f; f.kfx_clear()
        T = self.T()
        for a, ph, col in self.asteroids:                               # (the belt: each at its own pace, slower further out)
            ang = ph + 2 * math.pi * self.days / (365.25 * a ** 1.5)
            x, y = to_screen(a * math.cos(ang), a * math.sin(ang))
            f.kfx_group(); fx.dot(x, y, 1.1, col)
        f.kfx_group(); f.kfx_alpha(46); fx.dot(CX, CY, 17 + 1.6 * math.sin(now * 1.7), (255, 190, 90)); f.kfx_alpha(256)
        b = self.body
        if b["key"] == "sun":
            f.kfx_group(); f.kfx_alpha(int(150 + 90 * math.sin(now * 3))); fx.ring(CX, CY, 24 + 2 * math.sin(now * 3), 2, GOLD); f.kfx_alpha(256)
        where = []
        for pi, name in enumerate(PLANETS):
            x, y, _ = orbits.helio(name, T)
            where.append((to_screen(x, y), pi, name))
        for (sx, sy), pi, name in sorted(where, key=lambda w: w[0][1]):     # (back to front)
            k = int(round(math.atan2(CY - sy, CX - sx) / (2 * math.pi) * ANGLES)) % ANGLES   # (lit from the Sun's side)
            w, h = self.planet_wh[pi]
            f.kfx_group(); fx.spr(SPR_PLANET + pi * ANGLES + k, sx - w / 2, sy - h / 2)
            on = b["orbit"] == name
            if on:
                f.kfx_alpha(int(170 + 80 * math.sin(now * 4))); fx.ring(sx, sy, max(w, h) / 2 + 5, 1.6, GOLD); f.kfx_alpha(256)
            (lw, lh), (gw, gh) = self.label_wh[pi]
            f.kfx_group()
            if on: self.put_label(SPR_GOLD + pi, gw, gh, sx, sy, w / 2 + 4)
            else: self.put_label(SPR_LABEL + pi, lw, lh, sx, sy, w / 2 + 1)
        self.draw_comet_small(now, T)
        f.kfx_frame()

    def put_label(self, sid, lw, lh, x, y, gap):
        """A name beside what it names: on its right, or on its left where the right would run off the picture."""
        lx = x + gap if x + gap + lw <= LW - 2 else x - gap - lw
        self.fx.spr(sid, lx, y - lh / 2 - 1)

    def draw_comet_small(self, now, T):
        """Comet Encke: its head, and its tail (longer the nearer it is to the Sun) pointing away from the Sun."""
        fx = self.fx; f = fx.f
        x, y, _ = orbits.helio("Encke", T)
        r = math.hypot(x, y)
        hx, hy = to_screen(x, y)
        dx, dy = hx - CX, hy - CY; dl = math.hypot(dx, dy) or 1; dx, dy = dx / dl, dy / dl
        if r < 2.8:
            L = min(80.0, 30.0 / r ** 1.3)
            px, py = -dy, dx
            f.kfx_group()
            for k, (lk, wk, al) in enumerate(((1.0, 0.13, 18), (0.8, 0.09, 26), (0.55, 0.055, 40), (0.3, 0.03, 60))):
                tl, tw = L * lk, L * wk                                 # (layers, fainter as they go out: the tail fades away)
                pts = [(hx + px * 1.2, hy + py * 1.2), (hx + dx * tl * 0.5 + px * tw * 0.8, hy + dy * tl * 0.5 + py * tw * 0.8),
                       (hx + dx * tl + px * tw, hy + dy * tl + py * tw), (hx + dx * tl - px * tw, hy + dy * tl - py * tw),
                       (hx + dx * tl * 0.5 - px * tw * 0.8, hy + dy * tl * 0.5 - py * tw * 0.8), (hx - px * 1.2, hy - py * 1.2)]
                f.kfx_alpha(al); fx.poly(pts, (200, 226, 255))
            f.kfx_alpha(256)
        w, h = self.head_wh
        f.kfx_group(); fx.spr(SPR_COMET, hx - w / 2, hy - h / 2)
        (lw, lh), (gw, gh) = self.label_wh[len(PLANETS)]
        f.kfx_group()
        if self.body["orbit"] == "Encke":
            f.kfx_alpha(int(170 + 80 * math.sin(now * 4))); fx.ring(hx, hy, 8, 1.6, GOLD); f.kfx_alpha(256)
            self.put_label(SPR_GOLD + len(PLANETS), gw, gh, hx, hy, 10)
        else: self.put_label(SPR_LABEL + len(PLANETS), lw, lh, hx, hy, 5)

    def draw_closeup(self, now):
        fx = self.fx; f = fx.f; f.kfx_clear()
        b = self.body; t = now - self.close_at
        if b["key"] == "sun": self.draw_prominences(t)
        if b["key"] == "comet": self.draw_comet_bits(t)
        if b.get("iss"):
            a = t * 2 * math.pi / 4.5; rx = b["R"] * 1.13; x, y = CX + rx * math.cos(a), CY - rx * b["k"] * 1.6 * math.sin(a)
            if not (math.sin(a) > 0 and math.hypot(x - CX, y - CY) < b["R"]):
                f.kfx_group(); f.kfx_alpha(90); fx.dot(x, y, 4, (220, 236, 255)); f.kfx_alpha(256); fx.dot(x, y, 1.6, (255, 255, 255))
        order = []
        for j, m in enumerate(b["moons"]):
            a = self.moon_start[j] + (-1 if m[4] else 1) * 2 * math.pi * t / self.moon_secs[j]
            rx = m[3]; x, y = CX + rx * math.cos(a), CY - rx * b["k"] * math.sin(a)
            behind = math.sin(a) > 0
            if behind and math.hypot(x - CX, y - CY) < b["R"] + self.moon_wh[j][0][0] / 2 - 2: continue   # (behind the planet: hidden)
            order.append((y, j, x))
        for y, j, x in sorted(order):
            (mw, mh), (lw, lh) = self.moon_wh[j]
            f.kfx_group(); fx.spr(SPR_MOON + 2 * j, x - mw / 2, y - mh / 2)
            f.kfx_group(); fx.spr(SPR_MOON + 2 * j + 1, min(LW - lw - 2, max(2, x - lw / 2)), y + mh / 2 + 1)
        f.kfx_frame()

    def draw_prominences(self, t):
        """Loops of glowing gas rising off the Sun's edge, and sinking back."""
        fx = self.fx; f = fx.f; R = self.body["R"] - 3
        for i, base in enumerate((2.5, 0.55, 4.3, 5.6)):
            h = 14 + 10 * (0.5 + 0.5 * math.sin(t * 0.5 + i * 1.9)); span = 0.07 + 0.015 * (i % 3)
            f.kfx_group()
            for layer, (rad, col, al) in enumerate(((4.2, (255, 96, 40), 70), (2.2, (255, 170, 90), 150))):
                f.kfx_alpha(al)
                for k in range(15):
                    u = k / 14; ang = base - span + 2 * span * u; rr = R + h * math.sin(math.pi * u)
                    fx.dot(CX + rr * math.cos(ang), CY - rr * math.sin(ang), rad, col)
            f.kfx_alpha(256)

    def draw_comet_bits(self, t):
        """Gas and dust streaming off the comet down its tails."""
        fx = self.fx; f = fx.f
        nx, ny = 3 + 112, 5 + 330
        th = math.radians(-30)
        for ion, ph, speed, off in self.bits:
            u = (ph + t * speed) % 1.0; s = 14 + u * 250
            if ion:
                x = nx + s * math.cos(th) - off * (3 + 0.045 * s) * math.sin(th); y = ny + s * math.sin(th) + off * (3 + 0.045 * s) * math.cos(th)
                col = (170, 210, 255)
            else:
                ang = th + 0.32 + 0.0011 * s + off * (0.09 + 0.0011 * s) * 0.8
                x, y = nx + s * math.cos(ang), ny + s * math.sin(ang); col = (255, 236, 200)
            if x > LW - 4 or y < 4: continue
            f.kfx_group(); f.kfx_alpha(int(220 * (1 - u))); fx.dot(x, y, 1.4, col)
        f.kfx_alpha(256)

    # -- touch

    def settings(self):
        def speed_tap():
            o = list(SPEEDS); cur = self.conf.get("SPEED", "normal"); cur = cur if cur in o else "normal"
            v = o[(o.index(cur) + 1) % len(o)]; self.conf["SPEED"] = v; appkit.write_conf_value(CONF, "SPEED", v)
        def card_tap():
            o = list(CARD_SECS); cur = self.conf.get("CARD", "normal"); cur = cur if cur in o else "normal"
            v = o[(o.index(cur) + 1) % len(o)]; self.conf["CARD"] = v; appkit.write_conf_value(CONF, "CARD", v)
        appkit.settings_loop(self.fx.page, self.touch, self.clock,
                             [("speed", lambda: "Planets go round: %s" % SPEED_LABELS.get(self.conf.get("SPEED", "normal"), SPEED_LABELS["normal"]), speed_tap),
                              ("card", lambda: "Each card: %s" % CARD_LABELS.get(self.conf.get("CARD", "normal"), CARD_LABELS["normal"]), card_tap)],
                             PICKER, DEVICE, GOLD, GOLD_TEXT)
        self.fx.blit(Image.new("RGB", (W, H), BG), 0, 0, to_screen=True)
        self.show_left(self.left); self.paint_card(); self.hold_shown = -1
        self.fx.blit(self.card_img, PX0, PY0, to_screen=True)

    def run(self):
        self.fx.blit(Image.new("RGB", (W - LW, H), BG), LW, 0, to_screen=True)
        self.fx.blit(self.card_img, PX0, PY0, to_screen=True)
        appkit.hands_off_loop(self.clock, self.presses, self.backlight, FPS, self.step, self.settings, self.draw_hold)


def main():
    import signal
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(0))
    App().run()


if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: sys.exit(0)
