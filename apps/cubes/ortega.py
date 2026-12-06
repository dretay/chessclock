"""The 2x2 by Ortega, the method most 2x2 speedcubers learn after the beginner one: three steps.

1. A white face: the four white stickers on top, in as few turns as it takes (ortega_tables.FACE), the
   corners in any order underneath it (that's left to the last step).
2. Turned over; OLL: the top all yellow, in one algorithm (7 cases).
3. PBL: both layers' corners into place at once, in one algorithm (and a turn of the top or bottom).
"""
import random
import solve3, ortega_tables as T
from puzzle import Cube

METHOD_NAME = "Ortega"
C0 = Cube(2)
SLOTS = [(tuple(p), tuple(nv)) for p, nv, _ in C0.stickers]
SLOT = {s: i for i, s in enumerate(SLOTS)}
NS = len(SLOTS)
FACE_MOVES = [f + q for f in "UDFBRL" for q in ("", "'", "2")]

_P = {}
def perm(m):
    if m not in _P:
        c = Cube(2)
        for s, i in zip(c.stickers, range(NS)): s[2] = i
        c.apply(m)
        P = [0] * NS
        for p, nv, i in c.stickers: P[SLOT[(tuple(p), tuple(nv))]] = i
        _P[m] = P
    return _P[m]


def turned(cols, seq):
    for m in (seq.split() if isinstance(seq, str) else seq):
        P = perm(m); cols = [cols[i] for i in P]
    return cols


TEXTS = {
    "face": ("White face", "Ortega, the speedcubers' 2×2 method. First a white face: the four white "
             "stickers on top, in a few turns. The corners under it can be in any order: that's left for last."),
    "over": ("Turn it over", "White underneath."),
    "oll": ("OLL", "The top all yellow, in one algorithm for this case (there are 7), after lining the top up."),
    "pbl": ("PBL", "Permute both layers: the corners of the top and the bottom into place at once, with one "
            "algorithm, and a turn to line them up. Solved."),
}


def pattern(cols):
    lab = {}
    for c in cols:
        if c not in lab: lab[c] = "abcdef"[len(lab)]
    return "".join(lab[c] for c in cols)


class Solver:
    def __init__(self, cube):
        self.cols = [cube.at[s][2] for s in SLOTS]
        self.stages = []

    def stage(self, key):
        s = solve3.Stage.__new__(solve3.Stage)
        s.key = key; s.title, s.body = TEXTS[key]; s.parts = []
        self.stages.append(s); return s

    def do(self, st, caption, moves):
        moves = solve3.simplify(moves.split() if isinstance(moves, str) else list(moves))
        if not moves: return
        self.cols = turned(self.cols, moves)
        st.add(caption, moves, None)

    def face(self):
        st = self.stage("face")
        moves = []
        for _ in range(8):
            key = tuple(sorted(i for i in range(NS) if self.cols[i] == "U"))
            m = T.FACE[key]
            if not m: break
            moves.append(m); self.cols = turned(self.cols, m)
        st.add("The white face in %d turns" % len(moves), moves, None)

    def last(self, key, table, proj, word):
        st = self.stage(key)
        segs = table.get(proj(self.cols))
        if segs is None: raise RuntimeError("ortega: %s case missing" % key)
        for name, alg in segs:
            if name == "AUF": self.do(st, "Line the top up", alg)
            elif name == "ADF": self.do(st, "Line the bottom up", alg)
            elif name.startswith("bottom"): self.do(st, "PBL, %s: turn over, the top's algorithm, back" % name, alg)
            else: self.do(st, "%s: the %s case" % (word, name.replace("OLL ", "")), alg)

    def run(self):
        self.face()
        self.do(self.stage("over"), "Turn it over: white underneath", "x2")
        top = "D"                                   # (yellow: on top now)
        self.last("oll", T.OLL, lambda c: "".join("1" if c[i] == top else "0" for i in T.TOPL), "OLL")
        self.last("pbl", T.PBL, pattern, "PBL")
        for s in self.stages:
            if not s.parts: s.add("Already done", [], None)
        c = Cube(2)
        if pattern(self.cols) != pattern([f for _, _, f in c.stickers]): raise RuntimeError("ortega: not solved")
        return self.stages


def solve(cube): return Solver(cube).run()
def scramble(rng=random): return solve3.scramble(rng, 11)


if __name__ == "__main__":
    import sys, time
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 1000
    rng = random.Random(1); tot = 0; t0 = time.time(); longest = 0
    for i in range(n):
        c = Cube(2); c.apply(" ".join(scramble(rng)))
        stages = solve(c)
        k = sum(len(s.moves()) for s in stages if s.key != "over"); tot += k; longest = max(longest, k)
        if i == 0:
            for s in stages:
                print("== %s (%d moves)" % (s.title, len(s.moves())))
                for cap, ms, _ in s.parts: print("   %-40s %s" % (cap[:40], " ".join(ms)))
    print("%d solves ok, average %.0f moves (longest %d), %.1f ms each" % (n, tot / n, longest, (time.time() - t0) * 1000 / n))
