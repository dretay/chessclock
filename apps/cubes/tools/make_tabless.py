"""Makes tabless.py: the Skewb's steps, worked out here (searches too slow for the board).

LAYER: the white layer, one corner at a time: for each set of pieces wanted (the white centre, the
corners in already, the next one), every state the solver can meet -> the shortest turns.
CORNERS, CENTRES: the last two steps: every case that comes up (found by solving many scrambles up to
that point) -> its shortest algorithm (meet in the middle: six turns back from solved, six forward
from the case), and the case in words.

    python3 apps/cubes/tools/make_tabless.py      # a few minutes
"""
import itertools, os, random, sys, time
from collections import deque
HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
sys.path.insert(0, APP)
import skewb as S

MOVES = [v + q for v in S.AXES for q in ("", "'")]                # (the white layer: any corner)
TOP_MOVES = [v + q for v in S.TOP for q in ("", "'")]              # (the last steps: the four top corners)
OUT = os.path.join(APP, "tabless.py")


def same(a, b): return a.rstrip("'") == b.rstrip("'")


def perm(m):
    p = S.Skewb()
    for s, i in zip(p.stickers, range(len(S.SLOTS))): s[2] = i
    p.apply(m)
    out = [0] * len(S.SLOTS)
    for pos, nv, i in p.stickers: out[S.SLOT[(tuple(pos), tuple(nv))]] = i
    return out


PERM = {m: perm(m) for m in MOVES}
MOVESET = MOVES
def turn(s, m): return "".join(s[i] for i in PERM[m])


def home(s, piece):
    for p, fs in S.PIECES.items():
        if "".join(sorted(fs)) == piece:
            return all(s[S.SLOT[(p, S.FACE_NORMAL[f])]] in (f,) for f in fs)


def bfs(goal, keep):
    seen = {goal: None}; q = deque([goal]); out = {}
    while q:
        s = q.popleft()
        if keep(s):
            path, t = [], s
            while seen[t] is not None:
                m, prev = seen[t]; path.append(m); t = prev
            out[s] = " ".join(S.invert(m) for m in path)
        for m in MOVES:
            if seen[s] is not None and same(seen[s][0], m): continue
            t = turn(s, m)
            if t not in seen: seen[t] = (m, s); q.append(t)
    return out


def back_table(goal, depth):
    """States up to depth turns from goal -> the turns that made them from goal."""
    seen = {goal: []}; frontier = [goal]
    for _ in range(depth):
        nxt = []
        for s in frontier:
            last = seen[s][-1] if seen[s] else None
            for m in TOP_MOVES:
                if last and same(m, last): continue
                t = turn(s, m)
                if t not in seen: seen[t] = seen[s] + [m]; nxt.append(t)
        frontier = nxt
    return seen


def meet(target, back, depth):
    """The shortest turns from target to the goal (through back), up to depth forward turns."""
    best = None
    seen = {target: []}; frontier = [target]
    for d in range(depth + 1):
        for s in frontier:
            if s in back:
                alg = seen[s] + [S.invert(m) for m in reversed(back[s])]
                alg = S.simplify(alg)
                if best is None or len(alg) < len(best): best = alg
        if best is not None and d >= 1 and len(best) <= d + 1: break
        if d == depth: break
        nxt = []
        for s in frontier:
            last = seen[s][-1] if seen[s] else None
            for m in TOP_MOVES:
                if last and same(m, last): continue
                t = turn(s, m)
                if t not in seen: seen[t] = seen[s] + [m]; nxt.append(t)
        frontier = nxt
    return best


def write(layer, corners, centres):
    with open(OUT, "w") as f:
        f.write('"""The Skewb\'s steps (made by tools/make_tabless.py: don\'t edit); used by skewb.py.\n'
                'LAYER[pieces wanted][state] -> turns; CORNERS, CENTRES [state] -> (turns, the case in words).\n'
                'States: skewb.masked(), colours renamed for how it\'s held."""\n')
        f.write("LAYER = {\n")
        for k, d in sorted(layer.items()):
            f.write("    %r: {\n" % k)
            for s, a in sorted(d.items()): f.write("        %r: %r,\n" % (s, a))
            f.write("    },\n")
        f.write("}\n")
        for name, d in (("CORNERS", corners), ("CENTRES", centres)):
            f.write("%s = {\n" % name)
            for s, a in sorted(d.items()): f.write("    %r: %r,\n" % (s, a))
            f.write("}\n")


corner_case, centre_case = S.corner_case, S.centre_case


def main():
    t0 = time.time()
    corners = [x for x in S.LAYER_PIECES[1:]]
    LAYER = {}
    for k in (1, 2, 3, 4):
        for chosen in itertools.combinations(corners, k):
            track = ["U"] + list(chosen)
            goal = S.masked(S.SOLVED, set(track))
            LAYER[S.track_key(track)] = bfs(goal, lambda s, tr=track: home(s, "U") and sum(home(s, x) for x in tr[1:]) >= len(tr) - 2)
            print("layer %-22s %6d cases  (%.0f s)" % (S.track_key(track), len(LAYER[S.track_key(track)]), time.time() - t0), file=sys.stderr)
    write(LAYER, {}, {})
    import importlib, tabless
    importlib.reload(tabless); S.T = tabless

    # the cases the last two steps meet: solve many scrambles up to there
    rng = random.Random(5)
    corner_cases, centre_cases = set(), set()
    found_at = 0
    for i in range(40000):
        p = S.Skewb(); p.apply(" ".join(S.scramble(rng, 14)))
        sv = S.Solver(p); sv.hold(); sv.layer(); sv.over()
        n0 = len(corner_cases)
        for r in ("", "y", "y'", "y2"):
            t = sv.turned(r)
            corner_cases.add(S.masked(sv.renamed_of(t, sv.last_scheme(t)), set(S.CORNER_PIECES)))
        if len(corner_cases) > n0: found_at = i
    print("corner cases (each way of holding it): %d (the last new one at scramble %d)" % (len(corner_cases), found_at), file=sys.stderr)
    goal_c = S.masked(S.SOLVED, set(S.CORNER_PIECES))
    back = back_table(goal_c, 6)
    CORNERS = {}
    for s in corner_cases:
        if s == goal_c: CORNERS[s] = ("", ""); continue
        alg = meet(s, back, 6)
        if alg is not None: CORNERS[s] = (" ".join(alg), corner_case(s))
    lens = [len(a.split()) for a, _ in CORNERS.values() if a]
    print("corners: %d cases, %d..%d turns  (%.0f s)" % (len(CORNERS), min(lens), max(lens), time.time() - t0), file=sys.stderr)
    write(LAYER, CORNERS, {})
    importlib.reload(tabless); S.T = tabless
    found_at = 0
    for i in range(40000):
        p = S.Skewb(); p.apply(" ".join(S.scramble(rng, 14)))
        sv = S.Solver(p); sv.hold(); sv.layer(); sv.over(); sv.corners()
        n0 = len(centre_cases)
        for r in ("", "y", "y'", "y2"):
            t = sv.turned(r)
            centre_cases.add(S.masked(sv.renamed_of(t, sv.last_scheme(t)), set(S.ALL_PIECES)))
        if len(centre_cases) > n0: found_at = i
    print("centre cases (each way of holding it): %d (the last new one at scramble %d)" % (len(centre_cases), found_at), file=sys.stderr)
    goal_a = S.masked(S.SOLVED, set(S.ALL_PIECES))
    back = back_table(goal_a, 6)
    CENTRES = {}
    for s in centre_cases:
        if s == goal_a: CENTRES[s] = ("", ""); continue
        alg = meet(s, back, 6)
        if alg is not None: CENTRES[s] = (" ".join(alg), centre_case(s))
    lens = [len(a.split()) for a, _ in CENTRES.values() if a]
    print("centres: %d cases, %d..%d turns  (%.0f s)" % (len(CENTRES), min(lens), max(lens), time.time() - t0), file=sys.stderr)
    write(LAYER, CORNERS, CENTRES)
    print("wrote tabless.py", os.path.getsize(OUT), "bytes", file=sys.stderr)


if __name__ == "__main__":
    main()
