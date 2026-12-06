"""CFOP (Fridrich), the 3x3 method most speedcubers use: Cross, F2L, OLL, PLL.

1. Cross: the four white edges at once, in the fewest turns (cfop_cross.bin: how far every placement of
   them is from done; each turn goes one nearer). Done on top here so it can be seen; speedcubers do it
   underneath.
2. Turn it over.
3. F2L (first two layers): each white corner goes in together with the edge above it, a pair at a time:
   the shortest chain of "out, turn the top, in" moves (R U R', F' U' F...) that keeps the cross and the
   pairs already in. Searched here, per pair: it's small.
4. OLL: the top all yellow, in one algorithm (57 cases), after lining the top up.
5. PLL: the top's pieces round to their places, in one algorithm (21 cases), and a last turn of the top.
"""
import heapq, os, random
import solve3, cfop_tables as T
from puzzle import Cube

METHOD_NAME = "CFOP"
HERE = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(HERE, "cfop_cross.bin"), "rb") as _f: CROSS = _f.read()

C0 = Cube(3)
SLOTS = [(tuple(p), tuple(nv)) for p, nv, _ in C0.stickers]
SLOT = {s: i for i, s in enumerate(SLOTS)}
NS = len(SLOTS)
PIECES = {}
for _i, (_p, _n) in enumerate(SLOTS): PIECES.setdefault(_p, []).append(_i)
CENTRE = {f: SLOT[((nv[0] * 2, nv[1] * 2, nv[2] * 2), nv)] for f, nv in
          {"U": (0, 1, 0), "D": (0, -1, 0), "F": (0, 0, 1), "B": (0, 0, -1), "R": (1, 0, 0), "L": (-1, 0, 0)}.items()}
NORMAL = {"U": (0, 1, 0), "D": (0, -1, 0), "F": (0, 0, 1), "B": (0, 0, -1), "R": (1, 0, 0), "L": (-1, 0, 0)}

_P, _W = {}, {}
def perm(m):
    """new[j] = old[P[j]] over the 54 slots, for a move or a sequence (made once)."""
    if m not in _P:
        c = Cube(3)
        for s, i in zip(c.stickers, range(NS)): s[2] = i
        c.apply(m)
        P = [0] * NS
        for p, nv, i in c.stickers: P[SLOT[(tuple(p), tuple(nv))]] = i
        _P[m] = P
    return _P[m]


def where(m):
    """where(m)[s]: the slot the sticker at slot s goes to."""
    if m not in _W:
        P = perm(m); w = [0] * NS
        for j, i in enumerate(P): w[i] = j
        _W[m] = w
    return _W[m]


def turned(cols, seq):
    for m in (seq.split() if isinstance(seq, str) else seq):
        P = perm(m); cols = [cols[i] for i in P]
    return cols


# F2L's moves, about the front-right slot: the top, and "out, turn the top, back" for each side face
F2L_MOVES = [[u] for u in ("U", "U'", "U2")] + [[x, u, x[0] + {"": "'", "'": ""}[x[1:]]] for x in
            ("R", "R'", "F", "F'", "L", "L'", "B", "B'") for u in ("U", "U'", "U2")]
F2L_COST = [len(s) + sum(m[0] in "LB" for m in s) for s in F2L_MOVES]          # (the back and left: harder to see)
CROSS_SLOTS = [i for i, (p, nv) in enumerate(SLOTS) if p[1] == -2 and sum(map(abs, p)) == 4]
SLOT_PIECES = {"FR": ((2, -2, 2), (2, 0, 2)), "FL": ((-2, -2, 2), (-2, 0, 2)), "BR": ((2, -2, -2), (2, 0, -2)), "BL": ((-2, -2, -2), (-2, 0, -2))}
_TOUCH = {}
def touches(k):
    if k not in _TOUCH:
        P = perm(" ".join(F2L_MOVES[k])); _TOUCH[k] = {j for j in range(NS) if P[j] != j}
    return _TOUCH[k]


TEXTS = {
    "cross": ("Cross", "CFOP, the speedcubers' method. First the white cross, all four edges at once and in "
              "as few turns as it takes. (Speedcubers build it underneath; it's on top here, to be seen.)"),
    "over": ("Turn it over", "White underneath, for the rest."),
    "f2l": ("F2L: pair %d", "First two layers: each white corner goes in with the edge above it, as a pair: "
            "join them in the top, then put them in their slot, the way a speedcuber does."),
    "oll": ("OLL", "Orient the last layer: the whole top yellow, with one algorithm for this case (there "
            "are 57), after lining the top up."),
    "pll": ("PLL", "Permute the last layer: its pieces round to their places, one algorithm (21 cases), "
            "and a last turn of the top. Solved."),
}


class Solver:
    def __init__(self, cube):
        self.cols = [cube.at[s][2] for s in SLOTS]
        self.stages = []

    def stage(self, key, n=None):
        s = solve3.Stage.__new__(solve3.Stage)
        s.key = key if n is None else "%s%d" % (key, n)
        title, s.body = TEXTS[key]
        s.title = title % n if n is not None else title
        s.parts = []
        self.stages.append(s); return s

    def do(self, st, caption, moves, focus=None):
        moves = solve3.simplify(moves.split() if isinstance(moves, str) else list(moves))
        if not moves: return
        self.cols = turned(self.cols, moves)
        st.add(caption, moves, focus)

    def centre(self, f): return self.cols[CENTRE[f]]

    # -- cross

    def cross(self):
        st = self.stage("cross")
        white = self.centre("U")
        pos = {s: k for k, s in enumerate(T.EDGE_SLOTS)}
        def state(cols):
            t = []
            for f in "FRBL":
                c = cols[CENTRE[f]]
                for p, ss in PIECES.items():
                    if len(ss) == 2 and sorted(cols[s] for s in ss) == sorted((white, c)):
                        t.append(pos[[s for s in ss if cols[s] == white][0]])
            return t
        def dist(t): return CROSS[((t[0] * 24 + t[1]) * 24 + t[2]) * 24 + t[3]]
        moves = []; cols = self.cols
        t = state(cols)
        while dist(t):
            d = dist(t)
            for m in (f + q for f in "UDFBRL" for q in ("", "'", "2")):
                w = where(m); n = [pos[w[T.EDGE_SLOTS[k]]] for k in t]
                if dist(n) == d - 1: moves.append(m); t = n; break
        self.do(st, "The cross in %d turns: all four white edges" % len(moves), moves)

    # -- F2L

    def solved_slots(self, cols):
        D = cols[CENTRE["D"]]
        out = []
        for name, (cp, ep) in SLOT_PIECES.items():
            ok = all(cols[s] == cols[CENTRE[{(0, 0, 1): "F", (0, 0, -1): "B", (1, 0, 0): "R", (-1, 0, 0): "L", (0, -1, 0): "D"}[SLOTS[s][1]]]]
                     for s in PIECES[cp] + PIECES[ep])
            if ok: out.append(name)
        return out

    def pair_search(self, cols):
        """The cheapest F2L moves for the front-right slot's pair (in this way of holding it), or None."""
        D, Fc, Rc = cols[CENTRE["D"]], cols[CENTRE["F"]], cols[CENTRE["R"]]
        protect = set(CROSS_SLOTS)
        for name in self.solved_slots(cols):
            if name != "FR":
                cp, ep = SLOT_PIECES[name]; protect |= set(PIECES[cp] + PIECES[ep])
        ok = [k for k in range(len(F2L_MOVES)) if not (touches(k) & protect)]
        # the pair's stickers: the corner's D, F, R colours, the edge's F, R
        def find(colours):
            for p, ss in PIECES.items():
                if len(ss) == len(colours) and sorted(cols[s] for s in ss) == sorted(colours):
                    return [[s for s in ss if cols[s] == c][0] for c in colours]
        start = tuple(find((D, Fc, Rc)) + find((Fc, Rc)))
        cp, ep = SLOT_PIECES["FR"]
        goal = (SLOT[(cp, NORMAL["D"])], SLOT[(cp, NORMAL["F"])], SLOT[(cp, NORMAL["R"])], SLOT[(ep, NORMAL["F"])], SLOT[(ep, NORMAL["R"])])
        best = {start: (0, None, None)}; heap = [(0, start)]
        while heap:
            c, st = heapq.heappop(heap)
            if st == goal: break
            if best[st][0] < c or c > 40: continue
            for k in ok:
                w = where(" ".join(F2L_MOVES[k]))
                n = tuple(w[s] for s in st); nc = c + F2L_COST[k]
                if n not in best or nc < best[n][0]:
                    best[n] = (nc, k, st); heapq.heappush(heap, (nc, n))
        if goal not in best: return None
        seq, cur = [], goal
        while best[cur][1] is not None: seq = F2L_MOVES[best[cur][1]] + seq; cur = best[cur][2]
        return best[goal][0], solve3.simplify(seq), (D, Fc, Rc)

    def f2l(self):
        for n in range(1, 5):
            done = self.solved_slots(self.cols)
            if len(done) == 4: break
            best = None
            for r in ("", "y", "y'", "y2"):
                cols = turned(self.cols, r)
                if "FR" in self.solved_slots(cols): continue
                got = self.pair_search(cols)
                if got and (best is None or got[0] + (1 if r else 0) < best[0]): best = (got[0] + (1 if r else 0), r, got[1], got[2])
            if best is None: raise RuntimeError("cfop: no F2L pair")
            _, r, seq, (D, Fc, Rc) = best
            st = self.stage("f2l", len(done) + 1)
            names = solve3.NAMES
            if r: self.do(st, "Turn the cube: the %s-%s slot to the front right" % (names[Fc], names[Rc]), r)
            self.do(st, "The %s-%s pair: join them, then in" % (names[Fc], names[Rc]), seq, tuple(sorted((D, Fc, Rc))))
        if len(self.solved_slots(self.cols)) != 4: raise RuntimeError("cfop: F2L")

    # -- the last layer

    def last(self, key, table, proj):
        st = self.stage(key)
        segs = table.get(proj(self.cols))
        if segs is None: raise RuntimeError("cfop: %s case missing" % key)
        for name, alg in segs:
            if name == "AUF": self.do(st, "Line the top up", alg)
            else: self.do(st, "%s: this case's algorithm" % name, alg)

    def p_oll(self, cols):
        top = cols[CENTRE["U"]]
        return "".join("1" if cols[i] == top else "0" for i in T.LL)

    def p_pll(self, cols):
        cyc = [cols[CENTRE[f]] for f in "FRBL"]
        out = []
        for i in T.LL:
            nv = SLOTS[i][1]
            if nv == (0, 1, 0): continue
            f = {(0, 0, 1): "F", (1, 0, 0): "R", (0, 0, -1): "B", (-1, 0, 0): "L"}[nv]
            out.append(str((cyc.index(cols[i]) - "FRBL".index(f)) % 4) if cols[i] in cyc else "x")
        return "".join(out)

    def run(self):
        self.cross()
        st = self.stage("over"); self.do(st, "Turn it over: white underneath", "x2")
        self.f2l()
        self.last("oll", T.OLL, self.p_oll)
        self.last("pll", T.PLL, self.p_pll)
        for s in self.stages:
            if not s.parts: s.add("Already done", [], None)
        cols = self.cols
        if any(len({cols[i] for i in range(NS) if SLOTS[i][1] == nv}) != 1 for nv in NORMAL.values()):
            raise RuntimeError("cfop: not solved")
        return self.stages


def solve(cube): return Solver(cube).run()
scramble = solve3.scramble


if __name__ == "__main__":
    import sys, time
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 100
    rng = random.Random(1); tot = 0; t0 = time.time(); longest = 0; two = 0
    for i in range(n):
        c = Cube(3); c.apply(" ".join(scramble(rng)))
        stages = solve(c)
        k = sum(len(s.moves()) for s in stages if s.key != "over"); tot += k; longest = max(longest, k)
        if i == 0:
            for s in stages:
                print("== %s (%d moves)" % (s.title, len(s.moves())))
                for cap, ms, _ in s.parts[:3]: print("   %-46s %s" % (cap[:46], " ".join(ms)))
    print("%d solves ok, average %.0f moves (longest %d), %.1f ms each" % (n, tot / n, longest, (time.time() - t0) * 1000 / n))
