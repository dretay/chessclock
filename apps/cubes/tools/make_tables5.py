"""Makes tables5.py: the 5x5's three-piece swaps (3-cycles), for building its centres and pairing its edges
on the board without searching there.

A 3-cycle moves three pieces round and leaves everything else as it was: a commutator (A B A' B': A a
slice, B a face turn), set up by a few turns S before and undone after (S X S'). For a centre piece or
an edge piece, the table says, for "the piece here goes there", the shortest such algorithm, for each
place the piece already there can go to (so the solver can send it somewhere that isn't finished).

    python3 apps/cubes/tools/make_tables5.py      # writes apps/cubes/tables5.py (a minute or two)
"""
import itertools, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
sys.path.insert(0, APP)
from puzzle import Cube, invert

N = 5
SLICES = [f + s for f in "rludfb" for s in ("", "'", "2")]
OUTER = [f + s for f in "RLUDFB" for s in ("", "'", "2")]
MIDDLE = [f + s for f in "MES" for s in ("", "'", "2")]
ALL = OUTER + SLICES + MIDDLE


def slots():
    c = Cube(N)
    return [(tuple(p), tuple(nv)) for p, nv, _ in c.stickers]


SLOTS = slots()
INDEX = {s: i for i, s in enumerate(SLOTS)}
K = N - 1


def kind(i):
    """A 5x5's sticker: a fixed centre, an x-centre or +-centre ("centre"), a wing, a midge (an edge's
    middle piece), a corner."""
    p = SLOTS[i][0]
    n = sum(abs(c) == K for c in p)
    if n == 1: return "fixed" if sum(c == 0 for c in p) == 2 else "centre"
    if n == 2: return "midge" if 0 in p else "wing"
    return "corner"


KIND = [kind(i) for i in range(len(SLOTS))]
CENTRES = [i for i in range(len(SLOTS)) if KIND[i] == "centre"]
WINGS = [i for i in range(len(SLOTS)) if KIND[i] == "wing"]


def perm_of(name):
    """new[j] = old[P[j]] for one move."""
    c = Cube(N)
    for s, i in zip(c.stickers, range(len(SLOTS))): s[2] = i
    c.apply(name)
    P = np.empty(len(SLOTS), dtype=np.int16)
    for p, nv, i in c.stickers: P[INDEX[(tuple(p), tuple(nv))]] = i
    return P


PERM = {m: perm_of(m) for m in ALL}
ID = np.arange(len(SLOTS), dtype=np.int16)


def seq_perm(seq):
    P = ID
    for m in seq: P = P[PERM[m]]
    return P


def wing_piece(i):
    """The two sticker slots of the wing piece slot i is on."""
    p = SLOTS[i][0]
    return tuple(sorted(j for j in WINGS if SLOTS[j][0] == p))


def classify(X):
    moved = np.nonzero(X != ID)[0]
    if len(moved) == 3 and all(KIND[j] == "centre" for j in moved): return "centre"
    if any(KIND[j] in ("fixed", "midge", "corner") for j in moved): return None
    mw = [j for j in moved if KIND[j] == "wing"]
    if len(mw) == 6:
        # the centres: each only within its own face (so solved centres stay solved)
        if all(SLOTS[j][1] == SLOTS[X[j]][1] for j in moved if KIND[j] == "centre"):
            return "wing"
    return None


def bases():
    """Commutators A B A' B' that are 3-cycles: A up to three turns (faces or slices), B one."""
    As = [[a] for a in ALL] + [[a, b] for a in ALL for b in ALL if a[0] != b[0]] \
        + [[a, b, c] for a in ALL for b in ALL for c in ALL if a[0] != b[0] and b[0] != c[0]]
    out = {"centre": {}, "wing": {}}
    PI = {m: PERM[invert(m)] for m in ALL}
    for A in As:
        Ai = [invert(m) for m in reversed(A)]
        PA, PAi = seq_perm(A), seq_perm(Ai)
        for B in ALL:
            if B[0] == A[-1][0] or B[0] == A[0][0]: continue
            X = PA[PERM[B]][PAi][PI[B]]
            nm = int((X != ID).sum())
            if nm != 3 and nm > 6 + 24: continue
            k = classify(X)
            if k:
                alg = A + [B] + Ai + [invert(B)]
                key = X.tobytes()
                if key not in out[k] or len(alg) < len(out[k][key][1]): out[k][key] = (X, alg)
    return {k: list(v.values()) for k, v in out.items()}


def simplify(seq):
    out = []
    def amt(m): return 2 if m.endswith("2") else (3 if m.endswith("'") else 1)
    for m in seq:
        if out and out[-1].rstrip("'2") == m.rstrip("'2"):
            t = (amt(out[-1]) + amt(m)) % 4; out.pop()
            if t: out.append(m.rstrip("'2") + {1: "", 2: "2", 3: "'"}[t])
        else: out.append(m)
    return out


ROT_NAMES = [(a + " " + b).split() for a in ("", "x", "x2", "x'", "z", "z'") for b in ("", "y", "y2", "y'")]


def rotations():
    """The 24 ways to hold the cube: each as (slot map: g[i] = where slot i goes, move map: m -> m')."""
    for r in ("x", "y", "z"):
        for q in ("", "'", "2"): PERM[r + q] = perm_of(r + q)
    out = []
    for R in ROT_NAMES:
        G = seq_perm(R)
        g = np.empty(len(SLOTS), dtype=np.int16); g[G] = np.arange(len(SLOTS))
        Ri = [invert(m) for m in reversed(R)]
        mm = {}
        for m in ALL:
            P = seq_perm(Ri + [m] + R)
            mm[m] = [n for n in ALL if (PERM[n] == P).all()][0]
        out.append((g, mm))
    return out


def main():
    bs = bases()
    print("base 3-cycles: %d centre, %d edge" % (len(bs["centre"]), len(bs["wing"])), file=sys.stderr)
    setups = [[]] + [[m] for m in ALL]                   # (one setup turn is enough: the bases cover the rest)
    rots = rotations()
    # one slot of each kind's orbit under the rotations: the tables keep only what starts there
    canon, orbit = {}, {}
    for i in range(len(SLOTS)):
        for r, (g, _) in enumerate(rots):
            s0 = int(np.nonzero(g == i)[0][0])              # (g(s0) = i)
            if s0 in orbit: canon[i] = (r, s0); break
        else:
            orbit[i] = True; canon[i] = (0, i)
    print("canonical slots:", sorted(orbit), file=sys.stderr)
    tables = {"centre": {}, "wing": {}}
    for kd in ("centre", "wing"):
        T = tables[kd]
        for X, alg in bs[kd]:
            for S in setups:
                Si = [invert(m) for m in reversed(S)]
                full = simplify(S + alg + Si)
                Y = seq_perm(S)[X][seq_perm(Si)]                  # (S X S')
                moved = np.nonzero(Y != ID)[0]
                if kd == "wing": moved = [j for j in moved if KIND[j] == "wing"]
                for b in moved:
                    a = int(Y[b])                                # the sticker at a goes to b
                    if a not in orbit: continue
                    if kd == "wing" and KIND[a] != "wing": continue
                    c = int(np.nonzero(Y == b)[0][0])            # and b's goes on to c
                    if kd == "wing": c = wing_piece(c)[0]
                    cur = T.setdefault((a, int(b)), {})
                    if c not in cur or len(full) < len(cur[c].split()): cur[c] = " ".join(full)
    with open(os.path.join(APP, "tables5.py"), "w") as f:
        f.write('"""The 5x5\'s 3-cycles (made by tools/make_tables5.py: don\'t edit); used by solve5.py.\n\n'
                'SLOTS: every sticker place (piece, normal), in puzzle.Cube(5)\'s order. ROTS: the 24 ways to hold the cube,\n'
                'each (where each slot goes, how each move is renamed). CANON[slot] = (rotation, canonical slot).\n'
                'CENTRE[(a, b)] / WING[(a, b)], a canonical: the sticker at a goes to b; {c: algorithm}: c is where the\n'
                'piece at b goes (a centre sticker; a wing piece\'s first slot)."""\n')
        f.write("SLOTS = %r\n" % (SLOTS,))
        f.write("ROTS = [\n")
        for g, mm in rots: f.write("    (%r, %r),\n" % (tuple(int(v) for v in g), mm))
        f.write("]\n")
        f.write("CANON = %r\n" % ({i: canon[i] for i in range(len(SLOTS))},))
        # each turn the 4x4 solver makes, as a permutation of the slots (new[j] = old[P[j]])
        names = set(ALL) | {r + q for r in "xyz" for q in ("", "'", "2")} | {f + "w" + q for f in "RLUDFB" for q in ("", "'", "2")}
        f.write("PERMS = {\n")
        for m in sorted(names): f.write("    %r: %r,\n" % (m, tuple(int(v) for v in perm_of(m))))
        f.write("}\n")
        for kd, name in (("centre", "CENTRE"), ("wing", "WING")):
            T = tables[kd]
            f.write("%s = {\n" % name)
            for key in sorted(T): f.write("    %r: %r,\n" % (key, dict(sorted(T[key].items()))))
            f.write("}\n")
            lens = [len(v.split()) for d in T.values() for v in d.values()]
            print("%s: %d pairs, %d algorithms, %d..%d moves (mean %.1f)" % (kd, len(T), len(lens), min(lens), max(lens), sum(lens) / len(lens)), file=sys.stderr)
    print("wrote", os.path.join(APP, "tables5.py"), os.path.getsize(os.path.join(APP, "tables5.py")), "bytes", file=sys.stderr)


if __name__ == "__main__":
    main()
