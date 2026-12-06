"""Makes tablesp.py: the Pyraminx's edge steps, worked out here (a search too slow for the board).

FACE: putting the first face's edges in, one at a time: for each set of edges wanted (the ones in
already plus the next), every state with the centres right -> the shortest turns that put that set in
and leave the centres right. LAST: the last three edges, every case -> its shortest algorithm, and
what the case is, in words.

    python3 apps/cubes/tools/make_tablesp.py
"""
import itertools, os, sys
from collections import deque
HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
sys.path.insert(0, APP)
import pyraminx as P

MOVES = [v + q for v in "ULRB" for q in ("", "'")]


def perm(m):
    p = P.Pyraminx()
    for s, i in zip(p.stickers, range(len(P.SLOTS))): s[2] = i
    p.apply(m)
    out = [0] * len(P.SLOTS)
    for pos, nv, i in p.stickers: out[P.SLOT[(tuple(pos), tuple(nv))]] = i
    return out


PERM = {m: perm(m) for m in MOVES}
CENTRE_SLOTS = [i for i, (p, nv) in enumerate(P.SLOTS) if P.kind(p) == "centre"]
EDGES = [frozenset(P.PIECES[p]) for p in P.EDGE_POS]


def turn(s, m):
    Pm = PERM[m]
    return "".join(s[i] for i in Pm)


def centres_ok(s, goal):
    return all(s[i] == goal[i] for i in CENTRE_SLOTS)


def bfs(goal, keep, stop=None):
    """Every state reachable from goal; those keep() likes -> the turns back to goal."""
    seen = {goal: None}; q = deque([goal]); out = {}
    while q:
        s = q.popleft()
        if keep(s):
            path, t = [], s
            while seen[t] is not None:
                m, prev = seen[t]; path.append(m); t = prev
            # s = goal . path reversed ... : undo from s: the inverse turns, last first
            out[s] = " ".join(P.invert(m) for m in path)
            if stop and stop(out): break
        for m in MOVES:
            t = turn(s, m)
            if t not in seen: seen[t] = (m, s); q.append(t)
    return out


def tkey(track):
    return ",".join(sorted("".join(sorted(e)) for e in track))


def case_name(s):
    """The last three edges' case, in words (s: canonical colours, all edges tracked)."""
    placed = flipped = 0
    for p in P.EDGE_POS:
        fs = P.PIECES[p]
        if "D" in fs: continue
        got = {s[P.SLOT[(p, P.NORMAL[f])]] for f in fs}
        if got == set(fs):
            placed += 1
            if any(s[P.SLOT[(p, P.NORMAL[f])]] != f for f in fs): flipped += 1
    if placed == 3: return "Two edges flipped: flip them in place"
    if placed == 0: return "Three edges swap round: cycle them"
    return "One edge right, two flipped and swapped"


def main():
    face = [e for e in EDGES if P.FIRST_FACE in e]
    FACE = {}
    for k in (1, 2, 3):
        for track in itertools.combinations(face, k):
            goal = P.masked(P.SOLVED, frozenset(track))
            def home(s, e):
                p = [q for q in P.EDGE_POS if frozenset(P.PIECES[q]) == e][0]
                return all(s[P.SLOT[(p, P.NORMAL[f])]] == f for f in P.PIECES[p])
            # (only what the solver asks: all but one of these edges in already)
            FACE[tkey(track)] = bfs(goal, lambda s, g=goal, tr=track: centres_ok(s, g) and sum(home(s, e) for e in tr) >= len(tr) - 1)
            lens = [len(v.split()) for v in FACE[tkey(track)].values()]
            print("face %-12s %4d cases, up to %d turns" % (tkey(track), len(lens), max(lens)), file=sys.stderr)
    # the last three: after the first face is turned to the bottom it's "D" (as held then)
    every = frozenset(EDGES)
    goal = P.masked(P.SOLVED, every)
    def first_done(s):
        if not centres_ok(s, goal): return False
        for p in P.EDGE_POS:
            if "D" in P.PIECES[p] and any(s[P.SLOT[(p, P.NORMAL[f])]] != f for f in P.PIECES[p]): return False
        return True
    LAST = bfs(goal, first_done, stop=lambda out: len(out) >= 12)
    LAST.pop(goal, None)
    for s, alg in sorted(LAST.items(), key=lambda kv: len(kv[1])):
        print("last: %-40s %s" % (case_name(s), alg), file=sys.stderr)
    with open(os.path.join(APP, "tablesp.py"), "w") as f:
        f.write('"""The Pyraminx\'s edge steps (made by tools/make_tablesp.py: don\'t edit); used by pyraminx.py.\n'
                'FACE[edges wanted][state] -> turns; LAST[state] -> (turns, the case in words). States: pyraminx.masked()."""\n')
        f.write("FACE = {\n")
        for k, d in FACE.items():
            f.write("    %r: {\n" % k)
            for s, a in sorted(d.items()): f.write("        %r: %r,\n" % (s, a))
            f.write("    },\n")
        f.write("}\nLAST = {\n")
        for s, a in sorted(LAST.items()): f.write("    %r: (%r, %r),\n" % (s, a, case_name(s)))
        f.write("}\n")
    print("wrote tablesp.py", os.path.getsize(os.path.join(APP, "tablesp.py")), "bytes", file=sys.stderr)


if __name__ == "__main__":
    main()
