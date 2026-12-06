"""Makes ortega_tables.py: the 2x2's Ortega method as tables.

FACE: every way the four white stickers can lie -> the next turn towards a white top (any order of the
    corners under it: that's Ortega's first step), "" when it's there.
OLL: the top's yellow pattern (white underneath) -> algorithms (7 cases, each in one).
PBL: both layers' corners at once -> algorithms (a case is the colours' pattern, so how the cube is
    turned doesn't matter): top and bottom swaps, adjacent or diagonal, in one algorithm (and a top/bottom
    turn to line them up).

    python3 apps/cubes/tools/make_ortega.py
"""
import heapq, os, sys, time
from collections import deque
HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
sys.path.insert(0, APP)
from puzzle import Cube

OLL = {"Sune": "R U R' U R U2 R'", "Antisune": "R U2 R' U' R U' R'", "H": "R U2 R' U' R U R' U' R U' R'",
       "Pi": "R U2 R2 U' R2 U' R2 U2 R", "U": "F R U R' U' F'", "T": "R U R' U' R' F R F'", "L": "F R' F' R U R U' R'"}
TOP = {"top adjacent swap": "R U R' U' R' F R2 U' R' U' R U R' F'",
       "top diagonal swap": "F R U' R' U' R U R' F' R U R' U' R' F R F'"}
PBL = dict(TOP)
PBL.update({"bottom " + k[4:]: "x2 " + v + " x2" for k, v in TOP.items()})
PBL.update({"two adjacent swaps": "R2 U' B2 U2 R2 U' R2", "two diagonal swaps": "R2 F2 R2",
            "top adjacent, bottom diagonal": "R U' R F2 R' U R'",
            "top diagonal, bottom adjacent": "x2 R U' R F2 R' U R' x2"})

C = Cube(2)
SLOTS = [(tuple(p), tuple(nv)) for p, nv, _ in C.stickers]
SLOT = {s: i for i, s in enumerate(SLOTS)}
NS = len(SLOTS)
SOLVED = [f for _, _, f in C.stickers]
UP = [i for i, (p, nv) in enumerate(SLOTS) if nv == (0, 1, 0)]
TOPL = [i for i, (p, nv) in enumerate(SLOTS) if p[1] > 0]
BOTL = [i for i, (p, nv) in enumerate(SLOTS) if p[1] < 0]
MOVES = [f + q for f in "UDFBRL" for q in ("", "'", "2")]


def perm(seq):
    c = Cube(2)
    for s, i in zip(c.stickers, range(NS)): s[2] = i
    c.apply(seq)
    P = [0] * NS
    for p, nv, i in c.stickers: P[SLOT[(tuple(p), tuple(nv))]] = i
    return tuple(P)


def where(seq):
    P = perm(seq); w = [0] * NS
    for j, i in enumerate(P): w[i] = j
    return w


def face_table():
    """BFS back from every white-top state (as the set of the white stickers' slots)."""
    W = {m: where(m) for m in MOVES}
    goal = tuple(sorted(UP))
    dist = {goal: 0}; q = deque([goal])
    while q:
        s = q.popleft()
        for m in MOVES:
            n = tuple(sorted(W[m][i] for i in s))
            if n not in dist: dist[n] = dist[s] + 1; q.append(n)
    out = {}
    for s, d in dist.items():
        if d == 0: out[s] = ""; continue
        out[s] = min((m for m in MOVES if dist.get(tuple(sorted(W[m][i] for i in s)), 99) == d - 1), key=lambda m: (m[-1] in "2'", m))
    print("face: %d ways, up to %d turns" % (len(out), max(dist.values())), file=sys.stderr)
    return out


def inv(P):
    out = [0] * NS
    for j, i in enumerate(P): out[i] = j
    return out


def table(name, lib, proj, start_cols):
    """Dijkstra back from the goal: every case -> the cheapest chain of the library's algorithms."""
    g = proj(start_cols)
    best = {g: (0, None, None, start_cols)}; heap = [(0, 0, g)]; n = 0
    invs = [inv(P) for _, _, P in lib]
    while heap:
        c, _, k = heapq.heappop(heap)
        if best[k][0] < c: continue
        cols = best[k][3]
        for (nm, alg, P), Pi in zip(lib, invs):
            prev = [cols[j] for j in Pi]
            pk = proj(prev); nc = c + (1 if nm in ("AUF", "ADF") else 100 + len(alg.split()))
            if pk not in best or nc < best[pk][0]:
                n += 1; best[pk] = (nc, (nm, alg), k, prev); heapq.heappush(heap, (nc, n, pk))
    out = {}
    for k in best:
        segs, cur = [], k
        while best[cur][1] is not None: segs.append(best[cur][1]); cur = best[cur][2]
        out[k] = segs
    na = [sum(1 for s in v if s[0] not in ("AUF", "ADF")) for v in out.values()]
    print("%s: %d cases, %d in one algorithm, %d in two, %d more" % (name, len(out), na.count(1), na.count(2), sum(a > 2 for a in na)), file=sys.stderr)
    return out


def main():
    t0 = time.time()
    FACE = face_table()
    # (white on the bottom from here: the cube turned over)
    base = [f for f in SOLVED]
    over = perm("x2"); base = [base[i] for i in over]
    top_colour = base[UP[0]]
    def keeps_bottom(P): return all(P[i] == i for i in BOTL)
    oll_lib = []
    for nm, alg in OLL.items():
        P = perm(alg)
        assert keeps_bottom(P), nm
        oll_lib.append(("OLL " + nm, alg, P))
    oll_lib += [("AUF", m, perm(m)) for m in ("U", "U'", "U2")]
    def p_oll(cols): return "".join("1" if cols[i] == top_colour else "0" for i in TOPL)
    OLLT = table("OLL", oll_lib, p_oll, base)
    # PBL: colours as a pattern (first-seen relabelled), both layers' sides only
    def p_pbl(cols):
        lab = {}
        for c in cols:
            if c not in lab: lab[c] = "abcdef"[len(lab)]
        return "".join(lab[c] for c in cols)
    pbl_lib = []
    for nm, alg in PBL.items():
        P = perm(alg)
        pbl_lib.append((nm, alg, P))
    pbl_lib += [("AUF", m, perm(m)) for m in ("U", "U'", "U2")] + [("ADF", m, perm(m)) for m in ("D", "D'", "D2")]
    PBLT = table("PBL", pbl_lib, p_pbl, base)
    out = os.path.join(APP, "ortega_tables.py")
    with open(out, "w") as f:
        f.write('"""The 2x2\'s Ortega method (made by tools/make_ortega.py: don\'t edit); used by ortega.py."""\n')
        f.write("FACE = {\n")
        for k, v in sorted(FACE.items()): f.write("    %r: %r,\n" % (k, v))
        f.write("}\n")
        f.write("TOPL = %r\n" % (TOPL,))
        for name, t in (("OLL", OLLT), ("PBL", PBLT)):
            f.write("%s = {\n" % name)
            for k, v in sorted(t.items()): f.write("    %r: %r,\n" % (k, v))
            f.write("}\n")
    print("wrote %s, %d bytes (%.0f s)" % (out, os.path.getsize(out), time.time() - t0), file=sys.stderr)


if __name__ == "__main__":
    main()
