"""Makes the CFOP method's tables (searches too big for the board):

cfop_cross.bin: how many turns each placement of the four white edges is from the white cross (on top):
    a byte for each (a, b, c, d), the white stickers' slots (0..23) of the white-green, white-red,
    white-blue and white-orange edges; 255 where it can't be. The board walks down it, a turn at a time.
cfop_tables.py: OLL and PLL: every last-layer case -> its algorithm(s), from the standard sets (each
    checked here: an algorithm that disturbs the first two layers is dropped, and said so). A case no
    one algorithm solves gets two (the search finds the shortest chain of them).

    python3 apps/cubes/tools/make_cfop.py
"""
import heapq, os, sys, time
from collections import deque
HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
sys.path.insert(0, APP)
from puzzle import Cube

OLL = {
    1: "R U2 R2 F R F' U2 R' F R F'", 2: "F R U R' U' F' f R U R' U' f'", 3: "f R U R' U' f' U' F R U R' U' F'",
    4: "f R U R' U' f' U F R U R' U' F'", 5: "r' U2 R U R' U r", 6: "r U2 R' U' R U' r'", 7: "r U R' U R U2 r'",
    8: "r' U' R U' R' U2 r", 9: "R U R' U' R' F R2 U R' U' F'", 10: "R U R' U R' F R F' R U2 R'",
    11: "r' R2 U R' U R U2 R' U M'", 12: "M' R' U' R U' R' U2 R U' R r'", 13: "F U R U' R2 F' R U R U' R'",
    14: "R' F R U R' F' R F U' F'", 15: "r' U' r R' U' R U r' U r", 16: "r U r' R U R' U' r U' r'",
    17: "R U R' U R' F R F' U2 R' F R F'", 18: "r U R' U R U2 r2 U' R U' R' U2 r",
    19: "r' R U R U R' U' M' R' F R F'", 20: "r U R' U' M2 U R U' R' U' M'", 21: "R U2 R' U' R U R' U' R U' R'",
    22: "R U2 R2 U' R2 U' R2 U2 R", 23: "R2 D' R U2 R' D R U2 R", 24: "r U R' U' r' F R F'",
    25: "F' r U R' U' r' F R", 26: "R U2 R' U' R U' R'", 27: "R U R' U R U2 R'", 28: "r U R' U' M U R U' R'",
    29: "R U R' U' R U' R' F' U' F R U R'", 30: "F R' F R2 U' R' U' R U R' F2", 31: "R' U' F U R U' R' F' R",
    32: "L U F' U' L' U L F L'", 33: "R U R' U' R' F R F'", 34: "R U R2 U' R' F R U R U' F'",
    35: "R U2 R2 F R F' R U2 R'", 36: "L' U' L U' L' U L U L F' L' F", 37: "F R' F' R U R U' R'",
    38: "R U R' U R U' R' U' R' F R F'", 39: "L F' L' U' L U F U' L'", 40: "R' F R U R' U' F' U R",
    41: "R U R' U R U2 R' F R U R' U' F'", 42: "R' U' R U' R' U2 R F R U R' U' F'", 43: "F' U' L' U L F",
    44: "F U R U' R' F'", 45: "F R U R' U' F'", 46: "R' U' R' F R F' U R", 47: "R' U' R' F R F' R' F R F' U R",
    48: "F R U R' U' R U R' U' F'", 49: "r U' r2 U r2 U r2 U' r", 50: "r' U r2 U' r2 U' r2 U r'",
    51: "F U R U' R' U R U' R' F'", 52: "R U R' U R U' B U' B' R'", 53: "r' U' R U' R' U R U' R' U2 r",
    54: "r U R' U R U' R' U R U2 r'", 55: "R' F R U R U' R2 F' R2 U' R' U R U R'",
    56: "r' U' r U' R' U R U' R' U R r' U r", 57: "R U R' U' M' U R U' r'",
}
PLL = {
    "Aa": "x R' U R' D2 R U' R' D2 R2 x'", "Ab": "x R2 D2 R U R' D2 R U' R x'",
    "E": "x' R U' R' D R U R' D' R U R' D R U' R' D' x", "F": "R' U' F' R U R' U' R' F R2 U' R' U' R U R' U R",
    "Ga": "R2 U R' U R' U' R U' R2 U' D R' U R D'", "Gb": "R' U' R U D' R2 U R' U R U' R U' R2 D",
    "Gc": "R2 U' R U' R U R' U R2 U D' R U' R' D", "Gd": "R U R' U' D R2 U' R U' R' U R' U R2 D'",
    "H": "M2 U M2 U2 M2 U M2", "Ja": "L' U' L F L' U' L U L F' L2 U L", "Jb": "R U R' F' R U R' U' R' F R2 U' R'",
    "Na": "R U R' U R U R' F' R U R' U' R' F R2 U' R' U2 R U' R'", "Nb": "R' U R U' R' F' U' F R U R' F R' F' R U' R",
    "Ra": "R U' R' U' R U R D R' U' R D' R' U2 R'", "Rb": "R2 F R U R U' R' F' R U2 R' U2 R",
    "T": "R U R' U' R' F R2 U' R' U' R U R' F'", "Ua": "M2 U M U2 M' U M2", "Ub": "M2 U' M U2 M' U' M2",
    "V": "R' U R' U' y R' F' R2 U' R' U R' F R F", "Y": "F R U' R' U' R U R' F' R U R' U' R' F R F'",
    "Z": "M' U' M2 U' M2 U' M' U2 M2",
}


def wide(alg):
    """Speedcubers' r, l, f... are wide turns (Rw); here lower case is an inner slice alone."""
    return " ".join((m[0].upper() + "w" + m[1:]) if m[0] in "rlfbud" else m for m in alg.split())


C = Cube(3)
SLOTS = [(tuple(p), tuple(nv)) for p, nv, _ in C.stickers]
SLOT = {s: i for i, s in enumerate(SLOTS)}
NS = len(SLOTS)
SOLVED = [f for _, _, f in C.stickers]
TOP = [i for i, (p, nv) in enumerate(SLOTS) if p[1] == 2 and not (p[0] == 0 and p[2] == 0 and nv == (0, 1, 0)) or (p == (0, 2, 0))]
LL = sorted(i for i, (p, nv) in enumerate(SLOTS) if p[1] == 2)                  # (the last layer's 21 stickers)
REST = [i for i in range(NS) if i not in LL]


def perm(seq):
    c = Cube(3)
    for s, i in zip(c.stickers, range(NS)): s[2] = i
    c.apply(seq)
    P = [0] * NS
    for p, nv, i in c.stickers: P[SLOT[(tuple(p), tuple(nv))]] = i
    return tuple(P)


ROT_Y = {"": "", "y": "y", "y2": "y2", "y'": "y'"}


def cross_table():
    W = [SLOT[(p, nv)] for p, nv in SLOTS if False]
    # the four white edges' white stickers at home (white on top: U)
    goal = []
    for f in "FRBL":
        e = [i for i, (p, nv) in enumerate(SLOTS) if nv == (0, 1, 0) and p[1] == 2 and sum(map(abs, p)) == 4
             and SOLVED[SLOT[(p, [n for q, n in SLOTS if q == p and n != (0, 1, 0)][0])]] == f][0]
        goal.append(e)
    edge_slots = sorted({i for i, (p, nv) in enumerate(SLOTS) if sum(map(abs, p)) == 4})       # (24 edge stickers)
    pos = {s: k for k, s in enumerate(edge_slots)}
    moves = [f + q for f in "UDFBRL" for q in ("", "'", "2")]
    where = {}
    for m in moves:
        P = perm(m); inv = [0] * NS
        for j, i in enumerate(P): inv[i] = j
        where[m] = [pos[inv[s]] for s in edge_slots]          # (an edge sticker at slot k goes to where[m][k])
    g = tuple(pos[s] for s in goal)
    def idx(t): return ((t[0] * 24 + t[1]) * 24 + t[2]) * 24 + t[3]
    dist = bytearray([255]) * (24 ** 4)
    dist[idx(g)] = 0; q = deque([g])
    while q:
        t = q.popleft(); d = dist[idx(t)]
        for m in moves:
            w = where[m]; n = (w[t[0]], w[t[1]], w[t[2]], w[t[3]])
            if dist[idx(n)] == 255: dist[idx(n)] = d + 1; q.append(n)
    print("cross: %d placements, up to %d turns" % (sum(1 for b in dist if b != 255), max(b for b in dist if b != 255)), file=sys.stderr)
    return bytes(dist), edge_slots


def ll_tables():
    def ok(P): return all(P[i] == i for i in REST)
    lib = []
    dropped = []
    for name, alg in [("OLL %d" % k, wide(a)) for k, a in OLL.items()] + [("%s perm" % k, wide(a)) for k, a in PLL.items()]:
        try: P = perm(alg)
        except Exception as e: dropped.append((name, str(e))); continue
        if not ok(P):
            # (one ending turned about y: undo that)
            for r in ("y", "y'", "y2"):
                Q = perm(alg + " " + r)
                if ok(Q): alg, P = alg + " " + r, Q; break
            else:
                dropped.append((name, "disturbs the first two layers")); continue
        lib.append((name, alg, P))
    for n, why in dropped: print("  dropped %s: %s" % (n, why), file=sys.stderr)
    auf = [("AUF", m, perm(m)) for m in ("U", "U'", "U2")]
    def inv(P):
        out = [0] * NS
        for j, i in enumerate(P): out[i] = j
        return out
    def table(name, elems, proj):
        g = proj(SOLVED)
        best = {g: (0, None, None, SOLVED)}; heap = [(0, 0, g)]; n = 0
        invs = [inv(P) for _, _, P in elems]
        while heap:
            c, _, k = heapq.heappop(heap)
            if best[k][0] < c: continue
            cols = best[k][3]
            for (nm, alg, P), Pi in zip(elems, invs):
                prev = [cols[j] for j in Pi]
                pk = proj(prev); nc = c + (1 if nm == "AUF" else 100 + len(alg.split()))
                if pk not in best or nc < best[pk][0]:
                    n += 1; best[pk] = (nc, (nm, alg), k, prev); heapq.heappush(heap, (nc, n, pk))
        out = {}
        for k in best:
            segs, cur = [], k
            while best[cur][1] is not None: segs.append(best[cur][1]); cur = best[cur][2]
            out[k] = segs
        algs_n = [sum(1 for s in v if s[0] != "AUF") for v in out.values()]
        print("%s: %d cases (each way round), %d in one algorithm, %d in two, %d more" % (name, len(out), algs_n.count(1), algs_n.count(2), sum(1 for a in algs_n if a > 2)), file=sys.stderr)
        return out
    def p_oll(cols): return "".join("1" if cols[i] == "U" else "0" for i in LL)
    SIDES = "FRBL"
    def p_pll(cols):
        out = []
        for i in LL:
            p, nv = SLOTS[i]
            if nv == (0, 1, 0): continue
            f = {(0, 0, 1): "F", (1, 0, 0): "R", (0, 0, -1): "B", (-1, 0, 0): "L"}[nv]
            out.append(str((SIDES.index(cols[i]) - SIDES.index(f)) % 4) if cols[i] in SIDES else "x")
        return "".join(out)
    oll_lib = [e for e in lib if e[0].startswith("OLL")] + auf
    pll_lib = [e for e in lib if e[0].endswith("perm")] + auf
    # (PLL only: the top all one colour first)
    def p_pll_only(cols): return p_pll(cols) if all(cols[i] == "U" for i in LL if SLOTS[i][1] == (0, 1, 0)) else None
    return table("OLL", oll_lib, p_oll), table("PLL", pll_lib, p_pll)


def main():
    t0 = time.time()
    dist, edge_slots = cross_table()
    with open(os.path.join(APP, "cfop_cross.bin"), "wb") as f: f.write(dist)
    OLLT, PLLT = ll_tables()
    out = os.path.join(APP, "cfop_tables.py")
    with open(out, "w") as f:
        f.write('"""CFOP\'s tables (made by tools/make_cfop.py: don\'t edit); used by cfop.py.\n'
                'EDGE_SLOTS: the 24 edge-sticker slots, in the order cfop_cross.bin counts them.\n'
                'OLL, PLL: a last-layer case -> [(name, algorithm)], the turns to do in order (AUF: line the top up)."""\n')
        f.write("EDGE_SLOTS = %r\n" % (edge_slots,))
        f.write("LL = %r\n" % (LL,))
        for name, t in (("OLL", OLLT), ("PLL", PLLT)):
            f.write("%s = {\n" % name)
            for k, v in sorted(t.items()): f.write("    %r: %r,\n" % (k, v))
            f.write("}\n")
    print("wrote %s, %d bytes; cfop_cross.bin %d bytes (%.0f s)" % (out, os.path.getsize(out), len(dist), time.time() - t0), file=sys.stderr)


if __name__ == "__main__":
    main()
