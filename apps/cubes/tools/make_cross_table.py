"""Makes solve3.py's CROSS table: for each place a white edge can be (relative to its slot, held at the
front-top), the shortest turns that put it in its slot without disturbing the other three top edges.

    python3 apps/cubes/tools/make_cross_table.py      # prints the table, to paste into solve3.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from puzzle import Cube

FACES = [f + s for f in "UDFBRL" for s in ("", "'", "2")]


def edge_state(c, pieces):
    """(position, normal of its white sticker) for each tracked edge, by its colours."""
    out = []
    for cols in pieces:
        for p, sts in c.pieces().items():
            if sorted(f for _, f in sts) == sorted(cols):
                out.append((p, [nv for nv, f in sts if f == "U"][0]))
    return tuple(out)


def main():
    base = Cube(3)
    track = [("U", "F"), ("U", "B"), ("U", "L"), ("U", "R")]   # target first; others must stay put
    goal = edge_state(base, track)
    others = goal[1:]
    # BFS from the goal backwards, over the four edges' states (moves are invertible: walk forwards
    # from the goal with inverse moves and record the inverse path)
    from collections import deque
    from puzzle import invert
    mv = {m: base.move(m) for m in FACES}
    def step(state, m):
        out = []
        for p, nv in state:
            if p[mv[m].axis] in mv[m].layers:
                from puzzle import rot90
                p, nv = rot90(p, mv[m].axis, mv[m].q), rot90(nv, mv[m].axis, mv[m].q)
            out.append((p, nv))
        return tuple(out)
    seen = {goal: []}
    q = deque([goal])
    while q:
        s = q.popleft()
        if len(seen[s]) >= 7: continue
        for m in FACES:
            t = step(s, invert(m))
            if t not in seen:
                seen[t] = [m] + seen[s]                         # (do m, then the rest, to reach the goal)
                q.append(t)
    table = {}
    for s, path in seen.items():
        if s[1:] == others and s[0] not in table:
            table[s[0]] = path
    for k in sorted(table, key=lambda k: (len(table[k]), k)):
        print("    %r: %r," % (k, " ".join(table[k])))
    print(len(table), "cases", file=sys.stderr)


if __name__ == "__main__":
    main()
