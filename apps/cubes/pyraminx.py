"""The Pyraminx: its model, its pieces for drawing, and its beginner method.

A tetrahedron with a corner at each of U (top), L (front left), R (front right), B (back). The model
keeps those four corners at (+-1, +-1, +-1) points, so a turn about one is a signed swap of the
coordinates and positions compare exactly. Pieces (positions in thirds of that frame): a tip at 2V,
the three-coloured centre under it at V, an edge between corners V and W at V + W.

Faces are named for where they are: F (front: green), L (left: red), R (right: blue), D (bottom:
yellow); each is opposite a corner (F opposite B, L opposite R, R opposite L, D opposite U).

Turns: U L R B turn a corner's two layers (its tip, its centre and three edges) a third of a turn,
clockwise looking at that corner; u l r b the tip alone; ' the other way. Whole-puzzle turns: y (about
U, like U) and x (about R: the back corner comes up to the top).

The method (each step as a person learns it):
1. Tips: turn each to match the centre under it.
2. Centres: turn each corner so its centre's colours match the faces (they can only go one way).
3. First face: the three green edges, one at a time (tablesp.py: the shortest way for each case).
4. Turn it over: green to the bottom.
5. Last edges: the three that are left, one algorithm (tablesp.py) for whichever case it is.
"""
import math, random

VERT = {"U": (1, 1, 1), "L": (-1, -1, 1), "R": (1, -1, -1), "B": (-1, 1, -1)}
OPP_FACE = {"B": "F", "R": "L", "L": "R", "U": "D"}             # the face opposite each corner
FACE_OPP = {f: v for v, f in OPP_FACE.items()}
NORMAL = {f: tuple(-c for c in VERT[v]) for f, v in FACE_OPP.items()}   # each face's outward direction
COLOURS = {"F": (0, 155, 72), "L": (205, 22, 48), "R": (0, 70, 173), "D": (255, 210, 0)}
NAMES = {"F": "green", "L": "red", "R": "blue", "D": "yellow"}
CORNER_WORDS = {"U": "top", "L": "left", "R": "right", "B": "back"}
NAME = "Pyraminx"


def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def turn_matrix(v, q):
    """A third of a turn about corner v: q = 1 clockwise looking at it, -1 anticlockwise."""
    s = VERT[v]
    m0 = ((0, 0, 1), (1, 0, 0), (0, 1, 0))                     # anticlockwise about (1, 1, 1): x -> y -> z
    m = [[s[i] * m0[i][j] * s[j] for j in range(3)] for i in range(3)]
    if q == 1: m = [[m[j][i] for j in range(3)] for i in range(3)]   # (the inverse: clockwise)
    return m


def mul(m, p): return tuple(m[i][0] * p[0] + m[i][1] * p[1] + m[i][2] * p[2] for i in range(3))


def pieces():
    """Every piece's position (thirds), and the faces it has stickers on."""
    out = {}
    for v, p in VERT.items():
        fs = tuple(sorted(OPP_FACE[w] for w in VERT if w != v))
        out[tuple(2 * c for c in p)] = fs                       # a tip
        out[p] = fs                                             # a centre
    names = list(VERT)
    for i in range(4):
        for j in range(i + 1, 4):
            v, w = names[i], names[j]
            out[tuple(a + b for a, b in zip(VERT[v], VERT[w]))] = tuple(sorted(OPP_FACE[x] for x in VERT if x not in (v, w)))
    return out


PIECES = pieces()
SLOTS = [(p, NORMAL[f]) for p, fs in PIECES.items() for f in fs]
SLOT = {s: i for i, s in enumerate(SLOTS)}


def kind(p):
    n = max(abs(c) for c in p)
    return "tip" if n == 2 and len(set(abs(c) for c in p)) == 1 else ("centre" if n == 1 else "edge")


class Move:
    def __init__(self, name, corner, thr, q):
        self.name, self.corner, self.thr, self.q = name, corner, thr, q


def invert(name):
    return name[:-1] if name.endswith("'") else name + "'"


def simplify(moves):
    """Merge neighbouring turns of the same kind (U U -> U', U U' -> nothing)."""
    out = []
    for m in moves:
        if out and out[-1].rstrip("'") == m.rstrip("'"):
            t = ((-1 if out[-1].endswith("'") else 1) + (-1 if m.endswith("'") else 1)) % 3
            out.pop()
            if t: out.append(m.rstrip("'") + ("" if t == 1 else "'"))
        else:
            out.append(m)
    return out


ROTATIONS = {"y": ("U", 1), "x": ("R", -1)}         # (x: about R, the way that brings the back corner up)


class Pyraminx:
    kind = "pyraminx"

    def __init__(self):
        self.stickers = [[p, nv, f] for p, fs in PIECES.items() for f in fs for nv in [NORMAL[f]]]
        self.index()

    def index(self):
        self.at = {(tuple(s[0]), tuple(s[1])): s for s in self.stickers}

    def copy(self):
        c = Pyraminx.__new__(Pyraminx)
        c.stickers = [[s[0], s[1], s[2]] for s in self.stickers]
        c.index()
        return c

    def move(self, name):
        base = name.rstrip("'"); q = -1 if name.endswith("'") else 1
        if base in ROTATIONS: return Move(name, ROTATIONS[base][0], -99, q * ROTATIONS[base][1])
        return Move(name, base.upper(), 6 if base.islower() else 2, q)

    def apply(self, mv):
        if isinstance(mv, str):
            for m in mv.split(): self.apply(self.move(m))
            return self
        m = turn_matrix(mv.corner, mv.q); v = VERT[mv.corner]
        for s in self.stickers:
            if dot(s[0], v) >= mv.thr:
                s[0] = mul(m, s[0]); s[1] = mul(m, s[1])
        self.index()
        return self

    def colours(self):
        return [self.at[s][2] for s in SLOTS]

    def solved(self):
        by = {}
        for p, nv, f in self.stickers: by.setdefault(tuple(nv), set()).add(f)
        return all(len(v) == 1 for v in by.values())

    # -- for the app

    def turn_spec(self, mv):
        """(axis, band lo, band hi, angle) for the renderer: the pieces whose centres, along the axis,
        are in the band turn by the angle (radians, anticlockwise about the axis)."""
        v = VERT[mv.corner]; n = math.sqrt(3)
        axis = to_render(tuple(c / n for c in v))
        lo = {6: 0.9, 2: 0.3}.get(mv.thr, -9.0)
        return axis, lo * GEOM_SCALE, 9.0 * GEOM_SCALE, -mv.q * 2 * math.pi / 3

    def home_moves(self):
        """Whole-puzzle turns that put it back as it's normally held (green in front, yellow under)."""
        best = None
        for a in ("", "x", "x'"):
            for b in ("", "y", "y'"):
                for c in ("", "x", "x'"):
                    seq = [m for m in (a, b, c) if m]
                    t = self.copy()
                    for m in seq: t.apply(m)
                    if t.colours() == SOLVED and (best is None or len(seq) < len(best)): best = seq
        return best or []

    def piece_of(self, focus):
        """A piece (its solved position) by its colours: edges only (a tip and a centre share theirs)."""
        if not focus or len(focus) != 2: return None
        for p, fs in PIECES.items():
            if kind(p) == "edge" and sorted(fs) == sorted(focus): return p
        return None


SOLVED = Pyraminx().colours()


def describe(m):
    base = m.rstrip("'"); ccw = m.endswith("'")
    way = "anticlockwise" if ccw else "clockwise"
    if base == "y": return "whole puzzle: turn it " + ("right" if ccw else "left")
    if base == "x": return "whole puzzle: back corner " + ("down" if ccw else "up to the top")
    w = CORNER_WORDS[base.upper()]
    return ("%s tip, %s" if base.islower() else "%s corner, %s") % (w, way)


def is_rotation(m): return m.rstrip("'") in ROTATIONS


# ---------------------------------------------------------------------- drawing

GEOM_SCALE = 1.0


def _render_frame():
    """The rotation from the model's frame to the screen's (y up, z towards the viewer): U up, B behind."""
    def unit(v):
        n = math.sqrt(dot(v, v)); return tuple(c / n for c in v)
    ey = unit(VERT["U"])
    b = unit(VERT["B"]); b = unit(tuple(b[i] - dot(b, ey) * ey[i] for i in range(3)))
    ez = tuple(-c for c in b)
    ex = (ey[1] * ez[2] - ey[2] * ez[1], ey[2] * ez[0] - ey[0] * ez[2], ey[0] * ez[1] - ey[1] * ez[0])
    return (ex, ey, ez)


FRAME = _render_frame()


def to_render(v): return tuple(dot(r, v) for r in FRAME)


def _hull_faces(pts):
    """A convex solid's faces from its corners (few: brute force): [corner indices, in order]."""
    faces, seen = [], set()
    n = len(pts)
    for i in range(n):
        for j in range(i + 1, n):
            for k in range(j + 1, n):
                a, b, c = pts[i], pts[j], pts[k]
                u = [b[d] - a[d] for d in range(3)]; w = [c[d] - a[d] for d in range(3)]
                nn = (u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0])
                if dot(nn, nn) < 1e-12: continue
                side = [dot(nn, [p[d] - a[d] for d in range(3)]) for p in pts]
                if all(s <= 1e-9 for s in side) or all(s >= -1e-9 for s in side):
                    on = tuple(sorted(q for q in range(n) if abs(side[q]) <= 1e-9))
                    if on in seen: continue
                    seen.add(on)
                    # in order round the face
                    cen = [sum(pts[q][d] for q in on) / len(on) for d in range(3)]
                    e1 = [pts[on[0]][d] - cen[d] for d in range(3)]
                    e2 = (nn[1] * e1[2] - nn[2] * e1[1], nn[2] * e1[0] - nn[0] * e1[2], nn[0] * e1[1] - nn[1] * e1[0])
                    faces.append(sorted(on, key=lambda q: math.atan2(dot(e2, [pts[q][d] - cen[d] for d in range(3)]),
                                                                       dot(e1, [pts[q][d] - cen[d] for d in range(3)]))))
    return faces


def _rounded(poly, inset, radius):
    """A polygon pulled in towards its middle, its corners rounded (three points each). Corners closer
    than a radius are one corner (a Megaminx edge's tip); the radius never passes half a side."""
    n = len(poly)
    cen = [sum(p[d] for p in poly) / n for d in range(3)]
    pts = [[cen[d] + (p[d] - cen[d]) * inset for d in range(3)] for p in poly]
    def far(p, q): return math.sqrt(sum((p[d] - q[d]) ** 2 for d in range(3))) > radius
    merged = []
    for p in pts:
        if merged and not far(p, merged[-1]): merged[-1] = [(merged[-1][d] + p[d]) / 2 for d in range(3)]
        else: merged.append(p)
    if len(merged) > 3 and not far(merged[0], merged[-1]):
        merged[0] = [(merged[0][d] + merged[-1][d]) / 2 for d in range(3)]; merged.pop()
    pts = merged; n = len(pts)
    side = min(math.sqrt(sum((pts[i][d] - pts[i - 1][d]) ** 2 for d in range(3))) for i in range(n))
    radius = min(radius, side * 0.45)
    out = []
    for i in range(n):
        p, a, b = pts[i], pts[i - 1], pts[(i + 1) % n]
        da = [a[d] - p[d] for d in range(3)]; db = [b[d] - p[d] for d in range(3)]
        la = math.sqrt(dot(da, da)); lb = math.sqrt(dot(db, db))
        pa = [p[d] + da[d] / la * radius for d in range(3)]
        pb = [p[d] + db[d] / lb * radius for d in range(3)]
        mid = [p[d] + (da[d] / la + db[d] / lb) * radius * 0.42 for d in range(3)]
        out += [tuple(pa), tuple(mid), tuple(pb)]
    return out


def geometry(colours=COLOURS):
    """The pieces of a solved Pyraminx for the renderer, as cube_geometry: [(centre, [(corners, rgb,
    is_sticker)])] in the screen's frame, and {solved position: index}."""
    V = {k: tuple(c / 3.0 for c in v) for k, v in VERT.items()}      # (thirds: the grid's unit)
    names = list(VERT)
    def pt(*ws): return tuple(sum(VERT[w][d] for w in ws) / 3.0 for d in range(3))
    solids = []
    for v in names:
        others = [w for w in names if w != v]
        solids.append((tuple(2 * c for c in VERT[v]), [VERT[v]] + [pt(v, v, w) for w in others]))          # tip
        solids.append((VERT[v], [pt(v, v, w) for w in others] + [pt(v, a, b) for a in others for b in others if a < b]))  # centre
    for i in range(4):
        for j in range(i + 1, 4):
            v, w = names[i], names[j]; rest = [x for x in names if x not in (v, w)]
            solids.append((tuple(a + b for a, b in zip(VERT[v], VERT[w])), [pt(v, v, w), pt(v, w, w)] + [pt(v, w, x) for x in rest]))
    solids.append(((0, 0, 0), [pt(a, b, c) for a in names for b in names for c in names if a < b < c]))   # the core
    out, index = [], {}
    ext = 1 / math.sqrt(3)                                           # (the outside faces' distance from the middle)
    for pos, pts in solids:
        cen = [sum(p[d] for p in pts) / len(pts) for d in range(3)]
        faces = []
        for f in _hull_faces(pts):
            poly = [pts[q] for q in f]
            fc = [sum(p[d] for p in poly) / len(poly) for d in range(3)]
            outer = None
            for face, nv in NORMAL.items():
                u = tuple(c / math.sqrt(3) for c in nv)
                if all(abs(dot(p, u) - ext) < 1e-6 for p in poly): outer = (face, u)
            if outer:
                big = [tuple(fc[d] + (p[d] - fc[d]) * 1.012 for d in range(3)) for p in poly]    # (overlap: no seams)
                faces.append(([to_render(p) for p in big], (22, 22, 26), 2))
                lift = [tuple(p[d] + outer[1][d] * 0.006 for d in range(3)) for p in _rounded(poly, 0.86, 0.06)]
                faces.append(([to_render(p) for p in lift], colours[outer[0]], 1))
            else:
                faces.append(([to_render(p) for p in poly], (22, 22, 26), 0))
        index[pos] = len(out)
        out.append((to_render(cen), faces))
    return out, index


# ---------------------------------------------------------------------- the method

import solve3                                                   # noqa: E402  (Stage)
try:
    import tablesp as T
except ImportError:                                              # (while tools/make_tablesp.py makes it)
    T = None

STAGES = [
    ("tips", "Tips",
     "The four little tips turn on their own: turn each one to match the centre under it. They're the "
     "easiest pieces, so they come first."),
    ("centres", "Centres",
     "Each corner's centre has three colours. Turn each corner (two layers) until its centre's colours "
     "match the faces: there is only one way they fit."),
    ("face", "Green face",
     "Now the edges. Put the three green edges in, one at a time, without disturbing the centres."),
    ("over", "Turn it over",
     "Green goes to the bottom: the three edges left are the ones round the top corner."),
    ("last", "Last three edges",
     "Whatever's left is one of a few cases: two edges flipped, or three swapping round. Each has its "
     "own algorithm."),
]
STAGE_INFO = {k: (t, b) for k, t, b in STAGES}


def canonical(cols):
    """Colours renamed for how it's held now: each face's colour is the one the centres show there."""
    name = {}
    for f, nv in NORMAL.items():
        for p in PIECES:
            if kind(p) == "centre" and (p, nv) in SLOT:
                name[cols[SLOT[(p, nv)]]] = f; break
    return [name[c] for c in cols]


def masked(cols, track):
    """The state as the tables see it: the centres, the edges in track (sets of face letters); the rest '.'."""
    out = []
    edge_cols = {}
    for p, fs in PIECES.items():
        if kind(p) == "edge": edge_cols[p] = frozenset(cols[SLOT[(p, NORMAL[f])]] for f in fs)
    for i, (p, nv) in enumerate(SLOTS):
        k = kind(p)
        out.append(cols[i] if k == "centre" or (k == "edge" and edge_cols[p] in track) else ".")
    return "".join(out)


EDGE_POS = [p for p in PIECES if kind(p) == "edge"]
FIRST_FACE = "F"


class Solver:
    def __init__(self, puzzle):
        self.c = puzzle.copy()
        self.stages = []

    def stage(self, key):
        s = solve3.Stage.__new__(solve3.Stage)
        s.key = key; s.title, s.body = STAGE_INFO[key]; s.parts = []
        self.stages.append(s); return s

    def do(self, st, caption, moves, focus=None):
        moves = simplify(moves.split() if isinstance(moves, str) else list(moves))
        for m in moves: self.c.apply(m)
        if moves: st.add(caption, moves, focus)

    def tips(self):
        st = self.stage("tips")
        for v in ("U", "L", "R", "B"):
            tip, cen = tuple(2 * c for c in VERT[v]), VERT[v]
            f = [g for g in PIECES[cen]][0]; nv = NORMAL[f]
            for turns in ("", v.lower(), v.lower() + "'"):
                t = self.c.copy()
                if turns: t.apply(turns)
                if t.at[(tip, nv)][2] == t.at[(cen, nv)][2]: break
            if turns: self.do(st, "Turn the %s tip to match its centre" % CORNER_WORDS[v], turns)

    def centres(self):
        st = self.stage("centres")
        for v in ("U", "L", "R", "B"):
            cen = VERT[v]
            # a face's colour is the one its opposite corner's centre hasn't got (centres never move
            # from their corners): turn this one till each of its colours is on the face it belongs to
            for turns in ("", v, v + "'"):
                t = self.c.copy()
                if turns: t.apply(turns)
                ok = True
                for f in PIECES[cen]:
                    want = (set(COLOURS) - {s[2] for s in t.stickers if tuple(s[0]) == VERT[FACE_OPP[f]]}).pop()
                    if t.at[(cen, NORMAL[f])][2] != want: ok = False
                if ok: break
            if turns: self.do(st, "Turn the %s corner: its centre matches" % CORNER_WORDS[v], turns)

    def first_face(self):
        st = self.stage("face")
        for _ in range(3):
            cols = canonical(self.c.colours())
            want = [frozenset(PIECES[p]) for p in EDGE_POS if FIRST_FACE in PIECES[p]]
            done = [e for e in want if self.edge_home(cols, e)]
            if len(done) == 3: break
            best = None
            for e in want:
                if e in done: continue
                track = frozenset(done + [e])
                alg = T.FACE[",".join(sorted("".join(sorted(x)) for x in track))].get(masked(cols, track))
                if alg is not None and (best is None or len(alg.split()) < len(best[0].split())): best = (alg, e)
            alg, e = best
            names = sorted(e, key=lambda f: f != FIRST_FACE)
            self.do(st, "Put the %s-%s edge in" % tuple(NAMES[self.colour_now(f)] for f in names), alg, tuple(self.colour_now(f) for f in names))
        if not all(self.edge_home(canonical(self.c.colours()), e) for e in [frozenset(PIECES[p]) for p in EDGE_POS if FIRST_FACE in PIECES[p]]):
            raise RuntimeError("pyraminx: first face")

    def colour_now(self, face):
        """The colour (as the model has it) that face letter f stands for, held as it is now."""
        cols = self.c.colours(); can = canonical(cols)
        return cols[can.index(face)]

    def edge_home(self, cols, e):
        for p in EDGE_POS:
            if frozenset(PIECES[p]) == e:
                return all(cols[SLOT[(p, NORMAL[f])]] == f for f in PIECES[p])

    def over(self):
        st = self.stage("over")
        self.do(st, "Turn it over: green to the bottom", "x")

    def last(self):
        st = self.stage("last")
        cols = canonical(self.c.colours())
        key = masked(cols, frozenset(frozenset(PIECES[p]) for p in EDGE_POS))
        if key == masked(SOLVED, frozenset(frozenset(PIECES[p]) for p in EDGE_POS)):
            return
        alg, case = T.LAST[key]
        self.do(st, case, alg)

    def run(self):
        self.tips(); self.centres(); self.first_face(); self.over(); self.last()
        if not self.c.solved(): raise RuntimeError("pyraminx: not solved")
        return self.stages


def scramble(rng=random, n=11):
    out = []
    while len(out) < n:
        v = rng.choice("ULRB")
        if out and out[-1][0] == v: continue
        out.append(v + rng.choice(("", "'")))
    for t in "ulrb":
        k = rng.randrange(3)
        if k: out.append(t + ("" if k == 1 else "'"))
    return out


def solve(p):
    return Solver(p).run()


def new_puzzle(): return Pyraminx()


if __name__ == "__main__":
    import sys, time
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 200
    rng = random.Random(1); tot = 0; t0 = time.time(); longest = 0
    for i in range(n):
        p = Pyraminx(); scr = scramble(rng); p.apply(" ".join(scr))
        stages = solve(p)
        k = sum(len(s.moves()) for s in stages); tot += k; longest = max(longest, k)
        if i == 0:
            print("scramble:", " ".join(scr))
            for s in stages:
                print("== %s (%d moves)" % (s.title, len(s.moves())))
                for cap, ms, _ in s.parts: print("   %-50s %s" % (cap, " ".join(ms)))
    print("%d solves ok, average %.0f moves (longest %d), %.1f ms each" % (n, tot / n, longest, (time.time() - t0) * 1000 / n))
