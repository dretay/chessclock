"""Earth from space: the Earth as a globe, turning slowly in space, with day and night on it as they are
right now (the night side's cities lit up), a pin where home is, and the International Space Station
where it really is, with the way it's going (when there's internet: its position comes from
api.wheretheiss.at every 15 seconds, and is worked out from its orbit in between). Beside it: where the
Sun is overhead, the time round the world, the Moon, the Space Station, a fact.

It's hands off: taps do nothing. Press and hold two seconds for Settings (the globe turning or still
over home, the place, the Space Station, facts; Device settings, Apps).

The maps (earth_day.rgb.gz, earth_night.rgb.gz, countries.idx.gz, earthdata.py) are made by
tools/make_earthdata.py from Natural Earth (public domain).

On a desktop (tools/snap.py):
  EARTH_FB      the screen: /dev/fb0, or a plain file (800x480 XRGB)
  EARTH_LIB     fx/libearthfx.so (.dylib on a Mac)
  EARTH_ISS=lat,lon,up   (with APP_SIM: no internet) pretend the Space Station is there, going north (up 1) or south (0)
  and appkit's APP_FONTS, APP_SIM, APP_NOW
"""
import ctypes, gzip, json, math, os, random, sys, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import appkit                                                   # noqa: E402
from appkit import W, H, SIM, font, wrap                        # noqa: E402
import earthdata                                                 # noqa: E402
SYSTEM, DATA, PICKER, DEVICE = appkit.paths(HERE)

from PIL import Image, ImageDraw, ImageFilter                    # noqa: E402

CONF = os.path.join(DATA, "earth.conf")
DEVICE_CONF = os.path.join(os.path.dirname(os.path.abspath(DATA)), "device.conf")
ZONE_LINK = os.path.join(os.path.dirname(os.path.abspath(DATA)), "system", "localtime")

FPS = 15
GCX, GCY, GR = 236, 246, 200                     # the globe
PX = 476                                          # the panel's left
TURN_SECS = 240                                   # (one turn of the globe, when it's turning)
GLOBE_EVERY = 3                                   # (the globe drawn every 3rd frame: 5 a second; it moves about a pixel each time)
MW, MH = 1024, 512
ISS_URL = "https://api.wheretheiss.at/v1/satellites/25544"
ISS_EVERY = 15
INC = math.radians(51.64)                         # the Space Station's orbit: its tilt, its period
PERIOD = 5554.0
EARTH_TURN = 86164.1
BLUE, BLUE_TEXT = (90, 160, 240), (6, 16, 30)
HOLD_BAR = (PX + 10, 40, PX + 130, 43)
FACT_SECS = 40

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
# the world's clocks: (name, latitude, longitude, zone, its offset from UTC if it has no summer time: for a board
# whose time zone files don't include it)
WORLD = [("London", 51.51, -0.13, "Europe/London", None), ("New York", 40.71, -74.01, "America/New_York", None),
         ("Rio de Janeiro", -22.91, -43.17, "America/Sao_Paulo", -3), ("Nairobi", -1.29, 36.82, "Africa/Nairobi", 3),
         ("Tokyo", 35.68, 139.69, "Asia/Tokyo", 9), ("Sydney", -33.87, 151.21, "Australia/Sydney", None),
         ("Los Angeles", 34.05, -118.24, "America/Los_Angeles", None)]
FACTS = [
    "The Earth turns once a day. Where you are, that's faster than a jet plane: over 1,000 km an hour.",
    "The Space Station goes round the Earth every 90 minutes, so the astronauts see 16 sunrises a day.",
    "Seen from space, the lights of cities show where people live. The dark parts are deserts, forests, mountains and ice.",
    "About seven tenths of the Earth is covered by sea.",
    "When it's day on one side of the Earth, it's night on the other.",
    "The line between day and night is called the terminator. Right on it, the Sun is rising or setting.",
    "The Earth leans over a little as it goes round the Sun. That's why we have summer and winter.",
    "The Space Station is as big as a football field, and you can see it from the ground at dusk, like a moving star.",
    "Light from the Sun takes about 8 minutes to reach the Earth.",
    "The Moon goes round the Earth about once a month, and always shows us the same side.",
]


def clamp(v, a, b): return a if v < a else b if v > b else v


def sun_overhead(wall):
    """Where the Sun is overhead (latitude, longitude, degrees) at Unix time wall."""
    d = wall / 86400.0 - 10957.5                                    # days since 2000-01-01 12:00 UTC
    g = math.radians((357.529 + 0.98560028 * d) % 360)
    q = (280.459 + 0.98564736 * d) % 360
    L = math.radians((q + 1.915 * math.sin(g) + 0.020 * math.sin(2 * g)) % 360)
    e = math.radians(23.439 - 0.00000036 * d)
    dec = math.asin(math.sin(e) * math.sin(L))
    ra = math.degrees(math.atan2(math.cos(e) * math.sin(L), math.cos(L))) % 360
    gmst = (280.46061837 + 360.98564736629 * d) % 360
    lon = (ra - gmst + 540) % 360 - 180
    return math.degrees(dec), lon


def sun_height(lat, lon, slat, slon):
    a, b = math.radians(lat), math.radians(slat)
    return math.sin(a) * math.sin(b) + math.cos(a) * math.cos(b) * math.cos(math.radians(lon - slon))


def moon_phase(wall):
    age = ((wall - 947182440) / 86400.0) % 29.530588
    frac = (1 - math.cos(age / 29.530588 * 2 * math.pi)) / 2
    names = [(1.0, "New Moon"), (6.4, "a crescent Moon, growing"), (8.4, "a half Moon, growing"), (13.8, "a gibbous Moon, growing"),
             (15.8, "a full Moon"), (21.1, "a gibbous Moon, shrinking"), (23.1, "a half Moon, shrinking"), (28.5, "a crescent Moon, shrinking"), (30, "New Moon")]
    return next(n for a, n in names if age < a), frac


def ocean(lat, lon):
    if lat > 66: return "the Arctic Ocean"
    if lat < -58: return "the Southern Ocean"
    if 30 < lat < 46 and -6 < lon < 36: return "the Mediterranean Sea"
    if 8 < lat < 31 and -98 < lon < -60: return "the Caribbean Sea" if lat < 22 else "the Gulf of Mexico"
    if 20 <= lon <= 120 and lat < 30: return "the Indian Ocean"
    if -70 <= lon < 20: return "the Atlantic Ocean"
    if -100 < lon < -70 and lat > 8: return "the Atlantic Ocean"
    return "the Pacific Ocean"


class ISS:
    """The Space Station: the last fixes from the internet, and its orbit worked out from them."""

    def __init__(self, enabled):
        self.fixes = []; self.alt, self.speed = 420.0, 27600.0; self.ok = False; self.tried = False
        self.lock = threading.Lock()
        if SIM:
            f = os.environ.get("EARTH_ISS")
            if f:
                la, lo, up = [float(v) for v in f.split(",")]
                t = float(os.environ.get("APP_NOW") or time.time())
                self.fixes = [(t - 10, la - (0.6 if up else -0.6), lo - 0.6), (t, la, lo)]; self.ok = True
            return
        if enabled: threading.Thread(target=self.loop, daemon=True).start()

    def loop(self):
        import urllib.request
        while True:
            try:
                with urllib.request.urlopen(ISS_URL, timeout=10) as r: j = json.loads(r.read())
                with self.lock:
                    self.fixes = (self.fixes + [(float(j["timestamp"]), float(j["latitude"]), float(j["longitude"]))])[-2:]
                    self.alt, self.speed = float(j.get("altitude", 420)), float(j.get("velocity", 27600))
                    self.ok = len(self.fixes) == 2
            except Exception:
                with self.lock:
                    if self.fixes and time.time() - self.fixes[-1][0] > 600: self.ok = False
            with self.lock: n = len(self.fixes)
            self.tried = n != 1                                         # (one fix: its way still unknown; another in 3 s)
            time.sleep(3 if n == 1 else ISS_EVERY)

    def where(self, wall, ahead=0.0):
        """(lat, lon) at wall + ahead seconds, from the last fix and its orbit; None if not known."""
        with self.lock:
            if not self.ok or len(self.fixes) < 2: return None
            (t1, la1, lo1), (t0, la0, lo0) = self.fixes[-2], self.fixes[-1]
        up = la0 >= la1
        su = clamp(math.sin(math.radians(la0)) / math.sin(INC), -1, 1)
        u = math.asin(su) if up else math.pi - math.asin(su)
        node = math.radians(lo0) - math.atan2(math.cos(INC) * math.sin(u), math.cos(u))
        dt = wall + ahead - t0
        uu = u + 2 * math.pi * dt / PERIOD
        lat = math.degrees(math.asin(math.sin(INC) * math.sin(uu)))
        lon = math.degrees(node + math.atan2(math.cos(INC) * math.sin(uu), math.cos(uu)) - 2 * math.pi * dt / EARTH_TURN)
        return lat, (lon + 540) % 360 - 180


class App:
    def __init__(self):
        self.conf = appkit.read_conf(CONF)
        self.clock = appkit.Clock()
        self.rng = random.Random(int(os.environ["APP_SEED"])) if os.environ.get("APP_SEED") else random.Random()
        appkit.stop_splash()
        self.fx = appkit.KFx(HERE, "earthfx", "EARTH")
        f = self.fx.f
        f.efx_maps.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_int, ctypes.c_int]
        f.efx_view.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_float]
        f.efx_turn.argtypes = [ctypes.c_float, ctypes.c_float, ctypes.c_float]
        day = gzip.open(os.path.join(HERE, "earth_day.rgb.gz")).read(); night = gzip.open(os.path.join(HERE, "earth_night.rgb.gz")).read()
        if f.efx_maps(day, night, MW, MH) != 0: sys.exit("earth: out of memory for the maps")
        self.countries = gzip.open(os.path.join(HERE, "countries.idx.gz")).read()
        self.touch = appkit.open_touch(DEVICE_CONF, "earth")
        self.presses = appkit.Presses(self.touch, self.clock)
        self.backlight = appkit.Backlight(DEVICE_CONF)
        self.iss = ISS(self.conf.get("ISS", "1") != "0")
        self.set_view()
        self.space = self.space_picture()
        self.fx.blit(self.space, 0, 0, to_screen=True); f.efx_keep_space()
        self.frame_n = 0
        self.labels = {}
        for sid, text, col in ((0, "Home", (240, 246, 255)), (1, "Space Station", (255, 236, 160))):
            img = self.label_picture(text, col); self.fx.sprite(sid, img); self.labels[sid] = img.width
        self.panel_at = -1e9; self.panel_key = None; self.hold_shown = -1
        self.fact_i, self.fact_at = self.rng.randrange(len(FACTS)), self.clock.now()
        self.spin0 = self.rng.uniform(0, 360)
        self.track = None

    # -- where

    def home(self):
        p = self.conf.get("PLACE", "auto")
        names = dict((n, (n, la, lo)) for n, la, lo in PLACES)
        if p in names: return names[p]
        zone = None
        for path in (ZONE_LINK, "/etc/localtime"):
            try:
                z = os.readlink(path)
                if "zoneinfo/" in z: zone = z.split("zoneinfo/", 1)[1]; break
            except OSError: pass
        if not zone: zone = os.environ.get("TZ", "").lstrip(":") or None
        return names.get(ZONE_PLACE.get(zone, ""), names["New York"])

    def set_view(self):
        _, la, lo = self.home()
        self.tilt = clamp(la * 0.6, -28, 28)
        self.fx.f.efx_view(GCX, GCY, GR, math.radians(self.tilt))

    def lon0(self):
        if self.conf.get("GLOBE", "turn") == "still": return self.home()[2]
        return (self.home()[2] + self.spin0 + self.clock.now() / TURN_SECS * 360) % 360

    def project(self, lat, lon, lon0, lift=1.0):
        """Screen x, y and whether it's on the side facing us (lift: above the ground, in Earth radii)."""
        a, b = math.radians(lat), math.radians(lon - lon0)
        x, yy, zz = math.cos(a) * math.sin(b), math.sin(a), math.cos(a) * math.cos(b)
        t = math.radians(self.tilt); c0, s0 = math.cos(t), math.sin(t)
        y = yy * c0 - zz * s0; z = yy * s0 + zz * c0
        return GCX + x * GR * lift, GCY - y * GR * lift, z > -0.02

    def place_name(self, lat, lon):
        x = int((lon + 180) / 360 * MW) % MW; y = int(clamp((90 - lat) / 180 * MH, 0, MH - 1))
        i = self.countries[y * MW + x]
        return earthdata.COUNTRIES[i - 1] if i else ocean(lat, lon)

    # -- pictures

    def space_picture(self):
        img = Image.new("RGB", (W, H), (4, 6, 16)); d = ImageDraw.Draw(img)
        rng = random.Random(3)
        for _ in range(260):
            x, y = rng.uniform(0, W), rng.uniform(0, H); r = rng.choice((0.5, 0.6, 0.8, 1.1))
            c = rng.randrange(120, 240); d.ellipse((x - r, y - r, x + r, y + r), fill=(c, c, min(255, c + 20)))
        glow = Image.new("L", (W, H), 0); gd = ImageDraw.Draw(glow)
        for k in range(18, 0, -1):
            gd.ellipse((GCX - GR - k, GCY - GR - k, GCX + GR + k, GCY + GR + k), fill=int(140 * (1 - k / 18) ** 2))
        img.paste((90, 150, 255), (0, 0), glow)
        d.ellipse((GCX - GR, GCY - GR, GCX + GR, GCY + GR), fill=(4, 6, 16))
        d.rounded_rectangle((PX - 8, 0, W, H), radius=0, fill=(8, 12, 26))
        return img

    def label_picture(self, text, col=(240, 246, 255)):
        f = font(12, True); w = int(ImageDraw.Draw(Image.new("L", (1, 1))).textlength(text, font=f)) + 12
        img = Image.new("RGBA", (w, 18), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
        d.rounded_rectangle((0, 0, w - 1, 17), radius=8, fill=(0, 0, 0, 150)); d.text((6, 2), text, font=f, fill=col)
        return img

    def draw_panel(self):
        now = self.clock.now(); wall = self.clock.wall()
        if now - self.fact_at > FACT_SECS: self.fact_i += 1; self.fact_at = now
        lt = time.localtime(wall)
        p = self.iss.where(wall) if self.conf.get("ISS", "1") != "0" else None
        key = (lt.tm_hour, lt.tm_min, self.fact_i, self.place_name(*p) if p else self.iss.tried)     # (redrawn only when its words change: slow on the Pi)
        if key == self.panel_key: return
        self.panel_key = key
        img = self.space.crop((PX, 0, W, H)); d = ImageDraw.Draw(img, "RGBA")
        x = 10; wdt = W - PX - 20
        name, hla, hlo = self.home()
        slat, slon = sun_overhead(wall)
        dark = sun_height(hla, hlo, slat, slon) < -0.05
        d.text((x, 4), "%d:%02d %s" % (lt.tm_hour % 12 or 12, lt.tm_min, "PM" if lt.tm_hour >= 12 else "AM"), font=font(26, True), fill=(240, 246, 255))
        d.text((x + 150, 14), "%s · %s" % (name, "night" if dark else "day"), font=font(12, True), fill=(150, 170, 210))
        self.panel_img = img
        y = 52
        def card(head, body, lines=3):
            nonlocal y
            d.text((x, y), head, font=font(12, True), fill=(250, 204, 90)); y += 17
            for l in wrap(d, body, font(13), wdt)[:lines]: d.text((x, y), l, font=font(13), fill=(226, 234, 248)); y += 17
            y += 8
        card("THE SUN", "is right overhead above %s. Where it's light on the globe it's day; on the dark side, night." % self.place_name(slat, slon))
        phase, frac = moon_phase(wall)
        card("THE MOON", "Tonight it's %s (%d%% lit)." % (phase, round(frac * 100)), 2)
        d.text((x, y), "ROUND THE WORLD", font=font(12, True), fill=(250, 204, 90)); y += 18
        try:
            from zoneinfo import ZoneInfo
        except ImportError: ZoneInfo = None
        import datetime
        for cname, la, lo, zone, fixed in WORLD:
            if cname == name: continue
            try: t = datetime.datetime.fromtimestamp(wall, ZoneInfo(zone)) if ZoneInfo else None
            except Exception: t = None
            if t is None:
                off = fixed if fixed is not None else round(lo / 15)
                t = datetime.datetime.fromtimestamp(wall, datetime.timezone(datetime.timedelta(hours=off)))
            up = sun_height(la, lo, slat, slon) > -0.05
            cx, cy = x + 7, y + 8
            if up: d.ellipse((cx - 5, cy - 5, cx + 5, cy + 5), fill=(255, 210, 80))
            else: d.ellipse((cx - 5, cy - 5, cx + 5, cy + 5), fill=(220, 226, 240)); d.ellipse((cx - 2, cy - 7, cx + 8, cy + 3), fill=(8, 12, 26))
            d.text((x + 20, y), cname, font=font(13), fill=(226, 234, 248))
            d.text((x + wdt, y), "%d:%02d %s" % (t.hour % 12 or 12, t.minute, "PM" if t.hour >= 12 else "AM"), font=font(13, True), fill=(226, 234, 248), anchor="ra")
            y += 19
            if y > 300: break
        y += 8
        if self.conf.get("ISS", "1") != "0":
            if p: card("THE SPACE STATION", "is over %s, %d km up, going %s km an hour. Its path is the dotted line." % (self.place_name(*p), round(self.iss.alt), "{:,}".format(int(round(self.iss.speed, -2)))))
            elif self.iss.tried or SIM: card("THE SPACE STATION", "can't be found just now: it needs the internet to know where it is.", 2)
            else: card("THE SPACE STATION", "Looking for it…", 1)
        if self.conf.get("FACTS", "1") != "0" and y < 420:
            card("DID YOU KNOW?", FACTS[self.fact_i % len(FACTS)], max(1, (H - 10 - y - 17) // 17))
        self.fx.blit(img, PX, 0)

    def draw_hold(self, k):
        fill = int(round((HOLD_BAR[2] - HOLD_BAR[0]) * k)) if k > 0 else -1
        if fill == self.hold_shown: return
        self.hold_shown = fill
        box = (HOLD_BAR[0] - PX, HOLD_BAR[1], HOLD_BAR[2] - PX, HOLD_BAR[3])
        self.fx.blit(appkit.hold_bar(self.panel_img, box, k), HOLD_BAR[0], HOLD_BAR[1])

    # -- each frame

    def step(self, dt):
        fx = self.fx; f = fx.f; wall = self.clock.wall()
        self.draw_panel()
        slat, slon = sun_overhead(wall)
        lon0 = self.lon0()
        if self.frame_n % GLOBE_EVERY == 0:
            f.efx_turn(math.radians(lon0), math.radians(slat), math.radians(slon)); f.efx_render()
        else: lon0 = self.shown_lon0                                    # (what's drawn over it goes with the globe as drawn)
        self.shown_lon0 = lon0; self.frame_n += 1
        fx.clear()
        # home
        name, la, lo = self.home()
        x, y, vis = self.project(la, lo, lon0)
        if vis:
            fx.group(); fx.shade(512)
            fx.line(x, y, x, y - 14, 2, (240, 240, 240)); fx.dot(x, y - 16, 5, (230, 50, 50)); fx.dot(x - 1.5, y - 17.5, 1.6, (255, 170, 170))
            self.label(0, x, y - 26, 8)
            fx.shade(256)
        # the Space Station: its path ahead, dotted, and where it is
        if self.conf.get("ISS", "1") != "0":
            p = self.iss.where(wall)
            if p:
                if not self.track or wall - self.track[0] > 20:             # (its path ahead: worked out every 20 s)
                    self.track = (wall, [self.iss.where(wall, k * 60.0) for k in range(1, 46)])
                fx.group(); fx.shade(512)
                for q in self.track[1]:
                    qx, qy, qv = self.project(q[0], q[1], lon0, 1.06)
                    if qv: fx.dot(qx, qy, 1.3, (255, 236, 160))
                fx.shade(256)
                sx, sy, sv = self.project(p[0], p[1], lon0, 1.06)
                if sv:
                    fx.group(); fx.shade(512)
                    fx.alpha(80); fx.dot(sx, sy, 9, (255, 240, 180)); fx.alpha(256)
                    fx.poly([(sx - 11, sy - 3), (sx - 4, sy - 3), (sx - 4, sy + 3), (sx - 11, sy + 3)], (90, 120, 200))
                    fx.poly([(sx + 4, sy - 3), (sx + 11, sy - 3), (sx + 11, sy + 3), (sx + 4, sy + 3)], (90, 120, 200))
                    fx.line(sx - 4, sy, sx + 4, sy, 2.2, (230, 230, 230)); fx.dot(sx, sy, 2.4, (255, 255, 255))
                    self.label(1, sx, sy - 22, 12)
                    fx.shade(256)
        fx.frame()

    def label(self, sid, x, y, gap):
        """A name beside what it names: on the right, or the left if it would run into the panel."""
        w = self.labels[sid]
        self.fx.spr(sid, x + gap if x + gap + w < PX - 12 else x - gap - w, y)

    def settings(self):
        def globe_tap():
            v = "still" if self.conf.get("GLOBE", "turn") == "turn" else "turn"; self.conf["GLOBE"] = v; appkit.write_conf_value(CONF, "GLOBE", v)
        def place_tap():
            order = ["auto"] + [p[0] for p in PLACES]; cur = self.conf.get("PLACE", "auto")
            v = order[(order.index(cur) + 1) % len(order)] if cur in order else "auto"; self.conf["PLACE"] = v; appkit.write_conf_value(CONF, "PLACE", v)
        def iss_tap():
            v = "0" if self.conf.get("ISS", "1") != "0" else "1"; self.conf["ISS"] = v; appkit.write_conf_value(CONF, "ISS", v)
            if v == "1" and not SIM and not self.iss.tried: self.iss = ISS(True)
        def facts_tap():
            v = "0" if self.conf.get("FACTS", "1") != "0" else "1"; self.conf["FACTS"] = v; appkit.write_conf_value(CONF, "FACTS", v)
        appkit.settings_loop(self.fx.page, self.touch, self.clock,
                             [("globe", lambda: "Globe: %s" % ("Turning" if self.conf.get("GLOBE", "turn") == "turn" else "Still, over home"), globe_tap),
                              ("place", lambda: "Home: %s" % (self.conf.get("PLACE", "auto") if self.conf.get("PLACE", "auto") != "auto" else "By the time zone (%s)" % self.home()[0]), place_tap),
                              ("iss", lambda: "Space Station: %s" % ("On (uses the internet)" if self.conf.get("ISS", "1") != "0" else "Off"), iss_tap),
                              ("facts", lambda: "Facts: %s" % ("On" if self.conf.get("FACTS", "1") != "0" else "Off"), facts_tap)],
                             PICKER, DEVICE, BLUE, BLUE_TEXT)
        self.set_view()
        self.fx.blit(self.space, 0, 0, to_screen=True); self.fx.forget(); self.panel_key = None
        self.fx.f.efx_keep_space(); self.frame_n = 0

    def run(self):
        appkit.hands_off_loop(self.clock, self.presses, self.backlight, FPS, self.step, self.settings, self.draw_hold)


def main():
    import signal
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(0))
    App().run()


if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: sys.exit(0)
