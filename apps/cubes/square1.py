"""The Square-1: two layers of corners (60 degrees) and edges (30 degrees) that turn freely, and a slice
that turns the right half over (/); its turns change its shape.

Notation: (a,b) turns the top a twelfths clockwise (looking at it) and the bottom b twelfths clockwise
(looking at it); / turns the right half over. The puzzle: 24 slots of 30 degrees (the top's twelve,
clockwise from the back seen from above, then the bottom's, under them), each holding a piece (corners
fill two), and the middle's right half, square or flipped.

The method (tools/make_square1.py works out its tables: square1_tables.py):
1. Cube shape: a turn and a slash at a time, from whatever shape it's in (a table of every shape).
2. Corners apart: the white corners on top, the yellow underneath.
3. Edges apart, the same.
4. Corners in place.
5. Edges in place, and the middle square again.
"""
import math, random
import solve3

NAME = "Square-1"
# solved, as in the standard (WCA) notation: from here (1,0) / and (0,-1) / can go, and published
# algorithms work. Slot k spans azimuth 30k + 15 .. 30k + 45 as drawn (0 back, 90 right, seen from above),
# so the square's corners are at 45, 135...; the slice is the line through 15 and 195.
TOP0 = (0, 0, 8, 1, 1, 9, 2, 2, 10, 3, 3, 11)
BOT0 = (4, 4, 12, 5, 5, 13, 6, 6, 14, 7, 7, 15)
SOLVED = TOP0 + BOT0
H = 1 / 3                                                     # (the middle's half height)
SLASH_AZ = 105.0                                              # (the slice turns the right half about this)


def is_top_piece(p): return p in (0, 1, 2, 3, 8, 9, 10, 11)
def is_corner(p): return p < 8


def wrap(n):
    n %= 12
    return n - 12 if n > 6 else n


def parse(name):
    if name == "/": return None
    a, b = name.strip("()").split(",")
    return int(a), int(b)


def fmt(a, b): return "(%d,%d)" % (wrap(a), wrap(b))


def invert(name):
    if name == "/": return "/"
    a, b = parse(name); return fmt(-a, -b)


def is_rotation(m): return False


def simplify(moves):
    out = []
    for m in moves:
        if m == "/":
            if out and out[-1] == "/": out.pop()
            else: out.append(m)
            continue
        a, b = parse(m)
        if out and out[-1] != "/":
            a0, b0 = parse(out.pop()); a, b = a + a0, b + b0
        if wrap(a) or wrap(b): out.append(fmt(a, b))
    return out


def kinds(layer):
    """A layer's shape: e (an edge), C c (a corner's first and second slot, clockwise)."""
    out = []
    for k in range(12):
        p = layer[k]
        if not is_corner(p): out.append("e")
        else: out.append("C" if layer[(k + 1) % 12] == p else "c")
    return "".join(out)


def rot(seq, r):
    """A layer's slots turned r twelfths clockwise (seen from above)."""
    r %= 12
    return seq[-r:] + seq[:-r] if r else seq


def slash_ok(top, bot):
    return top[11] != top[0] and top[5] != top[6] and bot[11] != bot[0] and bot[5] != bot[6]


CUBE = None                                                   # (a square layer, lined up: below)


class Move:
    def __init__(self, name):
        self.name = name; self.ab = parse(name)


class Square1:
    kind = "square1"

    def __init__(self, s=None, mid=0):
        self.s = tuple(s or SOLVED); self.mid = mid

    def copy(self): return Square1(self.s, self.mid)
    def move(self, name): return Move(name)
    def top(self): return self.s[:12]
    def bot(self): return self.s[12:]

    def apply(self, mv):
        if isinstance(mv, str):
            for m in mv.split(): self.apply(Move(m))
            return self
        top, bot = self.top(), self.bot()
        if mv.ab is None:
            if not slash_ok(top, bot): raise ValueError("square1: / across a piece")
            nt = tuple(bot[5 - k] for k in range(6)) + top[6:]
            nb = tuple(top[5 - k] for k in range(6)) + bot[6:]
            self.s = nt + nb; self.mid ^= 1
        else:
            a, b = mv.ab
            self.s = rot(top, a) + rot(bot, -b)
        return self

    def colours(self): return self.s

    def solved(self): return self.s == SOLVED and self.mid == 0

    def cube_shape(self): return kinds(self.top()) == CUBE and kinds(self.bot()) == CUBE

    def parts(self, mv):
        """A move as turns one at a time (for showing): (a,b) is the top's turn then the bottom's."""
        if mv.ab is None or 0 in mv.ab: return [mv]
        a, b = mv.ab
        return [Move(fmt(a, 0)), Move(fmt(0, b))]

    def turn_spec(self, mv):
        if mv.ab is None:
            t = math.radians(SLASH_AZ)
            return (math.sin(t), 0.0, -math.cos(t)), 0.02, 9.0, math.pi
        a, b = mv.ab
        if b == 0: return (0.0, 1.0, 0.0), 0.5 * H + 0.2, 9.0, -a * math.pi / 6
        if a == 0: return (0.0, -1.0, 0.0), 0.5 * H + 0.2, 9.0, -b * math.pi / 6
        raise ValueError("square1: one layer at a time (parts)")


def describe(m):
    if m == "/": return "slice: turn the right half over"
    a, b = parse(m)
    def way(n): return "clockwise" if n > 0 else "anticlockwise"
    bits = []
    if a: bits.append("top %d\u00b0 %s" % (abs(a) * 30, way(a)))
    if b: bits.append("bottom %d\u00b0 %s" % (abs(b) * 30, way(b)))
    return ", ".join(bits)


# ---------------------------------------------------------------------- drawing

COLOURS = {"U": (245, 245, 240), "D": (255, 210, 0), "B": (0, 70, 173), "R": (205, 22, 48), "F": (0, 155, 72), "L": (255, 120, 0)}
BODY = (22, 22, 26)


def _edge_pt(az):
    """Where the square's side is, at azimuth az (degrees; 0 back, 90 right)."""
    t = math.radians(az); dx, dz = math.sin(t), -math.cos(t)
    k = 1 / max(abs(dx), abs(dz)); return dx * k, dz * k


def _side_name(az):
    az %= 360
    return "B" if az >= 315 or az < 45 else "R" if az < 135 else "F" if az < 225 else "L"


def _prism(outline, y0, y1, colours, cap_colour, cap_top):
    """A prism over outline (x, z points, clockwise seen from above) from y0 to y1. Outline sides that
    are on the square get stickers (colours[i] for side i, or None: inside)."""
    from pyraminx import _rounded
    faces = []
    n = len(outline)
    top = [(x, y1, z) for x, z in outline]; bot = [(x, y0, z) for x, z in reversed(outline)]
    for poly, is_cap_out in ((top, cap_top), (bot, not cap_top)):
        if is_cap_out and cap_colour is not None:
            faces.append((poly, BODY, 2))
            ny = 0.006 if poly is top else -0.006
            faces.append(([(x, y + ny, z) for x, y, z in _rounded(poly, 0.86, 0.05)], cap_colour, 1))
        else:
            faces.append((poly, BODY, 2))         # (a layer's face against the next: seen when one sticks out)
    for i in range(n):
        (x0, z0), (x1, z1) = outline[i], outline[(i + 1) % n]
        quad = [(x0, y1, z0), (x1, y1, z1), (x1, y0, z1), (x0, y0, z0)]
        c = colours[i]
        if c is None: faces.append((quad, BODY, 0)); continue
        faces.append((quad, BODY, 2))
        mx, mz = (x0 + x1) / 2, (z0 + z1) / 2; L = math.hypot(mx, mz)
        nx, nz = (1.0, 0.0) if abs(mx) > abs(mz) else (0.0, 1.0)
        nx, nz = (math.copysign(nx, mx), math.copysign(nz, mz))
        faces.append(([(x + nx * 0.006, y, z + nz * 0.006) for x, y, z in _rounded(quad, 0.86, 0.05)], c, 1))
    cen = tuple(sum(p[i] for p in top + bot) / (2 * n) for i in range(3))
    return cen, faces


CUBE = kinds(TOP0)
assert kinds(BOT0) == CUBE


def geometry():
    """The pieces where they are when solved, and each piece's index (piece number -> drawing)."""
    out, index = [], {}
    for layer, ids, y0, y1, cap, top in ((0, TOP0, H, 1.0, "U", True), (1, BOT0, -1.0, -H, "D", False)):
        k = 0
        while k < 12:
            p = ids[k]
            a0 = 30 * k + 15
            if is_corner(p):
                pts = [(0.0, 0.0), _edge_pt(a0), _edge_pt(a0 + 30), _edge_pt(a0 + 60)]       # (the square's corner at a0 + 30)
                cols = [None, COLOURS[_side_name(a0 + 15)], COLOURS[_side_name(a0 + 45)], None]
                k += 2
            else:
                pts = [(0.0, 0.0), _edge_pt(a0), _edge_pt(a0 + 30)]
                cols = [None, COLOURS[_side_name(a0 + 15)], None]
                k += 1
            cen, faces = _prism(pts, y0, y1, cols, COLOURS[cap], top)
            index[p] = len(out); out.append((cen, faces))
    # the middle: its halves either side of the slice
    for name, a0 in (("right", SLASH_AZ - 90), ("left", SLASH_AZ + 90)):
        azs = [a0] + [c for c in range(45, 720, 90) if a0 < c < a0 + 180] + [a0 + 180]
        pts = [_edge_pt(a) for a in azs]
        cols = [COLOURS[_side_name((azs[i] + azs[i + 1]) / 2)] for i in range(len(azs) - 1)] + [None]
        cen, faces = _prism(pts, -H, H, cols, None, True)
        index["mid-" + name] = len(out); out.append((cen, faces))
    return out, index


# ---------------------------------------------------------------------- the method

STAGES = {
    "shape": ("Cube shape", "First make it a cube again, middle square too: a turn of the layers to line "
              "a slice up, then a slash (/), each nearer the cube. The colours don't matter yet."),
    "co": ("Corners apart", "White corners up, yellow corners down: one algorithm for the case."),
    "eo": ("Edges apart", "The same for the edges, keeping the corners where they are."),
    "cp": ("Corners in place", "Swap the corners round, top and bottom, till each is in its place."),
    "ep": ("Edges in place", "And the edges, with the middle squared up at the same time. Then it's done."),
}


def shape_key(top, bot):
    """(The canonical shape: each layer turned to its least form) -> (key, top's turn, bottom's turn)."""
    kt, kb = kinds(top), kinds(bot)
    rt = min(range(12), key=lambda r: (rot(kt, r), r)); rb = min(range(12), key=lambda r: (rot(kb, r), r))
    return rot(kt, rt) + "|" + rot(kb, rb), rt, rb


def shape_key_mid(p):
    key, rt, rb = shape_key(p.top(), p.bot()); return key + "|" + str(p.mid), rt, rb


class Solver:
    def __init__(self, p):
        import square1_tables as T
        self.T = T; self.c = p.copy(); self.stages = []

    def stage(self, key):
        s = solve3.Stage.__new__(solve3.Stage)
        s.key = key; s.title, s.body = STAGES[key]; s.parts = []
        self.stages.append(s); return s

    def do(self, st, caption, moves):
        moves = simplify(moves.split() if isinstance(moves, str) else list(moves))
        for m in moves: self.c.apply(m)
        if moves: st.add(caption, moves, None)

    def shape(self):
        st = self.stage("shape")
        for _ in range(20):
            key, rt, rb = shape_key_mid(self.c)
            step = self.T.SHAPE.get(key)
            if step is None: raise RuntimeError("square1: no shape %s" % key)
            if step == "done": break
            i, j = step
            self.do(st, "Turn, then slash: a step nearer the cube", [fmt(rt + i, -(rb + j)), "/"])
        # (lined up: each layer's slots as the cube's)
        kt, kb = kinds(self.c.top()), kinds(self.c.bot())
        a = min((r for r in range(-5, 7) if rot(kt, r) == CUBE), key=abs)
        b = min((r for r in range(-5, 7) if rot(kb, -r) == CUBE), key=abs)
        if a or b: self.do(st, "Line the layers up", [fmt(a, b)])
        if not self.c.cube_shape(): raise RuntimeError("square1: not a cube")

    def table_step(self, key, table, proj, caption):
        st = self.stage(key)
        alg = table.get(proj(self.c))
        if alg is None: raise RuntimeError("square1: case missing (%s)" % key)
        if alg: self.do(st, caption, alg)

    def run(self):
        T = self.T
        self.shape()
        self.table_step("co", T.CO, proj_co, "Corners apart: this case's algorithm")
        self.table_step("eo", T.EO, proj_eo, "Edges apart: this case's algorithm")
        self.table_step("cp", T.CP, proj_cp, "Corners round: this case's algorithm")
        self.table_step("ep", T.EP, proj_ep, "Edges round: this case's algorithm")
        if not self.c.solved(): raise RuntimeError("square1: not solved")
        return self.stages


CORNER_SLOTS = [k for k in range(24) if is_corner(SOLVED[k])]
EDGE_SLOTS = [k for k in range(24) if not is_corner(SOLVED[k])]
def _co(p): return "".join("1" if is_top_piece(p.s[k]) else "0" for k in CORNER_SLOTS)
def _eo(p): return _co(p) + "".join("1" if is_top_piece(p.s[k]) else "0" for k in EDGE_SLOTS)
def proj_co(p): return _co(p) + str(p.mid)
def proj_eo(p): return _eo(p) + str(p.mid)
def proj_cp(p): return _eo(p) + "".join("%x" % p.s[k] for k in CORNER_SLOTS) + str(p.mid)
def proj_ep(p): return "".join("%x" % v for v in p.s) + str(p.mid)


def scramble(rng=random, n=12):
    """n random turn-and-slash steps (each turn one that lets the slash go)."""
    p = Square1(); out = []
    while len(out) < 2 * n:
        a, b = rng.randrange(-5, 7), rng.randrange(-5, 7)
        if a == 0 and b == 0: continue
        t = p.copy().apply(fmt(a, b))
        if not slash_ok(t.top(), t.bot()): continue
        p = t.apply("/"); out += [fmt(a, b), "/"]
    return out


def solve(p): return Solver(p).run()
def new_puzzle(): return Square1()


if __name__ == "__main__":
    import sys, time
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 100
    rng = random.Random(1); tot = 0; t0 = time.time(); longest = 0
    for i in range(n):
        p = Square1(); p.apply(" ".join(scramble(rng)))
        stages = solve(p)
        k = sum(len(s.moves()) for s in stages); tot += k; longest = max(longest, k)
        if i == 0:
            for s in stages:
                print("== %s (%d moves)" % (s.title, len(s.moves())))
                for cap, ms, _ in s.parts[:3]: print("   %-34s %s" % (cap[:34], " ".join(ms)))
    print("%d solves ok, average %.0f moves (longest %d), %.1f ms each" % (n, tot / n, longest, (time.time() - t0) * 1000 / n))
