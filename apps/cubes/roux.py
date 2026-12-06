"""The 3x3 by Roux, the other method speedcubers use: blocks, then the corners, then six edges with
the middle slice. Fewer turns than CFOP, and the last step uses only M and U.

1. First block: a 1x2x3 on the left (orange, yellow underneath): its front square (an edge and a pair),
   then its back pair. Distance tables (roux.bin): each turn goes one nearer.
2. Second block: the same on the right (red), with R, U and M only: they leave the first block alone.
3. CMLL: the top corners, with the middle slice free to be anything (algorithms, roux_tables.CMLL).
4. The last six edges, M and U only: every edge good (its white or yellow up or down), then the top's
   left and right edges in place, then the middle.
"""
import os, random, zlib
import solve3, roux_tables as T
from puzzle import Cube

METHOD_NAME = "Roux"
HERE = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(HERE, "roux.bin"), "rb") as _f: BLOB = zlib.decompress(_f.read())

C0 = Cube(3)
SLOTS = [(tuple(p), tuple(nv)) for p, nv, _ in C0.stickers]
SLOT = {s: i for i, s in enumerate(SLOTS)}
NS = len(SLOTS)
SOLVED = [f for _, _, f in C0.stickers]
PIECES = {}
for _i, (_p, _n) in enumerate(SLOTS): PIECES.setdefault(_p, []).append(_i)
HOME_PIECE = {i: frozenset(SOLVED[j] for j in PIECES[SLOTS[i][0]]) for i in range(NS)}

_P, _W = {}, {}
def perm(m):
    if m not in _P:
        c = Cube(3)
        for s, i in zip(c.stickers, range(NS)): s[2] = i
        c.apply(m)
        P = [0] * NS
        for p, nv, i in c.stickers: P[SLOT[(tuple(p), tuple(nv))]] = i
        _P[m] = P
    return _P[m]


def where(m):
    if m not in _W:
        P = perm(m); w = [0] * NS
        for j, i in enumerate(P): w[i] = j
        _W[m] = w
    return _W[m]


def turned(cols, seq):
    for m in (seq.split() if isinstance(seq, str) else seq):
        P = perm(m); cols = [cols[i] for i in P]
    return cols


def locate(cols, home):
    """The slot the sticker that belongs at slot home is in now (found by its piece's colours)."""
    want, colour = HOME_PIECE[home], SOLVED[home]
    for p, ss in PIECES.items():
        if len(ss) == len(want) and frozenset(cols[s] for s in ss) == want:
            return [s for s in ss if cols[s] == colour][0]


class Table:
    """A distance table over where some stickers are (make_roux.tracked_table)."""
    def __init__(self, name):
        m = T.TABLES[name]
        self.d = BLOB[m["offset"]:m["offset"] + m["size"]]
        self.home, self.moves = m["home"], m["moves"]
        self.num = [{s: i for i, s in enumerate(p)} for p in m["places"]]
        self.radix = [len(p) for p in m["places"]]

    def dist(self, t):
        k = 0
        for v, n, r in zip(t, self.num, self.radix): k = k * r + n[v]
        return self.d[k]

    def walk(self, cols):
        t = tuple(locate(cols, h) for h in self.home)
        out = []
        d = self.dist(t)
        if d == 255: raise RuntimeError("roux: a block can't be reached")
        while d:
            for m in self.moves:
                w = where(m); u = tuple(w[s] for s in t)
                if self.dist(u) == d - 1: out.append(m); t, d = u, d - 1; break
        return out


FACT = [1, 1, 2, 6, 24, 120, 720]
LSE_POS = [SLOTS[s][0] for s in T.LSE["edges"]]


def lse_index(slots):
    places, flips = [], 0
    for s in slots[:6]:
        p, nv = SLOTS[s]
        places.append(LSE_POS.index(p)); flips = flips * 2 + (0 if nv[1] != 0 else 1)
    k = 0
    for i in range(6): k += sum(1 for j in range(i + 1, 6) if places[j] < places[i]) * FACT[5 - i]
    return ((k * 64 + flips) * 4 + T.LSE["centres"].index(slots[6])) * 4 + T.LSE["corners"].index(slots[7])


LSE_MOVES = ["M", "M'", "M2", "U", "U'", "U2"]
_TABLES = {}
def table(name):
    if name not in _TABLES: _TABLES[name] = Table(name) if name in T.TABLES and "home" in T.TABLES[name] else None
    return _TABLES[name]


TEXTS = {
    "fb": ("First block", "Roux, the other speedcubers' method. First a 1×2×3 block on the left: orange, with "
           "yellow underneath. Its front square, then the back pair: few turns, but only by looking ahead."),
    "sb": ("Second block", "The same block on the right, red, using only R, U and the middle slice M: they "
           "leave the first block alone."),
    "cmll": ("CMLL", "The top corners, in their places and white up, with one or two algorithms. The middle "
             "slice can be anything for now: the edges are last."),
    "eo": ("Last six edges: orient", "Six edges left, and only M and U from here. First every one good: its "
           "white or yellow facing up or down."),
    "lr": ("Last six edges: left & right", "The top's left and right edges into their places."),
    "l4e": ("Last six edges: the middle", "The last four, all in the middle slice: M and U2. Solved."),
}


class Solver:
    def __init__(self, cube):
        self.cols = [cube.at[s][2] for s in SLOTS]
        self.stages = []

    def stage(self, key):
        s = solve3.Stage.__new__(solve3.Stage)
        s.key = key; s.title, s.body = TEXTS[key]; s.parts = []
        self.stages.append(s); return s

    def do(self, st, caption, moves, focus=None):
        moves = solve3.simplify(list(moves))
        if not moves: return
        self.cols = turned(self.cols, moves)
        st.add(caption, moves, focus)

    def block(self, key, parts):
        st = self.stage(key)
        for name, caption, focus in parts:
            self.do(st, caption, Table(name).walk(self.cols), focus)

    def cmll(self):
        st = self.stage("cmll")
        segs = T.CMLL.get("".join(self.cols[i] for i in T.U_CORNER_SLOTS))
        if segs is None: raise RuntimeError("roux: CMLL case missing")
        for name, alg in segs:
            if name == "AUF": self.do(st, "Line the corners up", alg.split())
            else: self.do(st, "The corners: %s's algorithm" % name.replace(" perm", "-perm"), alg.split())

    def lse(self):
        homes = T.LSE["edges"] + [T.LSE["centres"][0], T.LSE["corners"][0]]
        for key, name, caption in (("eo", "lse_eo", "Every edge good"), ("lr", "lse_lr", "Left and right edges in"),
                                   ("l4e", "lse", "The middle four, and done")):
            st = self.stage(key)
            m = T.TABLES[name]; d = BLOB[m["offset"]:m["offset"] + m["size"]]
            t = [locate(self.cols, h) for h in homes]
            # (the U centre and a top corner: the stickers themselves)
            t[6] = [s for s in T.LSE["centres"] if self.cols[s] == SOLVED[T.LSE["centres"][0]]][0]
            t[7] = locate(self.cols, T.LSE["corners"][0])
            k = d[lse_index(t)]; out = []
            if k == 255: raise RuntimeError("roux: the last six edges")
            while k:
                for mv in LSE_MOVES:
                    w = where(mv); u = [w[s] for s in t]
                    if d[lse_index(u)] == k - 1: out.append(mv); t, k = u, k - 1; break
            self.do(st, caption, out)

    def run(self):
        self.block("fb", [("fb_a", "The front square: the bottom-left edge, a corner and an edge", ("D", "F", "L")),
                          ("fb_b", "The back pair: in with R, U, B and M", ("D", "B", "L"))])
        self.block("sb", [("sb_a", "The front square, with R, U and M", ("D", "F", "R")),
                          ("sb", "The back pair, still R, U and M", ("D", "B", "R"))])
        self.cmll()
        self.lse()
        for s in self.stages:
            if not s.parts: s.add("Already done", [], None)
        if self.cols != SOLVED: raise RuntimeError("roux: not solved")
        return self.stages


def solve(cube): return Solver(cube).run()
scramble = solve3.scramble


if __name__ == "__main__":
    import sys, time
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 300
    rng = random.Random(1); tot = 0; t0 = time.time(); longest = 0; per = {}
    for i in range(n):
        c = Cube(3); c.apply(" ".join(scramble(rng)))
        stages = solve(c)
        for s in stages: per[s.key] = per.get(s.key, 0) + len(s.moves())
        k = sum(len(s.moves()) for s in stages); tot += k; longest = max(longest, k)
        if i == 0:
            for s in stages:
                print("== %s (%d moves)" % (s.title, len(s.moves())))
                for cap, ms, _ in s.parts: print("   %-44s %s" % (cap[:44], " ".join(ms)))
    print("per step:", ", ".join("%s %.1f" % (k, v / n) for k, v in per.items()))
    print("%d solves ok, average %.0f moves (longest %d), %.1f ms each" % (n, tot / n, longest, (time.time() - t0) * 1000 / n))
