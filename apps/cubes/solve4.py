"""The 4x4's beginner method, reduction: make it a 3x3, then solve it as one.

1. Centres: white on top, yellow underneath, then green, red, blue, orange round the sides. Each piece
   comes in with a 3-cycle (tables4.py: set up, swap three pieces, undo; nothing else moves), or with
   a single turn when one does it.
2. Edges: each edge is two pieces; bring every piece next to its twin, three at a time (the tables'
   edge 3-cycles leave the centres solved).
3. The 3x3's own steps (solve3.py), on a 3x3 "view" of the 4x4, turning only outer layers; and the two
   things only a 4x4 can do: one edge flipped (OLL parity, in the yellow cross) and two edges swapped
   (PLL parity, before the yellow edges), each with its own algorithm.
"""
import random
import solve3, tables4 as T
from puzzle import Cube, FACE_NORMAL, invert

NAMES = solve3.NAMES
OLL_PARITY = "r2 B2 U2 l U2 r' U2 r U2 F2 r F2 l' B2 r2"     # flips the front-top edge, nothing else
PLL_PARITY = "r2 U2 r2 Uw2 r2 u2"                            # swaps the front-top and back-top edges
L2E = ["d R F' U R' F d'", "d' R F' U R' F d", "u' R U R' F R' F' R u", "u R U R' F R' F' R u'",
       "d F' R U' R' F d'", "d' F' R U' R' F d", "d R L' U2 R' L d'", "d' R L' U2 R' L d", "d2 R L' U2 R' L d2"]                      # (the last two edges, as people pair them)

N = len(T.SLOTS)
SLOT = {s: i for i, s in enumerate(T.SLOTS)}
INV = []
for g, mm in T.ROTS:
    inv = [0] * N
    for i, j in enumerate(g): inv[j] = i
    INV.append(inv)
def _ones(p): return sum(abs(c) == 3 for c in p)
KIND = ["centre" if _ones(p) == 1 else ("wing" if _ones(p) == 2 else "corner") for p, _ in T.SLOTS]
PIECE = {}
for i, (p, n) in enumerate(T.SLOTS): PIECE.setdefault(p, []).append(i)
FIRST = [min(PIECE[T.SLOTS[i][0]]) for i in range(N)]
FACE_SLOTS = {f: [i for i in range(N) if KIND[i] == "centre" and T.SLOTS[i][1] == nv] for f, nv in FACE_NORMAL.items()}


def edge_of(p):
    """The edge a wing piece (position) is on: its ±1 coordinate made 0."""
    return tuple(0 if abs(c) == 1 else c for c in p)


EDGES = {}
for i in range(N):
    if KIND[i] == "wing" and FIRST[i] == i: EDGES.setdefault(edge_of(T.SLOTS[i][0]), []).append(T.SLOTS[i][0])

FACE_ALL = {f: [i for i in range(N) if T.SLOTS[i][1] == nv] for f, nv in FACE_NORMAL.items()}
WING_SLOTS = {p: [(nv, SLOT[(p, nv)]) for (q, nv) in T.SLOTS if q == p] for p, _ in T.SLOTS}
EDGE_SLOTS = [tuple(tuple(SLOT[(p, nv)] for nv in sorted(n for (q, n) in T.SLOTS if q == ps[0])) for p in ps)
              for ps in EDGES.values()]

TEXTS = {
    "centre_u": ("White centre",
                 "A 4×4 has no fixed centres: build them first. Bring the four white centre pieces to the "
                 "top, a few at a time: a turn or two, or set up, swap three pieces, undo."),
    "centre_d": ("Yellow centre",
                 "Opposite white: the four yellow pieces to the bottom, without disturbing the white ones."),
    "centre_s": ("Side centres",
                 "Green in front, then red to its right, blue at the back and orange on the left: the order "
                 "they have on a solved cube."),
    "edges": ("Pair the edges",
              "Each edge is two pieces: bring every piece next to its twin, three at a time. The swaps leave "
              "the centres alone."),
    "cross": ("White cross",
              "Now it's a 3×3: turn only the outer layers. Hold white on top and bring each white edge up "
              "beside the white centre."),
}
SIDE_ORDER = ["F", "R", "B", "L"]
FACE_WORDS = {"U": "top", "D": "bottom", "F": "front", "B": "back", "R": "right", "L": "left"}


def lookup(table, a, b):
    """[(c, length, algorithm as stored, its renaming)] for "the sticker at slot a goes to slot b" (c: where
    b's piece goes); translate(alg, mm) makes the one picked."""
    r, a0 = T.CANON[a]; g, mm = T.ROTS[r]
    wing = table is T.WING
    return [(FIRST[g[c0]] if wing else g[c0], alg.count(" ") + 1, alg, mm) for c0, alg in table.get((a0, INV[r][b]), {}).items()]


def translate(alg, mm):
    return [mm[m] for m in alg.split()]


_PERMS = {}
def perm(m):
    """new[j] = old[P[j]] over the slots, for one turn (made once)."""
    if m not in _PERMS:
        c = Cube(4)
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


def to3(cols):
    """The 3x3 a reduced 4x4 is (its colours by slot): its corners, an edge's pieces (both the same now), a centre's."""
    c = Cube(3)
    for s in c.stickers:
        p4 = tuple(3 if v == 2 else (-3 if v == -2 else 1) for v in s[0])
        s[2] = cols[SLOT[(p4, tuple(s[1]))]]
    c.index()
    return c


class Solver4(solve3.Solver):
    TEXTS = TEXTS
    L2E_CAPTION = "The last two edges: slice, swap them over, slice back"

    def __init__(self, cube):
        super().__init__(Cube(3))                   # (the 3x3 view: made once the 4x4 is reduced)
        self.cols = [cube.at[s][2] for s in T.SLOTS]   # (the 4x4: its colours, slot by slot)
        self.live = False                           # (moves go to the view too, from the 3x3 steps on)

    def do(self, stage, caption, moves, focus=None):
        moves = moves.split() if isinstance(moves, str) else list(moves)
        moves = solve3.simplify(moves)
        self.cols = turned(self.cols, moves)
        if self.live:
            for m in moves: self.c.apply(m)
        stage.add(caption, moves, focus or (self.focus if self.live else None))

    def colours(self):
        return self.cols

    # -- 1. centres

    def centre_face(self, st, face, colour, locked):
        """Fill a face's centre with colour; locked: slots that mustn't change (they're done)."""
        for _ in range(12):
            cols = self.colours()
            todo = [b for b in FACE_SLOTS[face] if cols[b] != colour]
            if not todo: break
            done = {b for b in FACE_SLOTS[face] if cols[b] == colour}
            keep = locked | done
            here = sum(1 for b in FACE_SLOTS[face] if cols[b] == colour)
            # a single turn that brings more in and keeps what's done
            best = None
            for m in SINGLE:
                P = perm(m); new = [cols[i] for i in P]
                if all(new[j] == cols[j] for j in locked) and sum(1 for b in FACE_SLOTS[face] if new[b] == colour) > here \
                        and all(new[j] == colour for j in done):
                    best = (1, m); break
            if best is None:
                for b in todo:
                    for a in range(N):
                        if KIND[a] != "centre" or cols[a] != colour or a in keep: continue
                        for c, n, alg, mm in lookup(T.CENTRE, a, b):
                            if c in keep: continue
                            if best is None or n < best[0]: best = (n, translate(alg, mm))
            if best is None: raise RuntimeError("solve4: no way to the %s centre" % NAMES[colour])
            how = "one turn" if best[0] == 1 else "set up, swap three, undo"
            self.do(st, "A %s piece into the %s: %s" % (NAMES[colour], FACE_WORDS[face], how), best[1])
        if any(self.colours()[b] != colour for b in FACE_SLOTS[face]): raise RuntimeError("solve4: %s centre" % NAMES[colour])
        return locked | set(FACE_SLOTS[face])

    def centres(self):
        locked = set()
        st = self.stage("centre_u"); locked = self.centre_face(st, "U", "U", locked)
        st = self.stage("centre_d"); locked = self.centre_face(st, "D", "D", locked)
        st = self.stage("centre_s")
        for f in SIDE_ORDER: locked = self.centre_face(st, f, f, locked)

    # -- 2. edges

    def wings(self, pos):
        cols = self.cols
        return [(nv, cols[i]) for nv, i in WING_SLOTS[pos]]

    def paired(self, e):
        p1, p2 = EDGES[e]
        return sorted(self.wings(p1)) == sorted(self.wings(p2))

    def edges(self):
        st = self.stage("edges")
        for _ in range(30):
            todo = [e for e in EDGES if not self.paired(e)]
            if not todo: break
            locked = {FIRST[SLOT[(p, nv)]] for e in EDGES if self.paired(e) for p in EDGES[e] for nv, _ in self.wings(p)}
            best = None
            by_colours = {}
            for es in EDGES.values():
                for p in es: by_colours.setdefault(frozenset(f for _, f in self.wings(p)), []).append(p)
            for e in todo:
                for keep, other in (EDGES[e], EDGES[e][::-1]):
                    w = self.wings(keep)
                    (n1, x), (n2, y) = w
                    # its twin: the other piece with these colours
                    twin = [p for p in by_colours[frozenset((x, y))] if p != keep][0]
                    a = SLOT[(twin, [nv for nv, f in self.wings(twin) if f == x][0])]
                    b = SLOT[(other, n1)]
                    for c, n, alg, mm in lookup(T.WING, a, b):
                        if c in locked or c == FIRST[SLOT[(keep, n1)]]: continue
                        if best is None or n < best[0]: best = (n, translate(alg, mm), x, y)
            if best is None:
                alg = self.last_two()
                self.do(st, self.L2E_CAPTION, alg)
                continue
            self.do(st, "Pair the %s-%s edge: set up, swap three, undo" % (NAMES[best[2]], NAMES[best[3]]), best[1])
        if not all(self.paired(e) for e in EDGES): raise RuntimeError("solve4: edges")

    def paired_count(self, cols):
        n = 0
        for p1, p2 in EDGE_SLOTS: n += all(cols[a] == cols[b] for a, b in zip(p1, p2))
        return n

    def last_two(self):
        """Two edges left, crossed (no 3-cycle does it): the standard last-two-edges algorithms (a slice
        turn, a few outer turns, the slice back), in each way of holding the cube, after a setup turn."""
        cols = self.colours(); here = self.paired_count(cols)
        for S in [[]] + [[f + q] for f in "RLUDFB" for q in ("", "'", "2")]:      # (no setup turn if it can)
            c0 = turned(cols, S)
            for base in L2E:
                for g, mm in T.ROTS:
                    alg = [mm[m] for m in base.split()]
                    c = turned(c0, alg)
                    if self.paired_count(c) > here and all(c[b] == f for f, bs in FACE_SLOTS.items() for b in bs):
                        return solve3.simplify(S + alg + [invert(m) for m in reversed(S)])
        raise RuntimeError("solve4: last two edges")

    # -- 3. as a 3x3, with the 4x4's two parities

    def oll_parity(self, st):
        # (an edge without yellow up to the front, then flip it)
        for u in ("", "U", "U2", "U'"):
            t = self.c.copy()
            if u: t.apply(u)
            if t.colour_at((0, 2, 2), (0, 1, 0)) != "D": break
        if u: self.do(st, "Turn the top: a flipped edge in front", u)
        self.live = False
        self.do(st, "Parity: one edge flipped (only on a 4×4): the flip fix", OLL_PARITY)
        self.c = to3(self.cols); self.live = True

    def top_parity_ok(self):
        """The top's edges and corners are both an even or both an odd shuffle (a 3x3's always are)."""
        k = self.k
        corners = [(k, k), (k, -k), (-k, -k), (-k, k)]
        def edges_even(cube):
            home = {}
            for f in "FRBL":
                nv = FACE_NORMAL[f]; p = (nv[0] * k, k, nv[2] * k)
                side = cube.colour_at(p, nv)
                home[f] = [g for g in "FRBL" if cube.centre(g) == side][0]
            seen, swaps = set(), 0
            for f in "FRBL":
                n = 0
                while f not in seen: seen.add(f); f = home[f]; n += 1
                if n: swaps += n - 1
            return swaps % 2 == 0
        return edges_even(self.c) == self.corners_even(self.c, corners)

    def pll_parity(self, st):
        self.live = False
        self.do(st, "Parity: two edges swapped (only on a 4×4): the swap fix", PLL_PARITY)
        self.c = to3(self.cols); self.live = True

    def run(self):
        self.centres()
        self.edges()
        self.c = to3(self.cols); self.k = self.c.k2; self.live = True
        self.cross(); self.corners(); self.middle(); self.ycross(); self.yedges(); self.ycorners(); self.twist()
        if any(len({self.cols[i] for i in FACE_ALL[f]}) != 1 for f in FACE_ALL):      # (each face one colour)
            raise RuntimeError("solve4: not solved")
        return self.stages


def scramble(rng=random, n=40):
    out = []
    while len(out) < n:
        f = rng.choice("UDFBRLudfbrl")
        if out and out[-1][0].lower() == f.lower(): continue
        out.append(f + rng.choice(("", "'", "2")))
    return out


def solve(cube):
    return Solver4(cube).run()


if __name__ == "__main__":
    import sys, time
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 50
    rng = random.Random(1)
    tot, t0, longest, par = 0, time.time(), 0, [0, 0]
    for i in range(n):
        c = Cube(4); scr = scramble(rng); c.apply(" ".join(scr))
        stages = solve(c)
        k = sum(len(s.moves()) for s in stages)
        tot += k; longest = max(longest, k)
        caps = [cap for s in stages for cap, _, _ in s.parts]
        par[0] += any("edge flipped" in c for c in caps); par[1] += any("edges swapped" in c for c in caps)
        if i == 0:
            print("scramble:", " ".join(scr))
            for s in stages:
                print("== %s (%d moves)" % (s.title, len(s.moves())))
                for cap, ms, _ in s.parts[:4]: print("   %-62s %s" % (cap[:62], " ".join(ms)))
                if len(s.parts) > 4: print("   ... %d parts" % len(s.parts))
    print("%d solves ok, average %.0f moves (longest %d), %.0f ms each; edge-flip parity %d, edge-swap parity %d" % (
        n, tot / n, longest, (time.time() - t0) * 1000 / n, par[0], par[1]))
