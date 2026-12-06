"""Makes the Roux method's tables (searches too big for the board): roux_tables.py and roux.bin.

The blocks, as distance tables (how many turns each placement of the step's pieces is from done; the board
walks down them a turn at a time). A piece is followed by one of its stickers (the slot it's in says
where the piece is and which way round):
  fb_a: first block's front square (DL edge, DLF corner, LF edge), any face turn;
  fb_b: its back pair (DLB, LB), with R U B M only (they keep the square);
  sb_a: second block's front square (DR, DFR, FR), with R U M only (Roux's own rule: they keep the first block);
  sb:   the whole second block (and its back pair), R U M.
CMLL: the top corners (the blocks kept) -> algorithms, from CFOP's OLL and PLL sets (checked here: each
  keeps the first two layers, so the blocks), one where one does it, else two.
The last six edges (M and U turns only), three distance tables over the whole state (the six edges'
places and flips, where the middle's centres are, the top's turn): lse_eo (every edge good: its white or
yellow facing up or down), lse_lr (and the top's left and right edges in place), lse (solved).

    python3 apps/cubes/tools/make_roux.py
"""
import heapq, os, sys, time, zlib
from collections import deque
HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
sys.path.insert(0, APP); sys.path.insert(0, HERE)
from puzzle import Cube
import make_cfop

C = Cube(3)
SLOTS = [(tuple(p), tuple(nv)) for p, nv, _ in C.stickers]
SLOT = {s: i for i, s in enumerate(SLOTS)}
NS = len(SLOTS)
SOLVED = [f for _, _, f in C.stickers]


def perm(seq):
    c = Cube(3)
    for s, i in zip(c.stickers, range(NS)): s[2] = i
    c.apply(seq)
    P = [0] * NS
    for p, nv, i in c.stickers: P[SLOT[(tuple(p), tuple(nv))]] = i
    return P


def where(seq):
    P = perm(seq); w = [0] * NS
    for j, i in enumerate(P): w[i] = j
    return w


def faces(letters): return [f + q for f in letters for q in ("", "'", "2")]


L, R = (-1, 0, 0), (1, 0, 0)
def S(p, nv): return SLOT[(p, nv)]
FB_A = [S((-2, -2, 0), L), S((-2, -2, 2), L), S((-2, 0, 2), L)]
FB_B = [S((-2, -2, -2), L), S((-2, 0, -2), L)]
SB_A = [S((2, -2, 0), R), S((2, -2, 2), R), S((2, 0, 2), R)]
SB_B = [S((2, -2, -2), R), S((2, 0, -2), R)]
TABLES = [("fb_a", FB_A, faces("UDFBRL")), ("fb_b", FB_B, faces("RUBM")), ("sb_a", SB_A, faces("RUM")), ("sb", SB_A + SB_B, faces("RUM"))]


def tracked_table(name, home, moves):
    W = [where(m) for m in moves]
    # (where each followed sticker can go: its slots, numbered)
    places = []
    for h in home:
        seen = {h}; q = deque([h])
        while q:
            s = q.popleft()
            for w in W:
                if w[s] not in seen: seen.add(w[s]); q.append(w[s])
        places.append(sorted(seen))
    num = [{s: i for i, s in enumerate(p)} for p in places]
    radix = [len(p) for p in places]
    size = 1
    for r in radix: size *= r
    def index(t):
        k = 0
        for v, n, r in zip(t, num, radix): k = k * r + n[v]
        return k
    dist = bytearray([255]) * size
    start = tuple(home); dist[index(start)] = 0; q = deque([start]); n = 1
    while q:
        t = q.popleft(); d = dist[index(t)] + 1
        for w in W:
            u = tuple(w[s] for s in t); k = index(u)
            if dist[k] == 255: dist[k] = d; q.append(u); n += 1
    # (every placement the pieces can really have: distinct pieces, so any slots not shared by two)
    possible = 1
    for i, r in enumerate(radix): possible *= r
    print("%-5s %8d placements reached (of %d numbered), up to %d turns" % (name, n, size, max(b for b in dist if b != 255)), file=sys.stderr)
    return {"home": home, "moves": moves, "places": places}, dist


# -- the last six edges

LSE_EDGES = [((0, 2, 2), (0, 1, 0)), ((0, 2, -2), (0, 1, 0)), ((-2, 2, 0), (0, 1, 0)), ((2, 2, 0), (0, 1, 0)),
             ((0, -2, 2), (0, -1, 0)), ((0, -2, -2), (0, -1, 0))]            # UF UB UL UR DF DB: their white/yellow sticker
LSE_POS = [p for p, _ in LSE_EDGES]
LSE_CENTRES = [S((0, 2, 0), (0, 1, 0)), S((0, 0, 2), (0, 0, 1)), S((0, -2, 0), (0, -1, 0)), S((0, 0, -2), (0, 0, -1))]
LSE_CORNERS = [S((-2, 2, 2), (0, 1, 0)), S((-2, 2, -2), (0, 1, 0)), S((2, 2, -2), (0, 1, 0)), S((2, 2, 2), (0, 1, 0))]
FACT = [1, 1, 2, 6, 24, 120, 720]


def lse_index(where_e, centre, corner):
    """where_e: for each of the six edges, (its place 0..5, flipped 0/1). -> 0 .. 720*64*16-1"""
    places = [p for p, _ in where_e]
    k = 0
    for i in range(6):
        k += sum(1 for j in range(i + 1, 6) if places[j] < places[i]) * FACT[5 - i]
    flips = 0
    for _, f in where_e: flips = flips * 2 + f
    return ((k * 64 + flips) * 4 + centre) * 4 + corner


def lse_state(slots):
    """slots: where the 6 edges' followed stickers, the U centre's and the UFL corner's top sticker are."""
    out = []
    for s in slots[:6]:
        p, nv = SLOTS[s]
        out.append((LSE_POS.index(p), 0 if nv[1] != 0 else 1))
    return out, LSE_CENTRES.index(slots[6]), LSE_CORNERS.index(slots[7])


def lse_tables():
    moves = ["M", "M'", "M2", "U", "U'", "U2"]
    W = [where(m) for m in moves]
    home = tuple(S(p, nv) for p, nv in LSE_EDGES) + (LSE_CENTRES[0], LSE_CORNERS[0])
    seen = {home}; q = deque([home]); states = [home]
    while q:
        t = q.popleft()
        for w in W:
            u = tuple(w[s] for s in t)
            if u not in seen: seen.add(u); q.append(u); states.append(u)
    print("lse: %d states" % len(states), file=sys.stderr)
    idx = {t: lse_index(*lse_state(t)) for t in states}
    UL, UR = 2, 3
    def eo(t):
        e, c, _ = lse_state(t)
        return all(f == 0 for _, f in e) and c in (0, 2)
    def lr(t):
        e, c, k = lse_state(t)
        return eo(t) and e[UL] == (2, 0) and e[UR] == (3, 0) and k == 0
    def solved(t): return t == home
    out = {}
    for name, goal in (("lse_eo", eo), ("lse_lr", lr), ("lse", solved)):
        dist = bytearray([255]) * (720 * 64 * 16)
        q = deque()
        for t in states:
            if goal(t): dist[idx[t]] = 0; q.append(t)
        while q:
            t = q.popleft(); d = dist[idx[t]] + 1
            for w in W:
                u = tuple(w[s] for s in t); k = idx[u]
                if dist[k] == 255: dist[k] = d; q.append(u)
        print("%-6s up to %d turns" % (name, max(dist[idx[t]] for t in states)), file=sys.stderr)
        out[name] = dist
    return {"edges": [S(p, nv) for p, nv in LSE_EDGES], "centres": LSE_CENTRES, "corners": LSE_CORNERS}, out


# -- CMLL

U_CORNER_SLOTS = [i for i, (p, nv) in enumerate(SLOTS) if p[1] == 2 and abs(p[0]) == 2 and abs(p[2]) == 2]


def cmll_table():
    lib = []
    F2L = [i for i, (p, nv) in enumerate(SLOTS) if p[1] < 2]
    for name, alg in [("OLL %d" % k, make_cfop.wide(a)) for k, a in make_cfop.OLL.items()] + \
                     [("%s perm" % k, make_cfop.wide(a)) for k, a in make_cfop.PLL.items()]:
        for fix in ("", " y", " y'", " y2"):
            P = perm(alg + fix)
            if all(P[i] == i for i in F2L): lib.append((name, (alg + fix).strip(), P)); break
    lib += [("AUF", m, perm(m)) for m in ("U", "U'", "U2")]
    def proj(cols): return "".join(cols[i] for i in U_CORNER_SLOTS)
    invs = []
    for _, _, P in lib:
        v = [0] * NS
        for j, i in enumerate(P): v[i] = j
        invs.append(v)
    g = proj(SOLVED)
    best = {g: (0, None, None, SOLVED)}; heap = [(0, 0, g)]; n = 0
    while heap:
        c, _, k = heapq.heappop(heap)
        if best[k][0] < c: continue
        cols = best[k][3]
        for (nm, alg, P), Pi in zip(lib, invs):
            prev = [cols[j] for j in Pi]; pk = proj(prev)
            nc = c + (1 if nm == "AUF" else 100 + len(alg.split()))
            if pk not in best or nc < best[pk][0]:
                n += 1; best[pk] = (nc, (nm, alg), k, prev); heapq.heappush(heap, (nc, n, pk))
    out = {}
    for k in best:
        segs, cur = [], k
        while best[cur][1] is not None: segs.append(best[cur][1]); cur = best[cur][2]
        out[k] = segs
    na = [sum(1 for s in v if s[0] != "AUF") for v in out.values()]
    print("cmll: %d cases, %d in one algorithm, %d in two, %d more" % (len(out), na.count(1), na.count(2), sum(a > 2 for a in na)), file=sys.stderr)
    return out


def main():
    t0 = time.time()
    blob = bytearray(); meta = {}
    for name, home, moves in TABLES:
        m, dist = tracked_table(name, home, moves)
        m["offset"] = len(blob); m["size"] = len(dist); blob += dist; meta[name] = m
    lmeta, lds = lse_tables()
    for name, dist in lds.items():
        meta[name] = {"offset": len(blob), "size": len(dist)}; blob += dist
    CMLL = cmll_table()
    with open(os.path.join(APP, "roux.bin"), "wb") as f: f.write(zlib.compress(bytes(blob), 9))      # (mostly 255s: 4 MB -> 0.7)
    out = os.path.join(APP, "roux_tables.py")
    with open(out, "w") as f:
        f.write('"""The Roux method\'s tables (made by tools/make_roux.py: don\'t edit); used by roux.py, with roux.bin\n'
                '(the distance tables, a byte a placement, 255: can\'t be)."""\n')
        f.write("TABLES = %r\n" % (meta,))
        f.write("LSE = %r\n" % (lmeta,))
        f.write("U_CORNER_SLOTS = %r\n" % (U_CORNER_SLOTS,))
        f.write("CMLL = {\n")
        for k, v in sorted(CMLL.items()): f.write("    %r: %r,\n" % (k, v))
        f.write("}\n")
    print("wrote %s (%d bytes), roux.bin (%d bytes packed) (%.0f s)" % (out, os.path.getsize(out), os.path.getsize(os.path.join(APP, "roux.bin")), time.time() - t0), file=sys.stderr)


if __name__ == "__main__":
    main()
