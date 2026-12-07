"""Wacky machine's parts: the ball's movement (Motion), a part (Item: its fixed bits, drawn once; its plan;
its moving bits, each frame), and the parts themselves, with the start (the hand) and the tube between the
rows. Each part takes a ball in at one end of its stretch and sends a ball out at the other, at the shelf's
height, so any part can follow any other.

Coordinates: a part works in its own u (0 where balls come in, SW where they leave) and the screen's y;
X(u) turns u into the screen's x (the bottom row runs right to left)."""
import math

W, H = 800, 480
G = 800.0                                         # gravity (pixels a second, a second)
ROLL = 5 / 7                                      # (a rolling ball speeds up 5/7 as fast as a sliding one)
V = 110.0                                         # a ball's speed along a shelf
BR = 8                                            # a ball's radius
SW = 240                                          # a part's width
S1, S2 = 200, 400                                 # the shelves (the balls' centres): top row, bottom row
WOOD, WOOD_HI, WOOD_LO = (196, 146, 92), (226, 184, 130), (140, 98, 58)
METAL, METAL_LO = (150, 160, 172), (100, 110, 124)
WALL = (228, 232, 226)
NIGHT = (22, 28, 50)
BALLS = [(220, 50, 50), (40, 110, 220), (40, 170, 80), (250, 190, 30), (160, 70, 200), (250, 120, 30), (20, 170, 170)]


def clamp(v, a=0.0, b=1.0): return a if v < a else b if v > b else v
def ease(k): k = clamp(k); return k * k * (3 - 2 * k)
def mix(c, d, k): return tuple(int(c[i] + (d[i] - c[i]) * k) for i in range(3))


def throw_to(u0, y0, u1, y1, apex):
    """The velocity that throws a ball from u0, y0 up to the height apex and down onto u1, y1."""
    vy = -math.sqrt(2 * G * max(1.0, y0 - apex))
    t = -vy / G + math.sqrt(2 * max(1.0, y1 - apex) / G)
    return (u1 - u0) / t, vy


class Motion:
    """A ball's way through a part (in the part's own u, y: u from where balls come in to where they
    leave): pieces one after another, each a time and where it is at each moment."""

    def __init__(self, t0, u, y, vu=0.0, vy=0.0):
        self.t0 = self.t = t0; self.segs = []
        self.u, self.y, self.vu, self.vy = u, y, vu, vy

    def _seg(self, dur, f): self.segs.append((self.t, dur, f)); self.t += dur; return self

    def roll(self, u1, y1, v0=None, minv=50.0):
        """Along a straight shelf to u1, y1, speeding up downhill."""
        u0, y0 = self.u, self.y; L = math.hypot(u1 - u0, y1 - y0) or 1e-6
        v = math.hypot(self.vu, self.vy) if v0 is None else v0
        a = G * ROLL * (y1 - y0) / L
        if a <= 0: v = max(v, minv)
        if abs(a) < 1e-3: T = L / v
        else:
            disc = v * v + 2 * a * L
            if disc <= 0: a = -v * v / (2 * L) * 0.95; disc = v * v + 2 * a * L
            T = (-v + math.sqrt(disc)) / a
        def f(t, u0=u0, y0=y0, u1=u1, y1=y1, L=L, v=v, a=a):
            s = v * t + a * t * t / 2; return u0 + (u1 - u0) * s / L, y0 + (y1 - y0) * s / L
        ve = v + a * T
        self._seg(T, f); self.u, self.y = u1, y1; self.vu, self.vy = (u1 - u0) / L * ve, (y1 - y0) / L * ve
        return self

    def fly(self, until, vu=None, vy=None):
        """Falling (or thrown: vu, vy) until until(u, y) is true."""
        if vu is not None: self.vu = vu
        if vy is not None: self.vy = vy
        u0, y0, a, b = self.u, self.y, self.vu, self.vy; t = 0.0
        while t < 5:
            t += 1 / 480
            if until(u0 + a * t, y0 + b * t + G * t * t / 2): break
        f = lambda s, u0=u0, y0=y0, a=a, b=b: (u0 + a * s, y0 + b * s + G * s * s / 2)
        self._seg(t, f); self.u, self.y = f(t); self.vu, self.vy = a, b + G * t
        return self

    def path(self, dur, f):
        self._seg(dur, f); self.u, self.y = f(dur); self.vu = self.vy = 0.0; return self

    def at(self, t):
        if t < self.t0: return None
        for t0, dur, f in self.segs:
            if t <= t0 + dur: return f(max(0.0, t - t0))
        return self.u, self.y


class Item:
    """A piece of the machine in its own stretch of the screen: x0 where balls come in, d which way
    they go (1 right, -1 left), S its shelf. static(): its fixed parts, drawn once; plan(t, colour): a
    ball arrives (at u 0, moving at V) at t; works out everything, and returns when the next ball
    leaves (at u SW) and its colour; draw(fx, t): its moving parts at time t into the run (None: as
    it stands before the run)."""
    title = say = build_say = ""
    build_title = None
    now = 0.0                                         # (the app's clock: for what moves when nothing's happening)

    def __init__(self, x0, d, S, rng):
        self.x0, self.d, self.S, self.rng = x0, d, S, rng
        self.t_in = self.t_out = 1e9
        self.colour = rng.choice(BALLS)

    def X(self, u): return self.x0 + self.d * u
    def box(self):
        a, b = self.X(-4), self.X(SW + 4)
        return (int(min(a, b)), self.S - 112, int(max(a, b)) + 1, self.S + 80)

    # drawing, in the part's own u, y
    def plank(self, d, u0, y0, u1, y1):
        """A wooden shelf under a ball's path from u0, y0 to u1, y1."""
        a, b = (self.X(u0), y0 + BR + 4), (self.X(u1), y1 + BR + 4)
        for x, y in (a, b):
            d.line((x, y + 2, x, y + 14), fill=METAL_LO, width=3)
        d.line((a[0], a[1] + 1.5, b[0], b[1] + 1.5), fill=WOOD_LO, width=7)
        d.line((a[0], a[1], b[0], b[1]), fill=WOOD, width=6)
        d.line((a[0], a[1] - 2.5, b[0], b[1] - 2.5), fill=WOOD_HI, width=2)

    def post(self, d, u0, y0, u1, y1, w=4): d.line((self.X(u0), y0, self.X(u1), y1), fill=METAL, width=w)
    def pivot(self, d, u, y, r=4): x = self.X(u); d.ellipse((x - r, y - r, x + r, y + r), fill=METAL_LO)

    def ball(self, fx, uy, colour):
        if uy is None: return
        x, y = self.X(uy[0]), uy[1]
        fx.group(); fx.dot(x, y, BR, colour); fx.dot(x - 2.5, y - 2.5, 2.6, mix(colour, (255, 255, 255), 0.6))

    def rpoly(self, fx, cu, cy, pts, a, colour):
        """A shape (points round cu, cy, in u, y) turned by a (radians; plus tips it towards the exit)."""
        c, s = math.cos(a), math.sin(a)
        fx.poly([(self.X(cu + pu * c - py * s), cy + pu * s + py * c) for pu, py in pts], colour)

    def static(self, d): pass
    def sprites(self, fx): pass
    def draw(self, fx, t): pass


def rect(w, h, ax=0.5, ay=0.5):
    return [(-w * ax, -h * ay), (w * (1 - ax), -h * ay), (w * (1 - ax), h * (1 - ay)), (-w * ax, h * (1 - ay))]


# ---------------------------------------------------------------------- the parts

class Dominoes(Item):
    title, say = "DOMINOES", "The ball knocks over the first domino, and down they all go, one after another…"
    build_say = "A row of dominoes. Push the first, and each one knocks over the next."
    N, GAP, U0, DH, DT = 7, 22, 46, 38, 6

    def __init__(self, *a):
        super().__init__(*a); self.cols = [mix(self.rng.choice(BALLS), (255, 255, 255), 0.25) for _ in range(self.N)]

    def static(self, d): self.plank(d, 0, self.S, SW, self.S)

    def plan(self, t, colour):
        self.t_in, self.c_in = t, colour; S = self.S
        self.inb = Motion(t, 0, S).roll(self.U0 - BR - 1, S, V)
        self.falls = [self.inb.t + i * 0.14 for i in range(self.N)]
        last = self.U0 + (self.N - 1) * self.GAP + self.DT
        self.rest_u = last + BR + 14
        t_hit = self.falls[-1] + 0.3 * math.sqrt(math.asin(14 / self.DH) / math.radians(80))
        self.out = Motion(t_hit, self.rest_u, S).roll(SW, S, V); self.t_out = self.out.t
        return self.t_out, self.colour

    def draw(self, fx, t):
        S = self.S; fx.group()
        for i in range(self.N):
            a = 0.0
            if t is not None and t > self.falls[i]:
                a = min(math.radians(64 if i < self.N - 1 else 84), math.radians(80) * ((t - self.falls[i]) / 0.3) ** 2)
            pu = self.U0 + i * self.GAP + self.DT
            self.rpoly(fx, pu, S + BR + 1, [(-self.DT, 0), (0, 0), (0, -self.DH), (-self.DT, -self.DH)], a, self.cols[i])
        if t is not None and t >= self.t_in: self.ball(fx, self.inb.at(t), self.c_in)
        if t is None or t < self.t_out: self.ball(fx, (self.out.at(t) if t is not None else None) or (self.rest_u, S), self.colour)


class Seesaw(Item):
    title, say = "THE SEESAW", "The ball drops onto the seesaw: down goes one end, and up flies the ball on the other!"
    build_say = "A seesaw. When a ball drops on the high end, the other end flings its ball up."
    PU, ARM, A0, TT = 126, 66, math.radians(15), 0.2

    def static(self, d):
        S = self.S; self.plank(d, 0, S, 56, S); self.plank(d, 206, S, SW, S)
        x, y = self.X(self.PU), S + 52
        d.polygon([(x, y), (x - 13, y + 22), (x + 13, y + 22)], fill=METAL)
        self.pivot(d, self.PU, y)

    def angle(self, t):
        if t is None or t < self.t_land: return self.A0
        return self.A0 - 2 * self.A0 * ease((t - self.t_land) / self.TT)

    def on_arm(self, s, a, lift=BR + 3):
        return self.PU + s * math.cos(a) + lift * math.sin(a), self.S + 52 + s * math.sin(a) - lift * math.cos(a)

    def plan(self, t, colour):
        self.t_in, self.c_in = t, colour; S, PY = self.S, self.S + 52
        arm_y = lambda u: PY + (u - self.PU) * math.tan(self.A0) - (BR + 3) / math.cos(self.A0)
        m = Motion(t, 0, S).roll(56, S, V).fly(lambda u, y: u > self.PU - self.ARM and y >= arm_y(u))
        self.t_land = m.t; s_land = (m.u - self.PU) / math.cos(self.A0)
        def ride(tau, s_land=s_land):
            a = self.angle(self.t_land + tau)
            sv = s_land if tau < self.TT else s_land + (-self.ARM + 6 - s_land) * ease((tau - self.TT) / 0.5)
            return self.on_arm(sv, a)
        self.inb = m.path(self.TT + 0.5, ride)
        t_go = self.t_land + self.TT * 0.7
        u0, y0 = self.on_arm(self.ARM - 6, self.angle(t_go))
        vu, vy = throw_to(u0, y0, 224, S, S - 42)
        self.out = Motion(t_go, u0, y0).fly(lambda u, y: u > 206 and y >= S, vu, vy).roll(SW, S, V)
        self.t_go, self.t_out = t_go, self.out.t
        return self.t_out, self.colour

    def draw(self, fx, t):
        a = self.angle(t); fx.group()
        self.rpoly(fx, self.PU, self.S + 52, rect(2 * self.ARM, 5), a, WOOD)
        for s in (-self.ARM, self.ARM):
            self.rpoly(fx, self.PU, self.S + 52, [(s - 2, -2), (s + 2, -2), (s + 2, -11), (s - 2, -11)], a, WOOD_LO)
        if t is not None and t >= self.t_in: self.ball(fx, self.inb.at(t), self.c_in)
        if t is None or t < self.t_go: self.ball(fx, self.on_arm(self.ARM - 6, a), self.colour)
        elif t < self.t_out: self.ball(fx, self.out.at(t), self.colour)


class Bucket(Item):
    title, say = "THE BUCKET", "The ball drops into the bucket. Down it goes, the rope pulls the gate up, and away goes the next ball."
    build_say = "A bucket on a rope, over two pulleys. When the bucket goes down, the gate on the other end goes up."
    BU, GU, TOP, DROP = 96, 190, 12, 36

    def static(self, d):
        S = self.S; self.plank(d, 0, S, 66, S); self.plank(d, 150, S - 14, SW, S)
        bx0, bx1 = sorted((self.X(80), self.X(206)))
        d.line((self.X(70), S + 20, self.X(70), S - 86), fill=(196, 200, 204), width=4)
        d.line((bx0, S - 86, bx1, S - 86), fill=METAL, width=5)
        for u in (self.BU, self.GU):
            x, y = self.X(u), S - 72
            d.line((x, S - 86, x, y), fill=METAL, width=2)
            d.ellipse((x - 8, y - 8, x + 8, y + 8), fill=METAL, outline=METAL_LO, width=2); d.ellipse((x - 2, y - 2, x + 2, y + 2), fill=METAL_LO)
        d.line((self.X(self.BU - 8), S - 80, self.X(self.GU + 8), S - 80), fill=(120, 96, 70), width=2)

    def sink(self, t):
        if t is None: return 0.0
        return self.DROP * ease((t - self.t_land - 0.05) / 0.9)

    def plan(self, t, colour):
        self.t_in, self.c_in = t, colour; S = self.S
        floor = S + self.TOP + 26 - 3 - BR
        m = Motion(t, 0, S).roll(66, S, V).fly(lambda u, y: y >= floor)
        self.t_land = m.t; lu = m.u
        self.inb = m.path(1.0, lambda tau, lu=lu: (lu, floor + self.sink(self.t_land + tau)))
        self.rest = (178, S - 14 + 28 * 14 / 90)
        t_go = self.t_land + 0.6
        self.out = Motion(t_go, *self.rest).roll(SW, S, 0.0); self.t_out = self.out.t
        return self.t_out, self.colour

    def draw(self, fx, t):
        S = self.S; k = self.sink(t)
        top = S + self.TOP + k; x = self.X(self.BU)
        fx.group()
        fx.line(x, S - 72, x, top - 8, 2, (120, 96, 70)); fx.line(x - 13, top, x, top - 9, 1.5, METAL_LO); fx.line(x + 13, top, x, top - 9, 1.5, METAL_LO)
        fx.poly([(x - 17, top), (x + 17, top), (x + 13, top + 26), (x - 13, top + 26)], (90, 140, 200))
        fx.poly([(x - 17, top), (x + 17, top), (x + 16, top + 4), (x - 16, top + 4)], (120, 170, 226))
        gb = S - 14 + (self.GU - 150) * 14 / 90 + BR + 3 - k; gx = self.X(self.GU)
        fx.group(); fx.line(gx, S - 72, gx, gb - 30, 2, (120, 96, 70)); fx.poly([(gx - 3, gb - 30), (gx + 3, gb - 30), (gx + 3, gb), (gx - 3, gb)], (200, 70, 60))
        if t is not None and t >= self.t_in: self.ball(fx, self.inb.at(t), self.c_in)
        if t is None or t < self.t_out: self.ball(fx, (self.out.at(t) if t is not None else None) or self.rest, self.colour)


class Hammer(Item):
    title, say = "THE HAMMER", "The ball trips the lever, the hammer swings down… BONK! and knocks the next ball on its way."
    build_say = "A hammer, held back by a string to a little lever. Trip the lever, and the hammer swings."
    PU, L, TH0, TRIP, SWING = 150, 76, math.radians(-65), 112, 0.5

    def static(self, d):
        S = self.S; self.plank(d, 0, S, SW, S)
        py = S - 82
        d.line((self.X(self.PU), py, self.X(self.PU), py - 14), fill=METAL, width=4)
        d.line((self.X(self.PU), py - 14, self.X(214), py - 14), fill=METAL, width=4)
        d.line((self.X(214), py - 16, self.X(214), S + 20), fill=(196, 200, 204), width=4)
        self.pivot(d, self.PU, py, 5)

    def theta(self, t):
        if t is None or t < self.t_rel: return self.TH0
        k = t - self.t_rel
        if k < self.SWING: return self.TH0 * math.cos(math.pi / 2 * k / self.SWING)
        k -= self.SWING
        return math.radians(16) * math.sin(math.pi * k / 0.6) * math.exp(-k * 1.6)

    def plan(self, t, colour):
        self.t_in, self.c_in = t, colour; S = self.S
        self.inb = Motion(t, 0, S).roll(self.TRIP - BR - 2, S, V)
        self.t_hit = self.inb.t; self.t_rel = self.t_hit + 0.15
        self.rest_u = self.PU + 11 + BR + 1
        self.out = Motion(self.t_rel + self.SWING, self.rest_u, S).roll(SW, S, V * 1.3); self.t_out = self.out.t
        return self.t_out, self.colour

    def draw(self, fx, t):
        S = self.S; th = self.theta(t); px, py = self.X(self.PU), S - 82
        hu, hy = self.PU + self.L * math.sin(th), py + self.L * math.cos(th)
        fx.group(); fx.line(px, py, self.X(hu), hy, 4, WOOD_LO)
        self.rpoly(fx, hu, hy, rect(24, 16), -th, (90, 96, 110)); self.rpoly(fx, hu, hy - 5, rect(22, 4), -th, (150, 156, 170))
        trip = 0.0 if t is None or t < self.t_hit else math.radians(60) * ease((t - self.t_hit) / 0.15)
        fx.group(); self.rpoly(fx, self.TRIP, S + BR + 3, [(-2, 0), (2, 0), (2, -20), (-2, -20)], trip, (200, 70, 60))
        if t is None or t < self.t_rel:
            tu, ty = self.TRIP + 20 * math.sin(trip), S + BR + 3 - 20 * math.cos(trip)
            fx.line(self.X(tu), ty, self.X(hu), hy - 8, 1.2, (110, 96, 80))
        if t is not None and t >= self.t_in: self.ball(fx, self.inb.at(t), self.c_in)
        if t is None or t < self.t_out: self.ball(fx, (self.out.at(t) if t is not None else None) or (self.rest_u, S), self.colour)


class Car(Item):
    title, say = "THE TOY CAR", "The ball bumps the toy car. Off it zooms, and knocks the next ball along!"
    build_say = "A wind-up toy car. Give it a bump, and off it goes."
    U0, LEN, T = 56, 50, 1.3

    def __init__(self, *a):
        super().__init__(*a); self.body = self.rng.choice([(220, 60, 50), (40, 120, 220), (250, 180, 30), (60, 170, 90)])

    def static(self, d): self.plank(d, 0, self.S, SW, self.S)

    def plan(self, t, colour):
        self.t_in, self.c_in = t, colour; S = self.S
        self.inb = Motion(t, 0, S).roll(self.U0 - BR - 1, S, V)
        self.t_hit = self.inb.t
        self.rest_u = 206; self.D = self.rest_u - BR - 1 - (self.U0 + self.LEN)
        self.out = Motion(self.t_hit + self.T, self.rest_u, S).roll(SW, S, V * 1.2); self.t_out = self.out.t
        return self.t_out, self.colour

    def draw(self, fx, t):
        S = self.S; k = 0.0
        if t is not None and t > self.t_hit:
            k = min(1.0, ((t - self.t_hit) / self.T) ** 2) * self.D
        u0 = self.U0 + k; base = S + BR + 4; L = self.LEN
        fx.group()
        fx.poly([(self.X(u0), base - 8), (self.X(u0 + L), base - 8), (self.X(u0 + L), base - 20), (self.X(u0), base - 20)], self.body)
        fx.poly([(self.X(u0 + 12), base - 20), (self.X(u0 + 36), base - 20), (self.X(u0 + 31), base - 31), (self.X(u0 + 16), base - 31)], mix(self.body, (255, 255, 255), 0.25))
        fx.poly([(self.X(u0 + 18), base - 21), (self.X(u0 + 30), base - 21), (self.X(u0 + 27), base - 29), (self.X(u0 + 19), base - 29)], (200, 230, 250))
        spin = k / 6
        for wu in (u0 + 11, u0 + L - 11):
            x = self.X(wu); fx.dot(x, base - 6, 6.5, (40, 40, 46)); fx.dot(x, base - 6, 2.5, (200, 200, 206))
            fx.line(x - 5 * math.cos(spin), base - 6 - 5 * math.sin(spin), x + 5 * math.cos(spin), base - 6 + 5 * math.sin(spin), 1.4, (150, 150, 156))
        if t is not None and t >= self.t_in: self.ball(fx, self.inb.at(t), self.c_in)
        if t is None or t < self.t_out: self.ball(fx, (self.out.at(t) if t is not None else None) or (self.rest_u, S), self.colour)


class Funnel(Item):
    title, say = "FUNNEL AND TRAMPOLINE", "Round and round the funnel goes the ball, down the chute, and… BOING! off the trampoline."
    build_say = "A funnel, a chute and a trampoline: round and round, down, and up again."
    FU, TU, SPIN = 82, 158, 2.4

    def static(self, d):
        S = self.S; self.plank(d, 0, S, 40, S); self.plank(d, 84, S + 48, 136, S + 58); self.plank(d, 204, S, SW, S)
        a, b = sorted((self.X(self.FU - 42), self.X(self.FU + 42)))
        s0, s1 = sorted((self.X(self.FU - 6), self.X(self.FU + 6)))
        d.polygon([(a, S + 14), (b, S + 14), (s1, S + 38), (s0, S + 38)], fill=(150, 196, 214))
        d.rectangle((s0, S + 38, s1, S + 44), fill=(120, 170, 190))
        d.ellipse((a, S + 9, b, S + 19), fill=(120, 170, 190), outline=(90, 140, 160), width=2)
        for u in (self.TU - 22, self.TU + 22):
            d.line((self.X(u), S + 64, self.X(u), S + 80), fill=METAL_LO, width=3)

    def plan(self, t, colour):
        self.t_in = t; self.c_in = colour; S = self.S
        m = Motion(t, 0, S).roll(40, S, V).fly(lambda u, y: y >= S + 12)
        u0, T = m.u, self.SPIN
        def spiral(tau, u0=u0):
            k = tau / T; yc = S + 12 + 22 * k ** 1.5
            r = max(1.0, (42 - (yc - S - 14) * 36 / 24) - BR - 2) * (1 - 0.15 * k)
            ph = math.pi + 2 * math.pi * 4 * k ** 1.3
            p = (self.FU + r * math.cos(ph), yc + 0.22 * r * math.sin(ph))
            if tau < 0.25: q = tau / 0.25; p = (u0 + (p[0] - u0) * q, S + 12 + (p[1] - S - 12) * q)
            return p
        m.path(T, spiral)
        m.u, m.y = self.FU, S + 36
        m.fly(lambda u, y: y >= S + 48, 0.0, 30.0).roll(136, S + 58)
        bed = S + 66 - BR - 2
        m.fly(lambda u, y: y >= bed)
        self.t_bounce = m.t; bu = m.u
        m.path(0.12, lambda tau, bu=bu: (bu, bed + 6 * math.sin(math.pi * tau / 0.12)))
        vu, vy = throw_to(bu, bed, 224, S, S - 58)
        m.fly(lambda u, y: u > 204 and y >= S, vu, vy).roll(SW, S, V)
        self.m = m; self.t_out = m.t
        return self.t_out, colour

    def draw(self, fx, t):
        S = self.S; dip = 0.0
        if t is not None and self.t_bounce <= t < self.t_bounce + 0.12: dip = 6 * math.sin(math.pi * (t - self.t_bounce) / 0.12)
        fx.group()
        a, b = self.X(self.TU - 24), self.X(self.TU + 24); m = self.X(self.TU)
        fx.line(a, S + 64, m, S + 66 + dip, 3, (40, 40, 50)); fx.line(m, S + 66 + dip, b, S + 64, 3, (40, 40, 50))
        fx.dot(a, S + 64, 3, (220, 60, 60)); fx.dot(b, S + 64, 3, (220, 60, 60))
        if t is not None and self.t_in <= t < self.t_out: self.ball(fx, self.m.at(t), self.c_in)


PARTS = {"dominoes": Dominoes, "seesaw": Seesaw, "bucket": Bucket, "hammer": Hammer, "car": Car, "funnel": Funnel}
# (the parts added after the first six are below the start and the tube)

class Starter(Item):
    """A hand comes in from the left and drops the first ball onto a little ramp."""
    title, say = "HERE WE GO!", "The hand drops the first ball…"
    build_title, build_say = "THE START", "A new machine! Here's where a hand will drop the first ball. What will it do?"

    def box(self): return (0, self.S - 80, 44, self.S + 30)

    def static(self, d):
        S = self.S; d.line((0, S - 14 + BR + 4, 40, S + BR + 4), fill=WOOD, width=6)
        d.line((0, S - 14 + BR + 1.5, 40, S + BR + 1.5), fill=WOOD_HI, width=2)

    def plan(self, t, colour):
        S = self.S; self.t0 = t; self.c = self.colour
        ramp = lambda u: S - 14 + u * 14 / 40
        self.m = Motion(t + 1.0, 22, S - 54).fly(lambda u, y: y >= ramp(u)).roll(40, S, 60.0)
        self.t_out = self.m.t
        return self.t_out, self.c

    def hand_x(self, t):
        if t is None: return -60
        k = t - self.t0
        return -60 + 86 * (ease(k / 0.8) - ease((k - 1.4) / 0.8))

    def draw(self, fx, t):
        S = self.S; hx = self.hand_x(t); y = S - 54
        if hx > -50:
            opened = t is not None and t >= self.t0 + 1.0
            fx.group()
            fx.poly([(-10, y - 28), (hx - 12, y - 28), (hx - 12, y - 10), (-10, y - 10)], (70, 110, 190))
            fx.poly([(hx - 16, y - 30), (hx - 10, y - 30), (hx - 10, y - 8), (hx - 16, y - 8)], (240, 240, 240))
            fx.ell(hx, y - 17, 14, 10, (250, 250, 250))
            for i, dx in enumerate((-9, -1, 7)):
                fx.ell(hx + dx + (i - 1) * (5 if opened else 0), y - 9 + (0 if opened else 5), 3.6, 7, (250, 250, 250))
        if t is None: return
        if t < self.t0 + 1.0:
            if hx > -50: self.ball(fx, (hx, y), self.c)            # (held under the fingers)
        elif t < self.t_out: self.ball(fx, self.m.at(t), self.c)


class Chute(Item):
    """Down the tube on the right, from the top row to the bottom one."""
    title, say = "DOWN THE TUBE", "Down the tube it goes, to the bottom row…"
    build_title, build_say = "THE TUBE", "A tube, to take the ball down to the bottom row."

    def box(self): return (756, S1 - 20, 800, S2 + 24)

    def static(self, d):
        d.rectangle((768, S1 - 14, 794, S2 + 16), fill=(206, 226, 236), outline=(140, 160, 176), width=2)
        d.line((773, S1 - 10, 773, S2 + 6), fill=(250, 252, 255), width=2)
        for y in (S1 + BR + 4, S2 + BR + 4): d.line((756, y, 772, y), fill=WOOD, width=6)

    def plan(self, t, colour):
        self.t_in, self.c = t, colour
        T = (S2 - 8 - S1) / 300.0
        def f(tau):
            if tau < 0.12: return 760 + 21 * tau / 0.12, S1 + 40 * (tau / 0.12) ** 2 * 0.2
            if tau < 0.12 + T: return 781, S1 + 8 + 300 * (tau - 0.12) * (S2 - 8 - S1 - 8) / (300 * T)
            k = (tau - 0.12 - T) / 0.12; return 781 - 21 * k, S2 - 8 + 8 * k
        self.f, self.dur = f, 0.24 + T
        self.t_out = t + self.dur
        return self.t_out, colour

    def draw(self, fx, t):
        if t is not None and self.t_in <= t < self.t_out:
            x, y = self.f(t - self.t_in); fx.group(); fx.dot(x, y, BR, self.c); fx.dot(x - 2.5, y - 2.5, 2.6, mix(self.c, (255, 255, 255), 0.6))


# ---------------------------------------------------------------------- more parts

def arm_pt(pu, py, s, a, lift=0.0):
    """A point on an arm turning about pu, py: s along it (plus: towards the exit), lift above it."""
    return pu + s * math.cos(a) + lift * math.sin(a), py + s * math.sin(a) - lift * math.cos(a)


def ease_inv(y):
    lo, hi = 0.0, 1.0
    for _ in range(30):
        m = (lo + hi) / 2
        if ease(m) < y: lo = m
        else: hi = m
    return lo


def flame(fx, x, y, size, now, lean=0.0):
    """A candle's flame, its foot at x, y (unlit: it glows in the dark)."""
    f = 1 + 0.12 * math.sin(now * 23) + 0.08 * math.sin(now * 37)
    fx.shade(512)
    fx.alpha(70); fx.dot(x + lean * 0.5, y - size * 0.9, size * 1.6, (255, 220, 120)); fx.alpha(256)
    fx.ell(x + lean * 0.5, y - size * f * 0.9, size * 0.55, size * f, (255, 210, 70), lean * 0.04)
    fx.ell(x + lean * 0.3, y - size * 0.6, size * 0.28, size * 0.5, (255, 140, 40), lean * 0.04)
    fx.shade(256)


class Darts(Item):
    title, say = "THE DART BOARD", "The ball pushes the launcher, the dart flies… THUNK! The board swings and knocks the next ball off."
    build_say = "A dart launcher, and a dart board hanging on a hinge."
    BU, HY, KL = 188, -62, 62                    # the board's hinge (u, y above the shelf), hinge to the kicker's foot

    def static(self, d):
        S = self.S; self.plank(d, 0, S, SW, S)
        x0, x1 = sorted((self.X(62), self.X(90)))
        d.rounded_rectangle((x0, S - 24, x1, S + 10), radius=3, fill=(70, 120, 200), outline=(40, 80, 150), width=2)
        hy = S + self.HY
        d.line((self.X(self.BU), hy, self.X(self.BU), hy - 10), fill=METAL, width=4)
        d.line((self.X(self.BU), hy - 10, self.X(228), hy - 10), fill=METAL, width=4)
        d.line((self.X(228), hy - 12, self.X(228), S + 20), fill=(196, 200, 204), width=4)
        self.pivot(d, self.BU, hy)

    def angle(self, t):
        if t is None or t < self.t_thunk: return 0.0
        k = t - self.t_thunk
        return 0.45 * math.sin(math.pi * k / 0.5) * math.exp(-k * 1.8)

    def plan(self, t, colour):
        self.t_in, self.c_in = t, colour; S = self.S
        self.inb = Motion(t, 0, S).roll(62 - BR - 1, S, V)
        self.t_fire = self.inb.t + 0.08; self.t_thunk = self.t_fire + 0.32
        self.rest_u = self.BU + 3 + BR
        self.out = Motion(self.t_thunk + 0.02, self.rest_u, S).roll(SW, S, V * 1.3); self.t_out = self.out.t
        return self.t_out, self.colour

    def draw(self, fx, t):
        S = self.S; a = self.angle(t); hy = S + self.HY
        on = lambda r: (self.BU + r * math.sin(a), hy + r * math.cos(a))
        bu, by = on(26); ku, ky = on(self.KL)
        fx.group()
        fx.line(self.X(self.BU), hy, self.X(bu), by - 22, 2, (90, 80, 70))
        fx.line(self.X(on(46)[0]), on(46)[1], self.X(ku), ky, 4, WOOD_LO)
        for r, c in ((22, (30, 30, 34)), (18, (236, 224, 190)), (13, (200, 50, 50)), (9, (236, 224, 190)), (5, (40, 140, 70)), (2, (200, 50, 50))):
            fx.dot(self.X(bu), by, r, c)
        # the dart: on the launcher, flying, or stuck in the board
        if t is None or t < self.t_fire: tip = (92.0, S - 30.0)
        elif t < self.t_thunk:
            k = (t - self.t_fire) / (self.t_thunk - self.t_fire)
            tip = (92 + (bu - 2 - 92) * k, S - 30 + (by - S + 30) * k - 14 * math.sin(math.pi * k))
        else: tip = (bu - 2, by)
        fx.group(); tu, ty = tip
        fx.line(self.X(tu - 26), ty, self.X(tu - 4), ty, 2, (230, 200, 60)); fx.line(self.X(tu - 4), ty, self.X(tu), ty, 1.4, (190, 190, 196))
        fx.poly([(self.X(tu - 26), ty), (self.X(tu - 31), ty - 6), (self.X(tu - 20), ty)], (220, 50, 50))
        fx.poly([(self.X(tu - 26), ty), (self.X(tu - 31), ty + 6), (self.X(tu - 20), ty)], (220, 50, 50))
        push = 0.0 if t is None or t < self.inb.t else 5.0
        fx.group(); fx.line(self.X(55 + push), S - 2, self.X(62), S - 2, 3, (200, 60, 50))
        if t is not None and t >= self.t_in: self.ball(fx, self.inb.at(t), self.c_in)
        if t is None or t < self.t_out: self.ball(fx, (self.out.at(t) if t is not None else None) or (self.rest_u, S), self.colour)


class Candle(Item):
    title, say = "THE CANDLE", "The ball knocks the match, which lights the candle. The flame burns through the string, and down drops the ball!"
    build_say = "A match, a candle, and a ball in a net held up by a string. What if the string burns?"
    MU, CU, NU = 72, 100, 176

    def __init__(self, *a):
        super().__init__(*a); self.wax = self.rng.choice([(240, 120, 160), (120, 170, 240), (250, 230, 120), (150, 220, 160)])

    def yp(self, u): return self.S - 12 + (u - 150) * 12 / 90

    def static(self, d):
        S = self.S; self.plank(d, 0, S, 70, S); self.plank(d, 150, S - 12, SW, S)
        x = self.X(self.CU)
        d.line((x - 14, S + 37, x + 14, S + 37), fill=WOOD_LO, width=4); d.line((x, S + 39, x, S + 54), fill=METAL_LO, width=3)
        x0, x1 = sorted((self.X(self.CU - 6), self.X(self.CU + 6)))
        d.rectangle((x0, S + 2, x1, S + 35), fill=self.wax); d.line((x0 + 2, S + 4, x0 + 2, S + 33), fill=mix(self.wax, (255, 255, 255), 0.4), width=2)
        d.line((x, S + 2, x, S - 1), fill=(40, 40, 40), width=2)
        a, b = sorted((self.X(self.CU - 12), self.X(self.NU + 14)))
        d.line((a, S - 98, b, S - 98), fill=METAL, width=5)
        for u in (self.CU, self.NU):
            px = self.X(u); d.line((px, S - 98, px, S - 88), fill=METAL, width=2)
            d.ellipse((px - 7, S - 95, px + 7, S - 81), fill=METAL, outline=METAL_LO, width=2)
        d.line((self.X(self.CU), S - 95, self.X(self.NU), S - 95), fill=(120, 96, 70), width=2)
        hx = self.X(self.CU); d.ellipse((hx - 3, S - 25, hx + 3, S - 19), fill=METAL_LO)
        mx0, mx1 = sorted((self.X(68), self.X(78))); d.rectangle((mx0, S + 8, mx1, S + 16), fill=(200, 160, 110))

    def match_a(self, t):
        if t is None or t < self.t_hit: return math.radians(-12)
        return math.radians(-12 + 74 * ease((t - self.t_hit) / 0.3))

    def plan(self, t, colour):
        self.t_in, self.c_in = t, colour; S = self.S
        self.inb = Motion(t, 0, S).roll(self.MU - 3 - BR, S, V)
        self.t_hit = self.inb.t; self.t_lit = self.t_hit + 0.32; self.t_burn = self.t_lit + 1.5
        self.hang = (self.NU, S - 42)
        self.out = Motion(self.t_burn + 0.05, *self.hang).fly(lambda u, y: y >= self.yp(u)).roll(SW, S)
        self.t_land = self.out.segs[0][0] + self.out.segs[0][1]; self.t_out = self.out.t
        return self.t_out, self.colour

    def draw(self, fx, t):
        S = self.S; now = self.now if t is None else t
        a = self.match_a(t); bx, by = self.X(self.MU), S + 10
        hu, hy = self.MU + 26 * math.sin(a), S + 10 - 26 * math.cos(a)
        fx.group(); fx.line(bx, by, self.X(hu), hy, 2.4, (236, 206, 150))
        burnt = t is not None and t > self.t_lit + 0.9
        fx.dot(self.X(hu), hy, 3.2, (40, 36, 34) if burnt else (210, 40, 40))
        if t is not None and self.t_hit + 0.12 < t < self.t_lit + 0.9: fx.group(); flame(fx, self.X(hu), hy - 2, 5, now)
        if t is not None and t >= self.t_lit:
            fx.group(); burning = t < self.t_burn + 0.3
            flame(fx, self.X(self.CU), S - 1, 9 if burning else 7, now)
        # the string: up from the hook, over the pulleys, down to the net
        fx.group(); cx = self.X(self.CU); nx = self.X(self.NU)
        if t is None or t < self.t_burn:
            fx.line(cx, S - 22, cx, S - 88, 1.6, (120, 96, 70)); fx.line(nx, S - 88, nx, S - 54, 1.6, (120, 96, 70))
            if t is not None and t > self.t_lit + 0.8:
                fx.shade(512); fx.dot(cx, S - 22, 2.6, (255, 150, 40)); fx.shade(256)
        elif t < self.t_burn + 0.15:
            k = (t - self.t_burn) / 0.15; fx.line(cx, S - 22 - 66 * k, cx, S - 88, 1.6, (120, 96, 70))
        if t is not None and t >= self.t_in: self.ball(fx, self.inb.at(t), self.c_in)
        if t is None or t < self.t_out:
            p = (self.out.at(t) if t is not None else None) or self.hang
            if t is None or t < self.t_land:
                x, y = self.X(p[0]), p[1]; fx.group()
                fx.line(x, y - 12, x - BR, y, 1, (90, 70, 50)); fx.line(x, y - 12, x + BR, y, 1, (90, 70, 50)); fx.line(x, y - 12, x, y + BR, 1, (90, 70, 50))
            self.ball(fx, p, self.colour)
            if t is None or t < self.t_land:
                x, y = self.X(p[0]), p[1]
                fx.line(x - BR, y + 2, x + BR, y + 2, 1, (90, 70, 50)); fx.line(x - 6, y + 6, x + 6, y + 6, 1, (90, 70, 50))


class RcCar(Item):
    title, say = "THE RC CAR", "The ball lands on the remote's button. The radio car zooms off, pops a wheelie, and bumps the next ball!"
    build_say = "A remote control on a ledge, and a radio-controlled car waiting for it."
    CU0, LEN, T = 86, 46, 0.9

    def __init__(self, *a):
        super().__init__(*a); self.body = self.rng.choice([(40, 180, 90), (230, 70, 160), (250, 140, 20), (60, 90, 220)])

    def static(self, d):
        S = self.S; self.plank(d, 0, S, 40, S); self.plank(d, 42, S + 24, 76, S + 24); self.plank(d, 80, S, SW, S)
        x0, x1 = sorted((self.X(46), self.X(72)))
        d.rounded_rectangle((x0, S + 24, x1, S + 35), radius=3, fill=(60, 64, 76))
        d.line((self.X(68), S + 24, self.X(68), S + 2), fill=(40, 40, 46), width=2); d.ellipse((self.X(68) - 2, S, self.X(68) + 2, S + 4), fill=(40, 40, 46))

    def plan(self, t, colour):
        self.t_in, self.c_in = t, colour; S = self.S
        self.inb = Motion(t, 0, S).roll(40, S, V).fly(lambda u, y: y >= S + 23 - BR)
        self.t_press = self.inb.t; self.t_go = self.t_press + 0.25
        self.rest_u = 214; self.D = self.rest_u - BR - 1 - (self.CU0 + self.LEN)
        self.out = Motion(self.t_go + self.T, self.rest_u, S).roll(SW, S, V * 1.4); self.t_out = self.out.t
        return self.t_out, self.colour

    def draw(self, fx, t):
        S = self.S
        pressed = t is not None and t >= self.t_press
        fx.group(); fx.ell(self.X(58), S + 23, 4, 1.5 if pressed else 3, (220, 40, 40))
        if pressed and t < self.t_press + 0.9:
            fx.group(); fx.shade(512)
            for i in range(3):
                k = ((t - self.t_press) * 2.2 - i * 0.3)
                if 0 < k < 1: fx.alpha(int(200 * (1 - k))); fx.ring(self.X(68), S + 2, 4 + 26 * k, 1.6, (90, 200, 250))
            fx.alpha(256); fx.shade(256)
        x = 0.0; p = 0.0
        if t is not None and t > self.t_go:
            k = (t - self.t_go) / self.T; x = self.D * min(1.0, k * k)
            p = -0.32 * math.sin(math.pi * min(1.0, k / 0.7)) if k < 0.7 else 0.0
        ru = self.CU0 + 9 + x; ay = S + 5
        body = [(-9, -4), (40, -2), (40, -8), (28, -13), (6, -15), (-9, -12)]
        fx.group()
        self.rpoly(fx, ru, ay, body, p, self.body)
        self.rpoly(fx, ru, ay, [(10, -14), (24, -13), (19, -20), (13, -20)], p, (190, 226, 250))
        self.rpoly(fx, ru, ay, [(-9, -12), (-4, -12), (-6, -20), (-12, -20)], p, mix(self.body, (0, 0, 0), 0.3))
        au, ayy = arm_pt(ru, ay, -6, p, 15)
        wob = 0.25 * math.sin((t or self.now) * 14) if x > 0 else 0.05 * math.sin(self.now * 2)
        fx.line(self.X(au), ayy, self.X(au - 6 + 20 * math.sin(wob - 0.3)), ayy - 20, 1.2, (40, 40, 46))
        spin = x / 7
        for s in (0, 32):
            wu, wy = arm_pt(ru, ay, s, p)
            fx.dot(self.X(wu), wy, 7, (34, 34, 40)); fx.dot(self.X(wu), wy, 3, (210, 210, 216))
            fx.line(self.X(wu) - 5 * math.cos(spin), wy - 5 * math.sin(spin), self.X(wu) + 5 * math.cos(spin), wy + 5 * math.sin(spin), 1.3, (150, 150, 156))
        if t is not None and t >= self.t_in: self.ball(fx, self.inb.at(t), self.c_in)
        if t is None or t < self.t_out: self.ball(fx, (self.out.at(t) if t is not None else None) or (self.rest_u, S), self.colour)


class BalloonPop(Item):
    title, say = "THE BALLOON", "The ball trips the lever, the pin swings down… POP! goes the balloon, and the next ball rolls free."
    build_say = "A balloon holding back a ball, and a pin on a swinging arm. Uh-oh…"
    PU, L, TH0, TRIP, SWING, BU = 194, 62, math.radians(-70), 100, 0.45, 194

    def __init__(self, *a):
        super().__init__(*a); self.skin = self.rng.choice([(230, 50, 70), (60, 140, 230), (250, 170, 30), (150, 80, 210)])
        self.shreds = [(self.rng.uniform(-1, 1), self.rng.uniform(-1.4, -0.4)) for _ in range(6)]

    def yp(self, u): return self.S - 12 + (u - 140) * 12 / 100

    def static(self, d):
        S = self.S; self.plank(d, 0, S, 124, S); self.plank(d, 140, S - 12, SW, S)
        py = S - 84
        d.line((self.X(self.PU), py, self.X(self.PU), py - 12), fill=METAL, width=4)
        d.line((self.X(self.PU), py - 12, self.X(230), py - 12), fill=METAL, width=4)
        d.line((self.X(230), py - 14, self.X(230), S + 20), fill=(196, 200, 204), width=4)
        self.pivot(d, self.PU, py, 5)

    def theta(self, t):
        if t is None or t < self.t_rel: return self.TH0
        k = t - self.t_rel
        if k < self.SWING: return self.TH0 * math.cos(math.pi / 2 * k / self.SWING)
        k -= self.SWING
        return math.radians(14) * math.sin(math.pi * k / 0.6) * math.exp(-k * 1.6)

    def plan(self, t, colour):
        self.t_in, self.c_in = t, colour; S = self.S
        self.inb = Motion(t, 0, S).roll(self.TRIP - BR - 2, S, V)
        self.t_hit = self.inb.t; self.t_rel = self.t_hit + 0.15
        self.t_pop = self.t_rel + self.SWING * 2 / math.pi * math.acos(-0.6 / self.TH0)
        self.bc = (self.BU, self.yp(self.BU) + BR + 4 - 15)
        self.rest = (172, self.yp(172))
        self.out = Motion(self.t_pop + 0.05, *self.rest).roll(SW, S, 0.0); self.t_out = self.out.t
        return self.t_out, self.colour

    def draw(self, fx, t):
        S = self.S; th = self.theta(t); px, py = self.X(self.PU), S - 84
        eu, ey = self.PU + self.L * math.sin(th), py + self.L * math.cos(th)
        tu, ty = self.PU + (self.L + 12) * math.sin(th), py + (self.L + 12) * math.cos(th)
        fx.group(); fx.line(px, py, self.X(eu), ey, 4, WOOD_LO); fx.line(self.X(eu), ey, self.X(tu), ty, 1.4, (200, 204, 214)); fx.dot(self.X(eu), ey, 3.4, (230, 60, 60))
        trip = 0.0 if t is None or t < self.t_hit else math.radians(60) * ease((t - self.t_hit) / 0.15)
        fx.group(); self.rpoly(fx, self.TRIP, S + BR + 3, [(-2, 0), (2, 0), (2, -20), (-2, -20)], trip, (200, 70, 60))
        if t is None or t < self.t_rel:
            qu, qy = self.TRIP + 20 * math.sin(trip), S + BR + 3 - 20 * math.cos(trip)
            fx.line(self.X(qu), qy, self.X(eu), ey, 1.2, (110, 96, 80))
        bu, by = self.bc; bx = self.X(bu)
        if t is None or t < self.t_pop:
            fx.group(); wob = 0.6 * math.sin(self.now * 2.1)
            fx.line(bx, by + 15, self.X(bu - 6), S + 6, 1, (90, 90, 90))
            fx.ell(bx, by + wob, 13, 15, self.skin); fx.ell(bx - 4, by - 6 + wob, 3, 5, mix(self.skin, (255, 255, 255), 0.5), -0.4)
            fx.poly([(bx - 3, by + 17 + wob), (bx + 3, by + 17 + wob), (bx, by + 13 + wob)], mix(self.skin, (0, 0, 0), 0.2))
        elif t < self.t_pop + 0.5:
            k = (t - self.t_pop) / 0.5; fx.group(); fx.shade(512)
            for i in range(8):
                a = i * math.pi / 4; r0, r1 = 10 + 14 * k, 18 + 18 * k
                fx.alpha(int(255 * (1 - k))); fx.line(bx + r0 * math.cos(a), by + r0 * math.sin(a), bx + r1 * math.cos(a), by + r1 * math.sin(a), 2, (250, 230, 120))
            fx.alpha(256); fx.shade(256)
            for vx, vy in self.shreds:
                fx.dot(bx + vx * 40 * k, by + vy * 50 * k + 120 * k * k, 2.5, self.skin)
        if t is not None and t >= self.t_in: self.ball(fx, self.inb.at(t), self.c_in)
        if t is None or t < self.t_out: self.ball(fx, (self.out.at(t) if t is not None else None) or self.rest, self.colour)


class Rocket(Item):
    title, say = "THE BALLOON ROCKET", "The ball opens the clip, and WHOOSH! The balloon rockets along its string and knocks the gate open."
    build_say = "A blown-up balloon on a string, held shut by a clip, and a gate."
    GU, GY, GL, B0, B1, T = 204, -72, 77, 92, 186, 0.7

    def __init__(self, *a):
        super().__init__(*a); self.skin = self.rng.choice([(240, 90, 150), (90, 200, 120), (250, 200, 40), (90, 160, 240)])

    def yp(self, u): return self.S - 12 + (u - 150) * 12 / 90

    def static(self, d):
        S = self.S; self.plank(d, 0, S, 80, S); self.plank(d, 150, S - 12, SW, S)
        for u in (40, 232): d.line((self.X(u), S - 62, self.X(u), S + 20), fill=(196, 200, 204), width=4)
        d.line((self.X(40), S - 56, self.X(232), S - 56), fill=(150, 130, 100), width=1)
        d.line((self.X(232), S + self.GY, self.X(self.GU), S + self.GY), fill=METAL, width=4)
        self.pivot(d, self.GU, S + self.GY)

    def gate_a(self, t):
        if t is None or t < self.t_gate: return 0.0
        return math.radians(50) * ease((t - self.t_gate) / 0.25)

    def plan(self, t, colour):
        self.t_in, self.c_in = t, colour; S = self.S
        self.inb = Motion(t, 0, S).roll(58 - BR - 2, S, V)
        self.t_hit = self.inb.t; self.t_go = self.t_hit + 0.2; self.t_gate = self.t_go + self.T
        self.rest = (192, self.yp(192))
        self.out = Motion(self.t_gate + 0.12, *self.rest).roll(SW, S, 0.0); self.t_out = self.out.t
        return self.t_out, self.colour

    def draw(self, fx, t):
        S = self.S; a = self.gate_a(t); gy = S + self.GY
        fx.group(); fx.line(self.X(self.GU), gy, self.X(self.GU + self.GL * math.sin(a)), gy + self.GL * math.cos(a), 4, (200, 70, 60))
        trip = 0.0 if t is None or t < self.t_hit else math.radians(60) * ease((t - self.t_hit) / 0.15)
        fx.group(); self.rpoly(fx, 58, S + BR + 3, [(-2, 0), (2, 0), (2, -18), (-2, -18)], trip, (200, 70, 60))
        k = 0.0 if t is None or t < self.t_go else min(1.0, ((t - self.t_go) / self.T) ** 2)
        bu = self.B0 + (self.B1 - self.B0) * k
        sag = 0.0 if t is None or t < self.t_gate else ease((t - self.t_gate) / 1.0)
        rx, ry = 22 - 7 * k - 5 * sag, 13 - 3 * k - 3 * sag; by = S - 40 + 4 * sag
        fx.group(); bx = self.X(bu)
        fx.line(self.X(bu - 9), S - 56, self.X(bu + 9), S - 56, 3, (240, 240, 240))
        fx.line(self.X(bu - 5), S - 55, self.X(bu - 5), by - ry + 2, 1, (180, 180, 180)); fx.line(self.X(bu + 5), S - 55, self.X(bu + 5), by - ry + 2, 1, (180, 180, 180))
        fx.ell(bx, by, rx, ry, self.skin); fx.ell(self.X(bu + 6), by - 5, 5, 3, mix(self.skin, (255, 255, 255), 0.5))
        nu = bu - rx
        fx.poly([(self.X(nu + 2), by - 3), (self.X(nu + 2), by + 3), (self.X(nu - 5), by)], mix(self.skin, (0, 0, 0), 0.2))
        if t is None or t < self.t_go:
            fx.poly([(self.X(nu - 7), by - 5), (self.X(nu - 3), by - 5), (self.X(nu - 3), by + 5), (self.X(nu - 7), by + 5)], (60, 60, 70))
            qu, qy = 58 + 18 * math.sin(trip), S + BR + 3 - 18 * math.cos(trip)
            fx.line(self.X(qu), qy, self.X(nu - 5), by + 5, 1.1, (110, 96, 80))
        elif t < self.t_gate + 0.4:
            fx.group(); fx.shade(512)
            for i in range(4):
                q = ((t - self.t_go) * 3 + i / 4) % 1
                fx.alpha(int(150 * (1 - q))); fx.dot(self.X(nu - 6 - 26 * q), by + (i - 1.5) * 3 * q, 2 + 3 * q, (250, 250, 255))
            fx.alpha(256); fx.shade(256)
        if t is not None and t >= self.t_in: self.ball(fx, self.inb.at(t), self.c_in)
        if t is None or t < self.t_out: self.ball(fx, (self.out.at(t) if t is not None else None) or self.rest, self.colour)


class Duck(Item):
    title, say = "THE RUBBER DUCK", "The ball tips the jug, water fills the tub, and up floats the duck, lifting the next ball to the top!"
    build_say = "A jug of water, an empty tub, and a rubber duck with a ball on its back."
    JU, TU0, TU1, DU, LOW, HIGH = 80, 92, 176, 132, 56, 14

    def static(self, d):
        S = self.S; self.plank(d, 0, S, 80, S); self.plank(d, 178, S, SW, S)
        a, b = self.X(self.TU0), self.X(self.TU1)
        d.line([(a, S + 12), (a, S + 64), (b, S + 64), (b, S + 12)], fill=(150, 170, 190), width=4)
        for u in (self.TU0 + 8, self.TU1 - 8): d.line((self.X(u), S + 64, self.X(u), S + 72), fill=METAL_LO, width=3)

    def level(self, t):
        if t is None or t < self.t_fill: return self.S + self.LOW
        return self.S + self.LOW - (self.LOW - self.HIGH) * ease((t - self.t_fill) / 2.4)

    def jug_a(self, t):
        if t is None or t < self.t_hit: return 0.0
        return math.radians(100) * ease((t - self.t_hit) / 0.5)

    def plan(self, t, colour):
        self.t_in, self.c_in = t, colour; S = self.S
        self.inb = Motion(t, 0, S).roll(self.JU - 24 - BR - 1, S, V)
        self.t_hit = self.inb.t; self.t_fill = self.t_hit + 0.5
        self.t_up = self.t_fill + 2.4 * ease_inv((self.LOW - 19) / (self.LOW - self.HIGH))
        self.out = Motion(self.t_up, self.DU + 6, S).roll(SW, S, V * 0.9); self.t_out = self.out.t
        return self.t_out, self.colour

    def draw(self, fx, t):
        S = self.S; a = self.jug_a(t); lv = self.level(t)
        fx.group()
        self.rpoly(fx, self.JU, S + 12, [(-24, 0), (0, 0), (0, -30), (-24, -30)], a, (226, 232, 240))
        self.rpoly(fx, self.JU, S + 12, [(0, -30), (6, -34), (0, -24)], a, (226, 232, 240))
        self.rpoly(fx, self.JU, S + 12, [(-24, -24), (-29, -22), (-29, -10), (-24, -8)], a, (200, 206, 216))
        if a < 0.3: self.rpoly(fx, self.JU, S + 12, [(-22, -2), (-2, -2), (-2, -20), (-22, -20)], a, (110, 170, 235))
        if t is not None and self.t_hit + 0.35 < t < self.t_fill + 2.2:
            su, sy = self.JU + 4 * math.cos(a) + 32 * math.sin(a), S + 12 + 4 * math.sin(a) - 32 * math.cos(a)
            fx.alpha(200); fx.line(self.X(su), sy, self.X(su), lv, 3.5, (110, 170, 235)); fx.alpha(256)
        fx.group(); fx.alpha(180)
        fx.poly([(self.X(self.TU0 + 2), lv), (self.X(self.TU1 - 2), lv), (self.X(self.TU1 - 2), S + 62), (self.X(self.TU0 + 2), S + 62)], (110, 170, 235))
        fx.alpha(256)
        bob = 1.2 * math.sin(self.now * 2.4) if t is not None and t > self.t_fill else 0.0
        dy = lv - 3 + bob; du = self.DU
        fx.ell(self.X(du), dy, 17, 9, (250, 214, 60)); fx.poly([(self.X(du + 14), dy - 4), (self.X(du + 22), dy - 9), (self.X(du + 16), dy + 2)], (250, 214, 60))
        fx.dot(self.X(du - 12), dy - 12, 7.5, (250, 214, 60)); fx.ell(self.X(du - 20), dy - 11, 4.5, 2.4, (240, 130, 30)); fx.dot(self.X(du - 14), dy - 14, 1.5, (20, 20, 20))
        if t is not None and t >= self.t_in: self.ball(fx, self.inb.at(t), self.c_in)
        if t is None or t < self.t_out:
            p = self.out.at(t) if t is not None and t >= self.t_up else (du + 6, dy - 16)
            self.ball(fx, p, self.colour)


class Mousetrap(Item):
    title, say = "THE MOUSETRAP", "The ball nudges the cheese, and SNAP! The mousetrap flips over and flicks the next ball away."
    build_say = "A mousetrap, all set, with a bit of cheese on it. Careful!"
    PU, BL = 106, 26

    def static(self, d):
        S = self.S; self.plank(d, 0, S, SW, S)
        x0, x1 = sorted((self.X(58), self.X(132)))
        d.rectangle((x0, S + 4, x1, S + 10), fill=(214, 176, 120), outline=(170, 130, 80))
        x0, x1 = sorted((self.X(62), self.X(76))); d.rectangle((x0, S + 2, x1, S + 4), fill=METAL)
        x = self.X(self.PU); d.ellipse((x - 5, S - 2, x + 5, S + 8), outline=(140, 146, 156), width=2)

    def phi(self, t):
        if t is None or t < self.t_snap: return math.pi
        return math.pi * (1 - min(1.0, ((t - self.t_snap) / 0.1) ** 1.5))

    def plan(self, t, colour):
        self.t_in, self.c_in = t, colour; S = self.S
        self.inb = Motion(t, 0, S).roll(63 - BR, S, V)
        self.t_snap = self.inb.t + 0.05
        self.rest_u = 136
        self.out = Motion(self.t_snap + 0.091, self.rest_u, S).roll(SW, S, V * 1.6); self.t_out = self.out.t
        return self.t_out, self.colour

    def draw(self, fx, t):
        S = self.S; f = self.phi(t)
        eu, ey = self.PU + self.BL * math.cos(f), S + 3 - self.BL * math.sin(f)
        fx.group(); fx.line(self.X(self.PU), S + 3, self.X(eu), ey, 2.6, (190, 196, 206))
        bu, by = self.PU + self.BL * math.cos(f) * 0.96, ey
        fx.line(self.X(eu), ey - 2, self.X(eu), ey + 2, 2.6, (190, 196, 206))
        hop = 0.0
        if t is not None and t > self.t_snap: k = (t - self.t_snap) / 0.45; hop = 26 * math.sin(math.pi * k) if k < 1 else 0.0
        fx.group(); fx.poly([(self.X(64), S + 2 - hop), (self.X(76), S + 2 - hop), (self.X(76), S - 7 - hop)], (250, 210, 60))
        fx.dot(self.X(72), S - 1 - hop, 1.3, (220, 170, 40))
        if t is not None and t >= self.t_in: self.ball(fx, self.inb.at(t), self.c_in)
        if t is None or t < self.t_out: self.ball(fx, (self.out.at(t) if t is not None else None) or (self.rest_u, S), self.colour)


class Catapult(Item):
    title, say = "THE CATAPULT", "The ball pushes the heavy weight off its shelf. CLONK! It lands on the catapult, and the next ball flies!"
    build_say = "A heavy weight on a shelf, and a catapult with a ball in its spoon."
    PU, PY, SA, LA, A0, A1 = 130, 44, 30, 74, math.radians(15), math.radians(-38)

    def static(self, d):
        S = self.S; self.plank(d, 0, S, 92, S); self.plank(d, 210, S, SW, S)
        x, y = self.X(self.PU), S + self.PY
        d.polygon([(x, y), (x - 12, S + 68), (x + 12, S + 68)], fill=METAL)
        su, sy = arm_pt(self.PU, S + self.PY, 46, self.A1, 8)
        d.line((x, y, self.X(su), sy - 4), fill=METAL_LO, width=3)
        d.ellipse((self.X(su) - 5, sy - 9, self.X(su) + 5, sy + 1), fill=(60, 60, 66))
        self.pivot(d, self.PU, y)

    def angle(self, t):
        if t is None or t < self.t_clonk: return self.A0
        return self.A0 + (self.A1 - self.A0) * min(1.0, ((t - self.t_clonk) / 0.12) ** 1.5)

    def plan(self, t, colour):
        self.t_in, self.c_in = t, colour; S = self.S; PY = S + self.PY
        self.inb = Motion(t, 0, S).roll(70 - BR - 1, S, V)
        self.t_push = self.inb.t
        self.inb.path(0.3, lambda tau, u0=self.inb.u: (u0 + 13 * tau / 0.3, S))
        arm_top = lambda u: PY + (u - self.PU) * math.tan(self.A0) - 3 / math.cos(self.A0)
        self.w = Motion(self.t_push + 0.3, 94, S + 1, 45.0, 0.0).fly(lambda u, y: y + 11 >= arm_top(u))
        self.t_clonk = self.w.t; self.ws = (self.w.u - self.PU) / math.cos(self.A0)
        self.t_go = self.t_clonk + 0.08
        u0, y0 = arm_pt(self.PU, PY, self.LA - 5, self.angle(self.t_go), BR + 4)
        vu, vy = throw_to(u0, y0, 226, S, S - 96)
        self.out = Motion(self.t_go, u0, y0).fly(lambda u, y: u > 210 and y >= S, vu, vy).roll(SW, S, V); self.t_out = self.out.t
        return self.t_out, self.colour

    def draw(self, fx, t):
        S = self.S; PY = S + self.PY; a = self.angle(t)
        fx.group()
        self.rpoly(fx, self.PU, PY, [(-self.SA, -3), (self.LA, -3), (self.LA, 2), (-self.SA, 2)], a, WOOD)
        for s in (self.LA - 14, self.LA):
            self.rpoly(fx, self.PU, PY, [(s - 2, -2), (s + 2, -2), (s + 2, -10), (s - 2, -10)], a, WOOD_LO)
        # the weight: on its shelf, pushed, falling, then riding the arm down
        if t is None or t < self.t_push: wu, wy, wa = 81.0, S + 1.0, 0.0
        elif t < self.t_push + 0.3: wu, wy, wa = 81 + 13 * (t - self.t_push) / 0.3, S + 1.0, 0.0
        elif t < self.t_clonk: (wu, wy), wa = self.w.at(t), 0.0
        else: (wu, wy), wa = arm_pt(self.PU, PY, self.ws, a, 14), a - self.A0
        fx.group()
        self.rpoly(fx, wu, wy, rect(22, 22), wa, (70, 74, 84)); self.rpoly(fx, wu, wy, rect(16, 5), wa, (230, 230, 236))
        if t is not None and t >= self.t_in: self.ball(fx, self.inb.at(t), self.c_in)
        if t is None or t < self.t_go: self.ball(fx, arm_pt(self.PU, PY, self.LA - 5, a, BR + 4), self.colour)
        elif t < self.t_out: self.ball(fx, self.out.at(t), self.colour)


class Xylophone(Item):
    title, say = "THE XYLOPHONE", "Ding, dong, ding! The ball bounces down the xylophone, lands on the spring, and… BOING! Up it goes."
    build_say = "A xylophone like a staircase, and a big spring at the bottom."
    KEYS, SU = 6, 180
    COLS = [(230, 60, 60), (250, 140, 40), (250, 210, 40), (70, 180, 80), (60, 130, 230), (150, 80, 210)]

    def ku(self, i): return 46 + 19 * i
    def ky(self, i): return self.S + 9 * (i + 1)

    def static(self, d):
        S = self.S; self.plank(d, 0, S, 30, S); self.plank(d, 206, S, SW, S)
        d.line((self.X(self.ku(0) - 10), self.ky(0) + BR + 9, self.X(self.ku(5) + 10), self.ky(5) + BR + 9), fill=WOOD_LO, width=4)
        x = self.X(self.SU); d.rectangle((x - 12, S + 68, x + 12, S + 72), fill=METAL_LO)

    def plan(self, t, colour):
        self.t_in, self.c_in = t, colour; S = self.S; self.hits = []
        m = Motion(t, 0, S).roll(30, S, V).fly(lambda u, y: y >= self.ky(0) and u >= self.ku(0) - 9)
        self.hits.append(m.t)
        for i in range(1, self.KEYS):
            vu, vy = throw_to(m.u, m.y, self.ku(i), self.ky(i), m.y - 10)
            m.fly(lambda u, y, i=i: u >= self.ku(i) - 3 and y >= self.ky(i), vu, vy); self.hits.append(m.t)
        vu, vy = throw_to(m.u, m.y, self.SU, S + 44, m.y - 12)
        m.fly(lambda u, y: u >= self.SU - 2 and y >= S + 44, vu, vy)
        self.t_spring = m.t; su = m.u
        m.path(0.12, lambda tau, su=su: (su, S + 44 + 8 * math.sin(math.pi * tau / 0.12)))
        vu, vy = throw_to(su, S + 44, 226, S, S - 56)
        m.fly(lambda u, y: u > 206 and y >= S, vu, vy).roll(SW, S, V)
        self.m = m; self.t_out = m.t
        return self.t_out, colour

    def draw(self, fx, t):
        S = self.S
        for i in range(self.KEYS):
            since = (t - self.hits[i]) if t is not None else -1
            dip = 2.5 if 0 <= since < 0.12 else 0.0; c = self.COLS[i]
            if 0 <= since < 0.4: c = mix(c, (255, 255, 255), 0.5 * (1 - since / 0.4))
            u, y = self.ku(i), self.ky(i) + BR + 1 + dip; w = 9 - i * 0.6
            fx.group(); fx.poly([(self.X(u - w), y), (self.X(u + w), y), (self.X(u + w), y + 5), (self.X(u - w), y + 5)], c)
            fx.dot(self.X(u - w + 3), y + 2.5, 1.2, (240, 240, 240)); fx.dot(self.X(u + w - 3), y + 2.5, 1.2, (240, 240, 240))
            if 0 <= since < 0.9:
                k = since / 0.9; nx, ny = self.X(u + 4), y - 18 - 34 * k
                fx.group(); fx.alpha(int(255 * (1 - k)))
                fx.ell(nx, ny, 3.6, 2.6, mix(self.COLS[i], (0, 0, 0), 0.2), -0.4); fx.line(nx + 3, ny, nx + 3, ny - 11, 1.4, mix(self.COLS[i], (0, 0, 0), 0.2))
                fx.alpha(256)
        comp = 0.0
        if t is not None and self.t_spring <= t < self.t_spring + 0.12: comp = 8 * math.sin(math.pi * (t - self.t_spring) / 0.12)
        top = S + 53 + comp; x = self.X(self.SU); n = 6
        fx.group()
        for i in range(n):
            y0 = S + 68 - (S + 68 - top) * i / n; y1 = S + 68 - (S + 68 - top) * (i + 1) / n
            fx.line(x - 9 if i % 2 == 0 else x + 9, y0, x + 9 if i % 2 == 0 else x - 9, y1, 2, (130, 140, 154))
        fx.poly([(x - 11, top - 3), (x + 11, top - 3), (x + 11, top + 1), (x - 11, top + 1)], (200, 60, 60))
        if t is not None and self.t_in <= t < self.t_out: self.ball(fx, self.m.at(t), self.c_in)


class Sailboat(Item):
    title, say = "THE SAILBOAT", "The ball presses the button, the fan blows, and the little boat sails across and knocks over the post!"
    build_say = "A fan, a boat on a trough of water, and a post standing next to the ball."
    FU, B0, B1, T, PU = 74, 112, 177, 2.0, 203

    def __init__(self, *a):
        super().__init__(*a); self.hull = self.rng.choice([(200, 60, 50), (40, 110, 200), (240, 170, 40)])

    def static(self, d):
        S = self.S; self.plank(d, 0, S, 64, S); self.plank(d, 196, S, SW, S)
        x0, x1 = sorted((self.X(50), self.X(62))); d.rounded_rectangle((x0, S - 10, x1, S + 10), radius=2, fill=(236, 236, 230), outline=(150, 150, 150))
        fx = self.X(self.FU); d.line((fx, S + 26, fx, S + 50), fill=METAL_LO, width=3); d.line((fx - 8, S + 50, fx + 8, S + 50), fill=METAL_LO, width=3)
        d.ellipse((fx - 14, S, fx + 14, S + 28), outline=(110, 116, 130), width=2)
        d.line([(self.X(56), S + 10), (self.X(56), S + 40), (fx, S + 40)], fill=(60, 60, 70), width=2)
        a, b = sorted((self.X(84), self.X(196)))
        d.rectangle((a, S + 30, b, S + 47), fill=(150, 200, 236)); d.line([(a, S + 20), (a, S + 48), (b, S + 48), (b, S + 20)], fill=(150, 170, 190), width=4)

    def plan(self, t, colour):
        self.t_in, self.c_in = t, colour; S = self.S
        self.inb = Motion(t, 0, S).roll(47 - BR, S, V)
        self.t_press = self.inb.t; self.t_sail = self.t_press + 0.5; self.t_post = self.t_sail + self.T
        self.rest_u = 222
        self.out = Motion(self.t_post + 0.13, self.rest_u, S).roll(SW, S, V * 1.2); self.t_out = self.out.t
        return self.t_out, self.colour

    def draw(self, fx, t):
        S = self.S
        pressed = t is not None and t >= self.t_press
        fx.group(); fx.ell(self.X(48 if pressed else 46.5), S, 2, 3.5, (220, 40, 40))
        spin = (t - self.t_press) * 25 if pressed else 0.4
        x = self.X(self.FU); fx.group()
        fx.ell(x, S + 14, 2.6, 11, (150, 160, 176), spin); fx.ell(x, S + 14, 2.6, 11, (150, 160, 176), spin + math.pi / 2); fx.dot(x, S + 14, 2.5, (90, 96, 110))
        if pressed and t < self.t_post + 1:
            fx.group(); fx.alpha(110)
            for i, y in enumerate((S + 4, S + 13, S + 22)):
                q = ((t - self.t_press) * 1.4 + i * 0.33) % 1; u = 92 + 70 * q
                fx.line(self.X(u), y, self.X(u + 16), y, 1.4, (255, 255, 255))
            fx.alpha(256)
        k = 0.0 if t is None or t < self.t_sail else min(1.0, ((t - self.t_sail) / self.T) ** 2)
        bc = self.B0 + (self.B1 - self.B0) * k; by = 1.2 * math.sin(self.now * 2.2)
        fx.group()
        fx.poly([(self.X(bc - 18), S + 26 + by), (self.X(bc + 18), S + 26 + by), (self.X(bc + 12), S + 34 + by), (self.X(bc - 12), S + 34 + by)], self.hull)
        fx.line(self.X(bc + 8), S + 26 + by, self.X(bc + 8), S - 10 + by, 1.6, (110, 80, 50))
        fx.poly([(self.X(bc + 7), S - 8 + by), (self.X(bc + 7), S + 23 + by), (self.X(bc - 14), S + 23 + by)], (250, 250, 246))
        fx.poly([(self.X(bc + 8), S - 10 + by), (self.X(bc + 20), S - 7 + by), (self.X(bc + 8), S - 4 + by)], (230, 60, 60))
        pa = 0.0
        if t is not None and t > self.t_post: pa = min(math.radians(80), 1.4 * ((t - self.t_post) / 0.3) ** 2)
        fx.group(); self.rpoly(fx, self.PU, S + 9, [(-6, 0), (0, 0), (0, -42), (-6, -42)], pa, (90, 150, 90))
        if t is not None and t >= self.t_in: self.ball(fx, self.inb.at(t), self.c_in)
        if t is None or t < self.t_out: self.ball(fx, (self.out.at(t) if t is not None else None) or (self.rest_u, S), self.colour)


PARTS.update({"darts": Darts, "candle": Candle, "rccar": RcCar, "balloon": BalloonPop, "rocket": Rocket, "duck": Duck,
              "mousetrap": Mousetrap, "catapult": Catapult, "xylophone": Xylophone, "sailboat": Sailboat})
