"""Makes square1_tables.py: the Square-1's method as tables (searches too slow for the board).

SHAPE: every shape (each layer turned to its least form) -> the turn (to the canonical form's) before the
next slash, the way to the cube shape; "done" for the cube.
CO, EO, CP, EP: the steps after it: every case -> its algorithm. The algorithms come from a library:
every sequence of up to DEPTH slashes from the cube shape back to it, and pairs of those joined (meet in
the middle) where the pair keeps what a step needs kept though neither half does: the parity fix, for
one.

    python3 apps/cubes/tools/make_square1.py
"""
import heapq, os, sys, time
from collections import deque
HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
sys.path.insert(0, APP)
import square1 as S

DEPTH = 3
PARITY = "/ (3,3) / (1,0) / (-2,-2) / (2,0) / (2,2) / (-1,0) / (-3,-3) / (-2,0) / (3,3) / (3,0) / (-1,-1) / (-3,0) / (1,1) / (-4,-3)"
OUT = os.path.join(APP, "square1_tables.py")
CS, ES = S.CORNER_SLOTS, S.EDGE_SLOTS


def kinds_of(labels, lo):
    return S.kinds(tuple(S.SOLVED[l] for l in labels[lo:lo + 12]))


def turn(st, a, b):
    s, mid = st
    return S.rot(s[:12], a) + S.rot(s[12:], -b), mid


def slash(st):
    s, mid = st
    top, bot = s[:12], s[12:]
    P = S.SOLVED
    if P[top[11]] == P[top[0]] or P[top[5]] == P[top[6]] or P[bot[11]] == P[bot[0]] or P[bot[5]] == P[bot[6]]: return None
    return tuple(bot[5 - k] for k in range(6)) + top[6:] + tuple(top[5 - k] for k in range(6)) + bot[6:], mid ^ 1


def align(st):
    """The (a, b) turn lining a cube-shaped state up with the solved slots, or None if not a cube."""
    kt, kb = kinds_of(st[0], 0), kinds_of(st[0], 12)
    try:
        a = min((r for r in range(-5, 7) if S.rot(kt, r) == S.CUBE), key=abs)
        b = min((r for r in range(-5, 7) if S.rot(kb, -r) == S.CUBE), key=abs)
    except ValueError:
        return None
    return a, b


def shape_table():
    """BFS over shapes (canonical, colours aside) from the cube."""
    def canon(top, bot):
        rt = min(range(12), key=lambda r: (S.rot(top, r), r)); rb = min(range(12), key=lambda r: (S.rot(bot, r), r))
        return S.rot(top, rt), S.rot(bot, rb)
    def swap(k): return {"C": "c", "c": "C", "e": "e"}[k]
    def sl(top, bot):
        if top[0] == "c" or top[6] == "c" or bot[0] == "c" or bot[6] == "c": return None
        return ("".join(swap(bot[5 - k]) for k in range(6)) + top[6:], "".join(swap(top[5 - k]) for k in range(6)) + bot[6:])
    goal = canon(S.CUBE, S.CUBE) + (0,)                   # (the middle square too)
    dist = {goal: 0}; q = deque([goal]); nbrs = {}
    while q:
        t, b, m = q.popleft()
        out = []
        for i in range(12):
            for j in range(12):
                r = sl(S.rot(t, i), S.rot(b, j))
                if r is None: continue
                n = canon(*r) + (m ^ 1,); out.append((i, j, n))
                if n not in dist: dist[n] = dist[(t, b, m)] + 1; q.append(n)
        nbrs[(t, b, m)] = out
    table = {}
    for st, d in dist.items():
        key = st[0] + "|" + st[1] + "|" + str(st[2])
        if d == 0: table[key] = "done"; continue
        # the step: the least turn to a shape one nearer
        best = min(((i, j) for i, j, n in nbrs[st] if dist[n] == d - 1), key=lambda ij: (abs(S.wrap(ij[0])) + abs(S.wrap(ij[1])), ij))
        table[key] = best
    print("shapes: %d, up to %d slashes" % (len(table), max(dist.values())), file=sys.stderr)
    return table


def cost(seq): return sum(10 if m == "/" else 1 for m in seq)


def library():
    """Every sequence of up to DEPTH slashes from the solved cube back to a cube, lined up."""
    start = (tuple(range(24)), 0)
    lib = {}
    def keep(st, seq):
        seq = S.simplify(seq)
        if st not in lib or cost(seq) < cost(lib[st]): lib[st] = seq
    for a in range(0, 12, 3):
        for b in range(0, 12, 3): keep(turn(start, a, b), [S.fmt(a, b)])
    frontier = {start: []}
    seen = {start}
    for d in range(DEPTH):
        nxt = {}
        for st, seq in frontier.items():
            for a in range(-5, 7):
                for b in range(-5, 7):
                    if d > 0 and a == 0 and b == 0: continue
                    t = slash(turn(st, a, b))
                    if t is None: continue
                    s2 = seq + [S.fmt(a, b), "/"]
                    if t in seen: continue
                    seen.add(t); nxt[t] = s2
                    al = align(t)
                    if al is not None: keep(turn(t, *al), s2 + [S.fmt(*al)])
        frontier = nxt
        print("library: depth %d, %d states visited, %d algorithms" % (d + 1, len(seen), len(lib)), file=sys.stderr)
    return [(seq, st[0], st[1]) for st, seq in lib.items()]


def compose(A, B): return tuple(A[b] for b in B)
def inverse(A):
    out = [0] * len(A)
    for j, a in enumerate(A): out[a] = j
    return tuple(out)


def joins(lib, ok, keyA, keyB, action, limit=3000000):
    """Pairs (A, B) of the library that match (keyA(A) == keyB(B)) and whose A then B passes ok(perm):
    the cheapest for each action(perm, mid) (what the step sees)."""
    byB = {}
    for seq, P, mid in lib: byB.setdefault(keyB(P), []).append((seq, P, mid))
    out = {}
    n = 0
    for seqA, A, midA in lib:
        for seqB, B, midB in byB.get(keyA(A), ()):
            n += 1
            P = compose(A, B); mid = midA ^ midB
            if not ok(P, mid): continue
            k = action(P, mid); c = cost(seqA) + cost(seqB)
            if k not in out or c < out[k][0]: out[k] = (c, seqA + seqB, P, mid)
        if n > limit: break
    return [(S.simplify(seq), P, mid) for c, seq, P, mid in out.values()]


def dedupe(elems, action):
    best = {}
    for seq, P, mid in elems:
        k = action(P, mid)
        if k not in best or cost(seq) < cost(best[k][0]): best[k] = (seq, P, mid)
    return list(best.values())


def bfs_table(name, elems, proj):
    """Every case reached from solved by the elements -> the cheapest way back. proj(labels, mid) -> case."""
    goal = (tuple(range(24)), 0)
    gk = proj(*goal)
    best = {gk: (0, None, None, goal)}; heap = [(0, gk)]
    inv = [(seq, inverse(P), mid) for seq, P, mid in elems]
    while heap:
        c, k = heapq.heappop(heap)
        if best[k][0] < c: continue
        s, mid = best[k][3]
        for (seq, P, m), (_, Pi, _) in zip(elems, inv):
            prev = (compose(s, Pi), mid ^ m)          # (the state this element takes to s)
            pk = proj(*prev); nc = c + cost(seq)
            if pk not in best or nc < best[pk][0]:
                best[pk] = (nc, seq, k, prev); heapq.heappush(heap, (nc, pk))
    out = {}
    for k in best:
        seq, cur = [], k
        while best[cur][1] is not None: seq += best[cur][1]; cur = best[cur][2]
        out[k] = " ".join(S.simplify(seq))
    lens = [a.count("/") for a in out.values()]
    print("%-3s %5d cases from %6d algorithms, up to %d slashes (average %.1f)" % (name, len(out), len(elems), max(lens), sum(lens) / len(lens)), file=sys.stderr)
    return out


def main():
    t0 = time.time()
    SHAPE = shape_table()
    lib = library()
    print("(%.0f s)" % (time.time() - t0), file=sys.stderr)
    top = lambda l: S.is_top_piece(S.SOLVED[l])
    def c_(s): return "".join("1" if top(s[k]) else "0" for k in CS)
    def e_(s): return "".join("1" if top(s[k]) else "0" for k in ES)
    def p_co(s, mid): return c_(s) + str(mid)
    def p_eo(s, mid): return c_(s) + e_(s) + str(mid)
    def p_cp(s, mid): return c_(s) + e_(s) + "".join("%x" % S.SOLVED[s[k]] for k in CS) + str(mid)
    def p_ep(s, mid): return "".join("%x" % S.SOLVED[v] for v in s) + str(mid)
    TOPS = [k for k in range(24) if top(k)]
    CO = bfs_table("CO", dedupe(lib, lambda P, mid: (tuple(top(P[k]) for k in CS), mid)), p_co)
    def corners_apart(P): return all(top(P[k]) == top(k) for k in CS)
    def keeps_apart(P): return all(top(P[k]) == top(k) for k in range(24))
    # (the middle kept square by every algorithm after the cube shape: it only juts out mid-algorithm)
    eo_act = lambda P, mid: (tuple(top(P[k]) for k in ES), mid)
    eo_lib = [e for e in lib if corners_apart(e[1]) and e[2] == 0]
    eo_lib += joins(lib, lambda P, mid: corners_apart(P) and mid == 0, lambda A: frozenset(k for k in CS if top(A[k])), lambda B: frozenset(B[k] for k in CS if top(k)), eo_act)
    eo_lib = dedupe(eo_lib, eo_act)
    EO = bfs_table("EO", eo_lib, p_eo)
    cp_act = lambda P, mid: (tuple(P[k] for k in CS), mid)
    cp_lib = [e for e in lib if keeps_apart(e[1]) and e[2] == 0]
    cp_lib += joins(lib, lambda P, mid: keeps_apart(P) and mid == 0, lambda A: frozenset(k for k in range(24) if top(A[k])), lambda B: frozenset(B[k] for k in TOPS), cp_act)
    cp_lib = dedupe(cp_lib, cp_act)
    print("(%.0f s)" % (time.time() - t0), file=sys.stderr)
    CP = bfs_table("CP", cp_lib, p_cp)
    def keeps_corners(P): return all(P[k] == k for k in CS) and keeps_apart(P)
    ep_act = lambda P, mid: (P, mid)
    ep_lib = [e for e in lib if keeps_corners(e[1])]
    ep_lib += joins(lib, lambda P, mid: keeps_corners(P), lambda A: tuple(inverse(A)[j] for j in CS), lambda B: tuple(B[j] for j in CS), ep_act)
    # the parity fix (two edges swapped: no short way), as published; it's checked here
    par = PARITY.split()
    st = (tuple(range(24)), 0)
    for m in par: st = slash(st) if m == "/" else turn(st, *S.parse(m))
    assert keeps_corners(st[0]) and st[1] == 0 and sum(st[0][k] != k for k in range(24)) == 2
    ep_lib.append((par, st[0], st[1]))
    ep_lib = dedupe(ep_lib, ep_act)
    print("(%.0f s)" % (time.time() - t0), file=sys.stderr)
    EP = bfs_table("EP", ep_lib, p_ep)
    with open(OUT, "w") as f:
        f.write('"""The Square-1\'s method (made by tools/make_square1.py: don\'t edit); used by square1.py."""\n')
        f.write("SHAPE = {\n")
        for k, v in sorted(SHAPE.items()): f.write("    %r: %r,\n" % (k, v))
        f.write("}\n")
        for name, t in (("CO", CO), ("EO", EO), ("CP", CP), ("EP", EP)):
            f.write("%s = {\n" % name)
            for k, v in sorted(t.items()): f.write("    %r: %r,\n" % (k, v))
            f.write("}\n")
    print("wrote %s, %d bytes (%.0f s)" % (OUT, os.path.getsize(OUT), time.time() - t0), file=sys.stderr)


if __name__ == "__main__":
    main()
