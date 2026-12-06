"""Makes yau_cross.bin: Yau's first cross edges, three of the four white edges (each choice of three), how
many turns each placement of them is from its place round the white centre (on top): four tables of a byte
for each (a, b, c), the white stickers' slots as cfop_tables.EDGE_SLOTS numbers them; the one left out
first, then the next... A paired 4x4 edge turns with the outer layers just as a 3x3 edge does, so these are
3x3 tables (as CFOP's cross is).

    python3 apps/cubes/tools/make_yau.py
"""
import os, sys
from collections import deque
HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
sys.path.insert(0, APP)
import cfop, cfop_tables as T

MOVES = [f + q for f in "UDFBRL" for q in ("", "'", "2")]
POS = {s: k for k, s in enumerate(T.EDGE_SLOTS)}
WHERE = {m: [POS[cfop.where(m)[s]] for s in T.EDGE_SLOTS] for m in MOVES}
# the white edges' white stickers at home (white on top), in the order F R B L (as cfop.py's cross)
GOAL = []
for f in "FRBL":
    nv = cfop.NORMAL[f]
    GOAL.append(POS[cfop.SLOT[((nv[0] * 2, 2, nv[2] * 2), (0, 1, 0))]])


def table(keep):
    g = tuple(GOAL[i] for i in keep)
    def idx(t): return (t[0] * 24 + t[1]) * 24 + t[2]
    d = bytearray([255]) * 24 ** 3; d[idx(g)] = 0; q = deque([g])
    while q:
        t = q.popleft(); k = d[idx(t)] + 1
        for m in MOVES:
            w = WHERE[m]; n = (w[t[0]], w[t[1]], w[t[2]])
            if d[idx(n)] == 255: d[idx(n)] = k; q.append(n)
    print("three cross edges (without %s): up to %d turns" % ("FRBL"[[i for i in range(4) if i not in keep][0]], max(b for b in d if b != 255)), file=sys.stderr)
    return d


out = bytearray()
for leave in range(4): out += table([i for i in range(4) if i != leave])
with open(os.path.join(APP, "yau_cross.bin"), "wb") as f: f.write(bytes(out))
print("wrote yau_cross.bin, %d bytes" % len(out), file=sys.stderr)
