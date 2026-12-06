"""The Skewb: its model, its pieces for drawing, and its beginner method.

A cube cut by four planes through its middle, each square to one of its long diagonals: a turn takes
half the puzzle (a corner, the three corners next to it, three centres) a third of a turn about that
corner. Corners sit at (+-1, +-1, +-1), centres at (+-1, 0, 0) and so on, so a turn is a signed swap
of the coordinates and positions compare exactly. Faces and colours as the cubes' (U white, F green, R
red; x right, y up, z towards you).

Turns are named by their corner: UFR turns the half with the up-front-right corner a third of a turn,
clockwise looking at that corner; UFR' the other way. (WCA writes a scramble with four of them: R is
DBR, U is UBL, L is DFL, B is DBL.) x y z turn the whole puzzle, as on a cube.

The method:
1. Hold it white on top.
2. White layer: the white centre and the four white corners round it, one corner at a time
   (tabless.py: the shortest way for each case).
3. Turn it over: yellow on top.
4. Yellow corners: one algorithm for whichever case it is (tabless.py).
5. Last centres: one algorithm for whichever case it is (tabless.py).
"""
import math, random
import puzzle, solve3
from puzzle import COLOURS, FACE_NORMAL, NORMAL_FACE
from pyraminx import _hull_faces, _rounded

def _corner_name(p):
    return ("U" if p[1] > 0 else "D") + ("F" if p[2] > 0 else "B") + ("R" if p[0] > 0 else "L")
AXES = {_corner_name((x, y, z)): (x, y, z) for y in (1, -1) for z in (1, -1) for x in (1, -1)}
TOP = [c for c in AXES if c[0] == "U"]
WCA = {"R": "DBR", "U": "UBL", "L": "DFL", "B": "DBL"}         # (a WCA scramble's turns, by their corners)
LETTER_WORDS = {"U": "top", "D": "bottom", "F": "front", "B": "back", "R": "right", "L": "left"}
NAMES = solve3.NAMES
NAME = "Skewb"
ROT_AXIS = {"x": 0, "y": 1, "z": 2}


def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def corner_turn(v, q):
    """A third of a turn about corner v: q = 1 clockwise looking at it, -1 anticlockwise."""
    s = AXES[v]
    if s[0] * s[1] * s[2] < 0: q = -q                           # (an odd number of signs flipped: a mirror, so the other way)
    m0 = ((0, 0, 1), (1, 0, 0), (0, 1, 0))                     # anticlockwise about (1, 1, 1)
    m = [[s[i] * m0[i][j] * s[j] for j in range(3)] for i in range(3)]
    if q == 1: m = [[m[j][i] for j in range(3)] for i in range(3)]
    return lambda p: tuple(m[i][0] * p[0] + m[i][1] * p[1] + m[i][2] * p[2] for i in range(3))


def pieces():
    out = {}
    for x in (-1, 1):
        for y in (-1, 1):
            for z in (-1, 1):
                p = (x, y, z)
                out[p] = tuple(NORMAL_FACE[nv] for nv in ((x, 0, 0), (0, y, 0), (0, 0, z)))
    for f, nv in FACE_NORMAL.items(): out[nv] = (f,)
    return out


PIECES = pieces()
SLOTS = [(p, FACE_NORMAL[f]) for p, fs in PIECES.items() for f in fs]
SLOT = {s: i for i, s in enumerate(SLOTS)}
def kind(p): return "corner" if all(p) else "centre"


class Move:
    def __init__(self, name, corner, q):
        self.name, self.corner, self.q = name, corner, q


def invert(name):
    if name.endswith("2"): return name
    return name[:-1] if name.endswith("'") else name + "'"


def simplify(moves):
    out = []
    def amt(m): return 2 if m.endswith("2") else (-1 if m.endswith("'") else 1)
    for m in moves:
        b = m.rstrip("'2")
        if out and out[-1].rstrip("'2") == b:
            mod = 4 if b in ROT_AXIS else 3
            t = (amt(out[-1]) + amt(m)) % mod
            out.pop()
            if t: out.append(b + {1: "", 2: "2" if mod == 4 else "'", 3: "'"}[t])
        else:
            out.append(m)
    return out


class Skewb:
    kind = "skewb"

    def __init__(self):
        self.stickers = [[p, FACE_NORMAL[f], f] for p, fs in PIECES.items() for f in fs]
        self.index()

    def index(self):
        self.at = {(tuple(s[0]), tuple(s[1])): s for s in self.stickers}

    def copy(self):
        c = Skewb.__new__(Skewb)
        c.stickers = [[s[0], s[1], s[2]] for s in self.stickers]
        c.index(); return c

    def move(self, name):
        b = name.rstrip("'2")
        q = 2 if name.endswith("2") else (-1 if name.endswith("'") else 1)
        return Move(name, b, q)

    def apply(self, mv):
        if isinstance(mv, str):
            for m in mv.split(): self.apply(self.move(m))
            return self
        if mv.corner in ROT_AXIS:
            ax = ROT_AXIS[mv.corner]
            for s in self.stickers:
                s[0] = puzzle.rot90(s[0], ax, -mv.q); s[1] = puzzle.rot90(s[1], ax, -mv.q)
        else:
            f = corner_turn(mv.corner, mv.q); v = AXES[mv.corner]
            for s in self.stickers:
                if dot(s[0], v) > 0: s[0] = f(s[0]); s[1] = f(s[1])
        self.index()
        return self

    def colours(self):
        return [self.at[s][2] for s in SLOTS]

    def solved(self):
        by = {}
        for p, nv, f in self.stickers: by.setdefault(tuple(nv), set()).add(f)
        return all(len(v) == 1 for v in by.values())

    def centre(self, face):
        return self.at[(FACE_NORMAL[face], FACE_NORMAL[face])][2]

    # -- for the app

    def turn_spec(self, mv):
        if mv.corner in ROT_AXIS:
            axis = [0.0, 0.0, 0.0]; axis[ROT_AXIS[mv.corner]] = 1.0
            return axis, -9.0, 9.0, -mv.q * math.pi / 2
        v = AXES[mv.corner]; n = math.sqrt(3)
        return tuple(c / n for c in v), 0.01, 9.0, -mv.q * 2 * math.pi / 3

    def home_moves(self):
        best = None
        for a in ("", "x", "x'", "x2", "z", "z'"):
            for b in ("", "y", "y'", "y2"):
                seq = [m for m in (a, b) if m]
                t = self.copy()
                for m in seq: t.apply(m)
                if t.centre("U") == "U" and t.centre("F") == "F" and (best is None or len(seq) < len(best)): best = seq
        return best or []

    def piece_of(self, focus):
        if not focus: return None
        for p, fs in PIECES.items():
            if sorted(fs) == sorted(focus): return p
        return None


SOLVED = Skewb().colours()


def describe(m):
    b = m.rstrip("'2")
    if b in ROT_AXIS:
        q = "2" if m.endswith("2") else ("'" if m.endswith("'") else "")
        return {("y", ""): "whole puzzle: turn it left", ("y", "'"): "whole puzzle: turn it right", ("y", "2"): "whole puzzle: turn it around",
                ("x", ""): "whole puzzle: tip the front up", ("x", "'"): "whole puzzle: tip the front down", ("x", "2"): "whole puzzle: turn it over",
                ("z", ""): "whole puzzle: roll it right", ("z", "'"): "whole puzzle: roll it left", ("z", "2"): "whole puzzle: roll it over"}[(b, q)]
    return "%s corner, %s" % ("-".join(LETTER_WORDS[c] for c in b), "anticlockwise" if m.endswith("'") else "clockwise")


def is_rotation(m): return m.rstrip("'2") in ROT_AXIS


# ---------------------------------------------------------------------- drawing

def geometry(colours=COLOURS):
    """The pieces of a solved Skewb for the renderer (as puzzle.cube_geometry): corners are the cube's
    corner cut off through the edge midpoints, down to the middle; centres are square pyramids."""
    out, index = [], {}
    for pos, fs in PIECES.items():
        if kind(pos) == "corner":
            mids = [tuple(0 if i == j else pos[i] for i in range(3)) for j in range(3)]
            pts = [(0, 0, 0), pos] + mids
        else:
            ax = [i for i in range(3) if pos[i]][0]
            o = [i for i in range(3) if i != ax]
            mids = []
            for a, b in ((1, 0), (0, 1), (-1, 0), (0, -1)):
                m = [0, 0, 0]; m[ax] = pos[ax]; m[o[0]] = a; m[o[1]] = b; mids.append(tuple(m))
            pts = [(0, 0, 0)] + mids
        pts = [tuple(float(c) for c in p) for p in pts]
        cen = tuple(sum(p[d] for p in pts) / len(pts) for d in range(3))
        faces = []
        for f in _hull_faces(pts):
            poly = [pts[q] for q in f]
            fc = [sum(p[d] for p in poly) / len(poly) for d in range(3)]
            outer = None
            for d in range(3):
                if all(abs(abs(p[d]) - 1) < 1e-9 and p[d] * poly[0][d] > 0 for p in poly):
                    nv = [0, 0, 0]; nv[d] = 1 if poly[0][d] > 0 else -1; outer = tuple(nv)
            if outer:
                big = [tuple(fc[d] + (p[d] - fc[d]) * 1.012 for d in range(3)) for p in poly]
                faces.append((big, (22, 22, 26), 2))
                inset, rad = (0.84, 0.10) if kind(pos) == "corner" else (0.86, 0.12)
                lift = [tuple(p[d] + outer[d] * 0.006 for d in range(3)) for p in _rounded(poly, inset, rad)]
                faces.append((lift, colours[NORMAL_FACE[outer]], 1))
            else:
                faces.append((poly, (22, 22, 26), 0))
        index[pos] = len(out)
        out.append((cen, faces))
    return out, index


# ---------------------------------------------------------------------- the method

try:
    import tabless as T
except ImportError:                                              # (while tools/make_tabless.py makes it)
    T = None

STAGES = [
    ("hold", "Hold it white up",
     "A Skewb's centres move too: find the white one and hold the puzzle with it on top."),
    ("layer", "White layer",
     "Put the four white corners in round the white centre, one at a time, so their sides match each "
     "other. Each turn moves half the puzzle: watch the corner you're placing."),
    ("over", "Turn it over",
     "The white layer goes to the bottom; yellow comes up."),
    ("corners", "Yellow corners",
     "The top corners, all four at once: one algorithm for whichever case it is."),
    ("centres", "Last centres",
     "Only centres are left to swap: one last algorithm."),
]
STAGE_INFO = {k: (t, b) for k, t, b in STAGES}
SIDES = "FRBL"
WHITE_CORNERS = [p for p in PIECES if kind(p) == "corner" and p[1] > 0]       # (where they go: the top)


def scheme(top, k):
    """A colour -> face-letter renaming: the puzzle held with colour top up (U or D), its sides turned by k."""
    if top == "U": m = {"U": "U", "D": "D"}; sides = "FRBL"
    else: m = {"D": "U", "U": "D"}; sides = "FLBR"               # (upside down: the sides run the other way round)
    for i, c in enumerate("FRBL"): m[c] = sides[(i + k) % 4]
    return m


def masked(cols, track):
    """The state as the tables see it (cols already renamed): the tracked pieces' stickers, the rest '.'.
    track: set of pieces by their (renamed) colours, sorted and joined: "U" a centre, "FRU" a corner."""
    piece_cols = {}
    for p, fs in PIECES.items():
        piece_cols[p] = "".join(sorted(cols[SLOT[(p, FACE_NORMAL[f])]] for f in fs))
    return "".join(cols[i] if piece_cols[p] in track else "." for i, (p, nv) in enumerate(SLOTS))


def track_key(track): return ",".join(sorted(track))


LAYER_PIECES = ["U"] + ["".join(sorted(PIECES[p])) for p in WHITE_CORNERS]
ALL_PIECES = ["".join(sorted(fs)) for fs in PIECES.values()]
CORNER_PIECES = [x for x in ALL_PIECES if len(x) == 3] + ["D"]      # (after turning over: white is "D")


NUMBER = {0: "None", 1: "One", 2: "Two", 3: "Three", 4: "Four", 5: "Five", 6: "Six"}


def _home(cols, piece):
    for p, fs in PIECES.items():
        if "".join(sorted(fs)) == piece: return all(cols[SLOT[(p, FACE_NORMAL[f])]] == f for f in fs)


def corner_case(cols):
    """The yellow-corners case in words (cols: renamed, held as it's solved)."""
    top = [x for x in ALL_PIECES if len(x) == 3 and "U" in x]
    n = sum(_home(cols, x) for x in top)
    return {0: "No top corner right yet", 1: "One top corner right"}.get(n, "%s top corners right" % NUMBER[n]) + ": this case's algorithm"


def centre_case(cols):
    n = sum(not _home(cols, f) for f in "UDFBRL")
    return "%s centres out of place: this case's algorithm" % NUMBER[n]


class Solver:
    def __init__(self, p):
        self.c = p.copy(); self.stages = []

    def stage(self, key):
        s = solve3.Stage.__new__(solve3.Stage)
        s.key = key; s.title, s.body = STAGE_INFO[key]; s.parts = []
        self.stages.append(s); return s

    def do(self, st, caption, moves, focus=None):
        moves = simplify(moves.split() if isinstance(moves, str) else list(moves))
        for m in moves: self.c.apply(m)
        if moves: st.add(caption, moves, focus)

    def renamed(self, m):
        return [m[c] for c in self.c.colours()]

    def hold(self):
        st = self.stage("hold")
        for seq in ("", "x", "x'", "z", "z'", "x2"):
            t = self.c.copy()
            if seq: t.apply(seq)
            if t.centre("U") == "U": break
        if seq: self.do(st, "Turn it: white on top", seq)

    def home(self, cols, piece):
        """Is this piece (renamed colours, joined) in its place, the right way round?"""
        for p, fs in PIECES.items():
            if "".join(sorted(fs)) == piece:
                return all(cols[SLOT[(p, FACE_NORMAL[f])]] == f for f in fs)

    def turned(self, r):
        t = self.c.copy()
        if r: t.apply(r)
        return t

    def renamed_of(self, p, m):
        return [m[c] for c in p.colours()]

    def layer(self):
        """One corner at a time; first, if it helps, a turn of the whole puzzle (y: the corner at the
        front-right-top is the one no turn moves)."""
        st = self.stage("layer")
        for _ in range(5):
            best = None
            for r in ("", "y", "y'", "y2"):
                t = self.turned(r)
                for k in range(4):
                    cols = self.renamed_of(t, scheme("U", k))
                    if not self.home(cols, "U"): continue
                    done = [x for x in LAYER_PIECES[1:] if self.home(cols, x)]
                    if len(done) == 4: best = ("", "", None, k, 4); break
                    for piece in LAYER_PIECES[1:]:
                        if piece in done: continue
                        track = ["U"] + done + [piece]
                        alg = T.LAYER[track_key(track)].get(masked(cols, set(track)))
                        if alg is None: continue
                        cost = len(alg.split()) + (1 if r else 0) - 10 * len(done)
                        if best is None or cost < best[4]: best = (r, alg, piece, k, cost)
                if best and best[2] is None: break
            if best is None: raise RuntimeError("skewb: white layer")
            r, alg, piece, k, _ = best
            if piece is None: break
            inv = {v: c for c, v in scheme("U", k).items()}
            colours = tuple(inv[f] for f in sorted(piece, key=lambda f: f != "U"))
            if r: self.do(st, "Turn it round: the corner to place comes to the front", r)
            self.do(st, "Put the %s corner in" % "-".join(NAMES[c] for c in colours), alg, colours)
        if not any(all(self.home(self.renamed_of(self.c, scheme("U", k)), x) for x in LAYER_PIECES) for k in range(4)):
            raise RuntimeError("skewb: white layer")

    def over(self):
        st = self.stage("over")
        self.do(st, "Turn it over: yellow on top", "x2")

    def last_scheme(self, p=None):
        """After turning over: the renaming that puts the white layer (now underneath) home."""
        p = p or self.c
        for k in range(4):
            m = scheme("D", k); cols = self.renamed_of(p, m)
            if all(self.home(cols, x) for x in ["D"] + [x for x in ALL_PIECES if len(x) == 3 and "D" in x]): return m
        raise RuntimeError("skewb: no white layer underneath")

    def last_step(self, key, table, track, done_caption):
        st = self.stage(key)
        best = None
        for r in ("", "y", "y'", "y2"):
            t = self.turned(r)
            cols = self.renamed_of(t, self.last_scheme(t))
            got = table.get(masked(cols, set(track)))
            if got is None: continue
            cost = len(got[0].split()) + (1 if r else 0)
            if best is None or cost < best[0]: best = (cost, r, got)
        if best is None: raise RuntimeError("skewb: %s case missing" % key)
        _, r, (alg, case) = best
        if not alg: st.add(done_caption, [], None); return
        if r: self.do(st, "Turn it round: this case's way of holding it", r)
        self.do(st, case, alg)

    def corners(self):
        self.last_step("corners", T.CORNERS, CORNER_PIECES, "The top corners are right already")

    def centres(self):
        self.last_step("centres", T.CENTRES, ALL_PIECES, "The centres are right already")

    def run(self):
        self.hold(); self.layer(); self.over(); self.corners(); self.centres()
        if not self.c.solved(): raise RuntimeError("skewb: not solved")
        return self.stages


def scramble(rng=random, n=11):
    out = []
    while len(out) < n:
        v = WCA[rng.choice("RULB")]
        if out and out[-1].rstrip("'") == v: continue
        out.append(v + rng.choice(("", "'")))
    return out


def solve(p): return Solver(p).run()
def new_puzzle(): return Skewb()


if __name__ == "__main__":
    import sys, time
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 200
    rng = random.Random(1); tot = 0; t0 = time.time(); longest = 0
    for i in range(n):
        p = Skewb(); scr = scramble(rng); p.apply(" ".join(scr))
        stages = solve(p)
        k = sum(len(s.moves()) for s in stages); tot += k; longest = max(longest, k)
        if i == 0:
            print("scramble:", " ".join(scr))
            for s in stages:
                print("== %s (%d moves)" % (s.title, len(s.moves())))
                for cap, ms, _ in s.parts: print("   %-50s %s" % (cap, " ".join(ms)))
    print("%d solves ok, average %.0f moves (longest %d), %.1f ms each" % (n, tot / n, longest, (time.time() - t0) * 1000 / n))
