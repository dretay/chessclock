"""The 5x5's beginner method, reduction: make it a 3x3, then solve it as one.

1. Centres: each face's middle sticker is fixed (it says the face's colour); round it, four x-centres
   (at its corners) and four +-centres (at its sides), two sets that never mix. White first, then yellow,
   then the sides: each piece in with a single turn, or a 3-cycle (tables5.py: set up, swap three, undo).
2. Edges: each edge is three pieces, a fixed middle one (the midge) and two wings; bring each wing next
   to its midge with 3-cycles that leave the centres; the last two edges, and the 5x5's one parity (an
   edge with its wings swapped), with their own algorithms.
3. The 3x3's steps (solve3.py) on the 3x3 the 5x5 has become. No other parity: an odd cube's fixed
   centres and midges keep it a true 3x3.
"""
import random
import solve3, tables5 as T
from puzzle import Cube, FACE_NORMAL, invert

NAMES = solve3.NAMES
K = 4
# the last edges: the 4x4's last-two-edges algorithms (inner slices pair wings on a 5x5 too), and the
# edge parity fix (the 4x4's flip, with the inner slices: swaps the two wings of the front-top edge)
L2E = ["d R F' U R' F d'", "d' R F' U R' F d", "u' R U R' F R' F' R u", "u R U R' F R' F' R u'",
       "d F' R U' R' F d'", "d' F' R U' R' F d", "d R L' U2 R' L d'", "d' R L' U2 R' L d", "d2 R L' U2 R' L d2"]
PARITY = "r2 B2 U2 l U2 r' U2 r U2 F2 r F2 l' B2 r2"

N = len(T.SLOTS)
SLOT = {s: i for i, s in enumerate(T.SLOTS)}
INV = []
for g, mm in T.ROTS:
    inv = [0] * N
    for i, j in enumerate(g): inv[j] = i
    INV.append(inv)


def _kind(p):
    n = sum(abs(c) == K for c in p)
    if n == 1: return "fixed" if sum(c == 0 for c in p) == 2 else "centre"
    if n == 2: return "midge" if 0 in p else "wing"
    return "corner"


KIND = [_kind(p) for p, _ in T.SLOTS]
PIECE = {}
for i, (p, n) in enumerate(T.SLOTS): PIECE.setdefault(p, []).append(i)
FIRST = [min(PIECE[T.SLOTS[i][0]]) for i in range(N)]
FACE_SLOTS = {f: [i for i in range(N) if KIND[i] == "centre" and T.SLOTS[i][1] == nv] for f, nv in FACE_NORMAL.items()}
FACE_ALL = {f: [i for i in range(N) if T.SLOTS[i][1] == nv] for f, nv in FACE_NORMAL.items()}


def edge_of(p): return tuple(0 if abs(c) == 2 else c for c in p)


EDGES = {}                      # midge position -> its two wing positions
for p, _ in T.SLOTS:
    if _kind(p) == "wing" and p not in EDGES.get(edge_of(p), []): EDGES.setdefault(edge_of(p), []).append(p)
NORMALS = {p: [nv for q, nv in T.SLOTS if q == p] for p, _ in T.SLOTS}

TEXTS = {
    "centre_u": ("White centre",
                 "A 5×5's middle stickers never move: they say each face's colour. Round the white one, bring "
                 "up the eight white pieces: a turn or two, or set up, swap three pieces, undo."),
    "centre_d": ("Yellow centre",
                 "Opposite white: the eight yellow pieces round the yellow middle, keeping the white ones."),
    "centre_s": ("Side centres",
                 "Then green, red, blue and orange round the sides, the same way."),
    "edges": ("Pair the edges",
              "Each edge is three pieces: a middle one that stays put and two wings. Bring each wing next to "
              "its middle piece, three at a time, without touching the centres."),
    "cross": ("White cross",
              "Now it's a 3×3: turn only the outer layers. Hold white on top and bring each white edge up "
              "beside the white centre."),
}
SIDE_ORDER = ["F", "R", "B", "L"]
FACE_WORDS = {"U": "top", "D": "bottom", "F": "front", "B": "back", "R": "right", "L": "left"}


def lookup(table, a, b):
    r, a0 = T.CANON[a]; g, mm = T.ROTS[r]
    wing = table is T.WING
    return [(FIRST[g[c0]] if wing else g[c0], alg.count(" ") + 1, alg, mm) for c0, alg in table.get((a0, INV[r][b]), {}).items()]


def translate(alg, mm): return [mm[m] for m in alg.split()]


_PERMS = {}
def perm(m):
    if m not in _PERMS:
        c = Cube(5)
        for s, i in zip(c.stickers, range(N)): s[2] = i
        c.apply(m)
        P = [0] * N
        for p, nv, i in c.stickers: P[SLOT[(tuple(p), tuple(nv))]] = i
        _PERMS[m] = P
    return _PERMS[m]
_PERMS.update(T.PERMS)


def turned(cols, seq):
    for m in seq:
        P = perm(m); cols = [cols[i] for i in P]
    return cols


SINGLE = [f + q for f in "RLUDFBrludfb" for q in ("", "'", "2")]
SETUPS = [[]] + [[f + q] for f in "RLUDFB" for q in ("", "'", "2")]


def seq_perm(seq):
    P = list(range(N))
    for m in seq:
        Q = perm(m); P = [P[i] for i in Q]
    return P


_ALGS = {}
def algs(base):
    """base in each of the 24 ways of holding the cube: [(moves, one permutation for them all)] (made once)."""
    if base not in _ALGS:
        out, seen = [], set()
        for g, mm in T.ROTS:
            alg = [mm[m] for m in base.split()]
            if tuple(alg) in seen: continue
            seen.add(tuple(alg)); out.append((alg, seq_perm(alg)))
        _ALGS[base] = out
    return _ALGS[base]


def apply_perm(cols, P): return [cols[i] for i in P]


def to3(cols):
    """The 3x3 a reduced 5x5 is: its corners, midges (their wings match now), fixed centres."""
    c = Cube(3)
    for s in c.stickers:
        p5 = tuple(2 * v for v in s[0])
        s[2] = cols[SLOT[(p5, tuple(s[1]))]]
    c.index()
    return c


def wing_ok(cols, p):
    """A wing matches its edge's middle piece."""
    m = edge_of(p)
    return all(cols[SLOT[(p, nv)]] == cols[SLOT[(m, nv)]] for nv in NORMALS[p])


# (the checks the edge steps make thousands of times, as slot pairs; Q: look through a permutation)
WCHECK = [tuple(SLOT[(q, nv)] for q in (p, edge_of(p)) for nv in NORMALS[p]) for ps in EDGES.values() for p in ps]
CCHECK = [(b, SLOT[(tuple(4 * v for v in nv), nv)]) for f, nv in FACE_NORMAL.items() for b in FACE_SLOTS[f]]


def wings_ok(cols, Q=None):
    if Q is None: return sum(cols[a] == cols[m] and cols[b] == cols[n] for a, b, m, n in WCHECK)
    return sum(cols[Q[a]] == cols[Q[m]] and cols[Q[b]] == cols[Q[n]] for a, b, m, n in WCHECK)


def centres_ok(cols, Q=None):
    if Q is None: return all(cols[b] == cols[f] for b, f in CCHECK)
    return all(cols[Q[b]] == cols[Q[f]] for b, f in CCHECK)


class Solver5(solve3.Solver):
    TEXTS = TEXTS

    def __init__(self, cube):
        super().__init__(Cube(3))
        self.cols = [cube.at[s][2] for s in T.SLOTS]
        self.live = False

    def do(self, stage, caption, moves, focus=None):
        moves = moves.split() if isinstance(moves, str) else list(moves)
        moves = solve3.simplify(moves)
        self.cols = turned(self.cols, moves)
        if self.live:
            for m in moves: self.c.apply(m)
        stage.add(caption, moves, focus or (self.focus if self.live else None))

    def colours(self): return self.cols

    # -- 1. centres

    def centre_face(self, st, face, colour, locked):
        for _ in range(24):
            cols = self.cols
            todo = [b for b in FACE_SLOTS[face] if cols[b] != colour]
            if not todo: break
            done = {b for b in FACE_SLOTS[face] if cols[b] == colour}
            keep = locked | done
            here = len(done)
            best = None
            for m in SINGLE:
                P = perm(m); new = [cols[i] for i in P]
                if all(new[j] == cols[j] for j in locked) and all(new[j] == colour for j in done) \
                        and sum(1 for b in FACE_SLOTS[face] if new[b] == colour) > here:
                    best = (1, [m]); break
            if best is None:
                for b in todo:
                    for a in range(N):
                        if KIND[a] != "centre" or cols[a] != colour or a in keep: continue
                        for c, n, alg, mm in lookup(T.CENTRE, a, b):
                            if c in keep: continue
                            if best is None or n < best[0]: best = (n, translate(alg, mm))
            if best is None: raise RuntimeError("solve5: no way to the %s centre" % NAMES[colour])
            how = "one turn" if best[0] == 1 else "set up, swap three, undo"
            self.do(st, "A %s piece into the %s: %s" % (NAMES[colour], FACE_WORDS[face], how), best[1])
        if any(self.cols[b] != colour for b in FACE_SLOTS[face]): raise RuntimeError("solve5: %s centre" % NAMES[colour])
        return locked | set(FACE_SLOTS[face])

    def centres(self):
        locked = set()
        st = self.stage("centre_u"); locked = self.centre_face(st, "U", "U", locked)
        st = self.stage("centre_d"); locked = self.centre_face(st, "D", "D", locked)
        st = self.stage("centre_s")
        for f in SIDE_ORDER: locked = self.centre_face(st, f, f, locked)

    # -- 2. edges

    def edges(self):
        st = self.stage("edges")
        for _ in range(60):
            if wings_ok(self.cols) == 24: break
            best = self.cycle(self.cols)
            if best is None:
                alg, what = self.last_edges()
                self.do(st, what, alg)
                continue
            self.do(st, "A %s-%s wing to its edge: set up, swap three, undo" % (NAMES[best[2]], NAMES[best[3]]), best[1])
        if wings_ok(self.cols) != 24: raise RuntimeError("solve5: edges")

    def cycle(self, cols):
        """The shortest 3-cycle that puts a wing by its edge's middle and moves no wing that's right."""
        bad = [p for ps in EDGES.values() for p in ps if not wing_ok(cols, p)]
        locked = {FIRST[SLOT[(p, NORMALS[p][0])]] for ps in EDGES.values() for p in ps if wing_ok(cols, p)}
        best = None
        if True:
            for p in bad:
                m = edge_of(p); n1, n2 = NORMALS[p]
                x, y = cols[SLOT[(m, n1)]], cols[SLOT[(m, n2)]]
                b = SLOT[(p, n1)]
                for q in (q for ps in EDGES.values() for q in ps):
                    if FIRST[SLOT[(q, NORMALS[q][0])]] in locked or q == p: continue
                    for na in NORMALS[q]:
                        a = SLOT[(q, na)]
                        nb = [o for o in NORMALS[q] if o != na][0]
                        if cols[a] != x or cols[SLOT[(q, nb)]] != y: continue
                        for c, n, alg, mm in lookup(T.WING, a, b):
                            if c in locked: continue
                            if best is None or n < best[0]: best = (n, translate(alg, mm), x, y)
        return best

    def last_edges(self):
        """No 3-cycle helps: the last two edges (a slice, outer turns, the slice back) or the parity (one
        edge's wings swapped), in each way of holding the cube, after a setup turn."""
        # (a setup turn and its undoing are outer turns: they move whole edges and centres, so the counts
        # are the same before undoing it)
        cols = self.cols; here = wings_ok(cols)
        for S in SETUPS:
            c0 = turned(cols, S)
            for base in L2E:
                for alg, P in algs(base):
                    if wings_ok(c0, P) > here and centres_ok(c0, P):
                        return solve3.simplify(S + alg + [invert(m) for m in reversed(S)]), "The last edges: slice, swap them over, slice back"
        # two wings swapped, an odd shuffle no 3-cycle undoes: the parity fix once (where it costs least),
        # then 3-cycles again
        cands = []
        for S in SETUPS:
            Si = [invert(m) for m in reversed(S)]
            c0 = turned(cols, S)
            for alg, P in algs(PARITY):
                if centres_ok(c0, P): cands.append((-wings_ok(c0, P), len(S), S + alg + Si, (c0, P, Si)))
        cands.sort(key=lambda t: t[:2])
        for negk, _, seq, (c0, P, Si) in cands:
            if negk == -24 or self.cycle(turned(apply_perm(c0, P), Si)) is not None:          # (it must leave a 3-cycle to do)
                return solve3.simplify(seq), "Parity: two wings swapped (only on big cubes): the fix, then on as before"
        raise RuntimeError("solve5: last edges")

    def run(self):
        self.centres()
        self.edges()
        self.c = to3(self.cols); self.k = self.c.k2; self.live = True
        self.cross(); self.corners(); self.middle(); self.ycross(); self.yedges(); self.ycorners(); self.twist()
        if any(len({self.cols[i] for i in FACE_ALL[f]}) != 1 for f in FACE_ALL):
            raise RuntimeError("solve5: not solved")
        return self.stages


def scramble(rng=random, n=60):
    out = []
    while len(out) < n:
        f = rng.choice("UDFBRLudfbrl")
        if out and out[-1][0].lower() == f.lower(): continue
        out.append(f + rng.choice(("", "'", "2")))
    return out


def solve(cube): return Solver5(cube).run()


if __name__ == "__main__":
    import sys, time
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 50
    rng = random.Random(1)
    tot, t0, longest, par = 0, time.time(), 0, 0
    for i in range(n):
        c = Cube(5); scr = scramble(rng); c.apply(" ".join(scr))
        stages = solve(c)
        k = sum(len(s.moves()) for s in stages)
        tot += k; longest = max(longest, k)
        par += any("Parity" in cap for s in stages for cap, _, _ in s.parts)
        if i == 0:
            for s in stages:
                print("== %s (%d moves, %d parts)" % (s.title, len(s.moves()), len(s.parts)))
                for cap, ms, _ in s.parts[:2]: print("   %-58s %s" % (cap[:58], " ".join(ms)))
    print("%d solves ok, average %.0f moves (longest %d), %.0f ms each; parity in %d" % (n, tot / n, longest, (time.time() - t0) * 1000 / n, par))
