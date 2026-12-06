"""Makes megaminx_data.py: the Megaminx's pieces (for drawing), its turns as permutations of its 132
stickers, and every step of its beginner method as tables, so the board only looks things up.

The method:
  white star, white corners (white on top, where they can be seen)
  turn it over (x2)
  the layers up the sides, a piece at a time, lowest first
  the last face: edges' orientation, edges, corners' places, corners' twist (one algorithm per case)

A piece goes in by the shortest sequence that leaves everything already solved where it was, made of:
free turns (faces with nothing solved on them), "move it out of the way, turn, put it back" (a turn,
a free turn, the first turn undone) and, when those can't, three-piece swaps ("set up, swap, undo"
round a free turn). Each step's table covers every place and way round its piece can be.

    python3 apps/cubes/tools/make_megaminx.py
"""
import heapq, itertools, math, os, sys, time
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
sys.path.insert(0, HERE); sys.path.insert(0, APP)
import poly
from pyraminx import _rounded

CUT = 0.62
PHI = (1 + 5 ** .5) / 2
RAW = []
for a in (1, -1):
    for b in (1, -1):
        RAW += [(0, a, b * PHI), (a, b * PHI, 0), (b * PHI, 0, a)]
NAMES = {0: "U", 6: "F", 2: "R", 1: "BR", 7: "BL", 5: "L", 4: "DR", 10: "DL", 8: "DBR", 11: "DBL", 3: "B", 9: "D"}
COLOURS = {"U": (245, 245, 240), "F": (0, 155, 72), "R": (205, 22, 48), "BR": (120, 40, 170), "BL": (255, 210, 0),
           "L": (0, 70, 173), "D": (150, 150, 155), "B": (150, 215, 60), "DBL": (255, 120, 0), "DL": (255, 140, 190),
           "DR": (235, 215, 160), "DBR": (100, 185, 255)}
WORDS = {"U": "white", "F": "green", "R": "red", "BR": "purple", "BL": "yellow", "L": "blue", "D": "grey", "B": "lime",
         "DBL": "orange", "DL": "pink", "DR": "beige", "DBR": "light blue"}
AMOUNTS = {"": 1, "2": 2, "2'": -2, "'": -1}


def main():
    t0 = time.time()
    Bt = poly.Built(RAW, CUT, 5, 3)
    N = Bt.N
    Rf = poly.frame(N[0], N[6])
    nslot = len(Bt.slots)
    face_name = [NAMES[f] for f in range(12)]
    SOLVED = [face_name[f] for (_, f) in Bt.slots]
    ID = np.arange(nslot)

    # turns
    P = {}
    for f in range(12):
        for suf, q in AMOUNTS.items():
            P[face_name[f] + suf] = np.array(Bt.turn(f, q))
    up = N[0]; over_axis = Rf.T @ np.array([1.0, 0, 0])
    for suf, q in AMOUNTS.items():
        P["y" + suf] = np.array(Bt.whole(poly.rotation(up, -q * 2 * math.pi / 5)))
    P["x2"] = np.array(Bt.whole(poly.rotation(over_axis, math.pi)))
    def inv_name(m):
        b = m.rstrip("'2"); s = m[len(b):]
        return b + {"": "'", "'": "", "2": "2'", "2'": "2"}[s]
    def perm(seq):
        Q = ID
        for m in seq: Q = Q[P[m]]
        return Q
    TURNS = [face_name[f] + s for f in range(12) for s in AMOUNTS]

    piece_of_slot = [i for (i, f) in Bt.slots]
    slots_of_piece = {}
    for k, (i, f) in enumerate(Bt.slots): slots_of_piece.setdefault(i, []).append(k)
    def kind(i): return len(Bt.pieces[i]["layers"])        # 1 centre, 2 edge, 3 corner

    def colours_after(seq, start=SOLVED):
        Q = perm(seq); return [start[j] for j in Q]

    # -- the frames: A (white up), B (turned over: white down)
    SOLVED_A = SOLVED
    SOLVED_B = colours_after(["x2"])
    def centroid(i, frame_seq):
        c = Bt.pieces[i]["centre"]
        if frame_seq: c = poly.rotation(over_axis, math.pi) @ c
        return Rf @ c
    def height_az(c): return (round(c[1], 3), math.atan2(c[0], c[2]))

    # targets are named by their stickers' solved colours; in each frame, where they belong
    def piece_colours(i, solved): return tuple(solved[k] for k in slots_of_piece[i])
    def home_slots(colours, solved):
        """The slots (in order of colours) where a piece with these colours belongs, in a frame."""
        for i, ks in slots_of_piece.items():
            if sorted(solved[k] for k in ks) == sorted(colours):
                return tuple(next(k for k in ks if solved[k] == c) for c in colours)
        raise ValueError(colours)

    top_A = [i for i in slots_of_piece if 0 in Bt.pieces[i]["layers"] and kind(i) > 1]
    star = sorted([i for i in top_A if kind(i) == 2], key=lambda i: -height_az(centroid(i, False))[1])
    corners = sorted([i for i in top_A if kind(i) == 3], key=lambda i: -height_az(centroid(i, False))[1])
    order_A = [("star", piece_colours(i, SOLVED_A)) for i in star] + [("corners", piece_colours(i, SOLVED_A)) for i in corners]
    # frame B: pieces by height, lowest first (not the white ones, done; not the top face's, the last layer)
    done_cols = {tuple(sorted(c)) for _, c in order_A}
    rest = []
    for i, ks in slots_of_piece.items():
        if kind(i) == 1: continue
        if 0 in Bt.pieces[i]["layers"]: continue                 # (frame B's top face: the last layer)
        cols = piece_colours(i, SOLVED_B)
        if tuple(sorted(cols)) in done_cols: continue
        h, az = height_az(Rf @ Bt.pieces[i]["centre"])
        rest.append((h, -az, kind(i), cols))
    rest.sort()
    levels = sorted({(h, k) for h, _, k, _ in rest})
    order_B = []
    for n, (h, k) in enumerate(levels):
        key = "layer%d" % (n + 1)
        order_B += [(key, cols) for hh, _, kk, cols in rest if (hh, kk) == (h, k)]
    print("frame B levels:", [(h, k, sum(1 for x in rest if (x[0], x[2]) == (h, k))) for h, k in levels], file=sys.stderr)

    # -- a piece at a time
    def step_table(target, solved_slots, solved, frame):
        goal = home_slots(target, solved)
        S = np.array(sorted(solved_slots), dtype=int)
        def valid(Q): return len(S) == 0 or np.all(Q[S] == S)
        touched = {s for s in solved_slots}
        free_faces = [f for f in range(12) if not any(f in Bt.pieces[piece_of_slot[s]]["layers"] for s in touched)]
        free = [face_name[f] + s for f in free_faces for s in AMOUNTS]
        macros = {}
        def add(seq):
            Q = perm(seq)
            if not valid(Q): return
            key = Q.tobytes()
            if key not in macros or len(seq) < len(macros[key][0]): macros[key] = (list(seq), Q)
        for m in free: add([m])
        for X in TURNS:
            for a in free:
                if a.rstrip("'2") == X.rstrip("'2"): continue
                add([X, a, inv_name(X)])
        # edge insertions round a free face T: T X T' X' T' Y' T Y (X, Y side by side, both next to T)
        def nb(f, g): return abs(N[f] @ N[g] - 1 / 5 ** .5) < 1e-6
        for T in free_faces:
            t = face_name[T]
            for X in range(12):
                for Y in range(12):
                    if not (nb(T, X) and nb(T, Y) and nb(X, Y)): continue
                    x, y = face_name[X], face_name[Y]
                    for u, ui in ((t, t + "'"), (t + "'", t)):
                        add([u, x, ui, x + "'", ui, y + "'", u, y])
                        add([u, x + "'", ui, x, ui, y, u, y + "'"])
        # (every place it can be: not where a solved piece of its kind already is)
        same_kind = {piece_of_slot[s] for s in solved_slots if kind(piece_of_slot[s]) == len(target)}
        need = 60 - len(same_kind) * len(target)
        table = solve_states(goal, macros, kind_n=len(target))
        if len(table) < need:
            # three-piece swaps round a free turn: X a X' b X a' X' b'
            for X in [face_name[f] + s for f in range(12) for s in ("", "'")]:
                for a in TURNS:
                    if a.rstrip("'2") == X.rstrip("'2"): continue
                    C = [X, a, inv_name(X)]; Ci = [X, inv_name(a), inv_name(X)]
                    for b in free:
                        if b.rstrip("'2") in (X.rstrip("'2"),): continue
                        add(C + [b] + Ci + [inv_name(b)])
            table = solve_states(goal, macros, kind_n=len(target))
        return goal, table, len(macros), need

    def solve_states(goal, macros, kind_n):
        """Every place-and-way-round of the piece (its stickers' slots) -> the turns home, cheapest."""
        best = {goal: (0, None, None)}
        heap = [(0, goal)]
        ms = list(macros.values())
        while heap:
            c, st = heapq.heappop(heap)
            if best[st][0] < c: continue
            for seq, Q in ms:
                prev = tuple(int(Q[s]) for s in st)          # (the state that this macro takes to st)
                nc = c + len(seq)
                if prev not in best or nc < best[prev][0]:
                    best[prev] = (nc, seq, st); heapq.heappush(heap, (nc, prev))
        out = {}
        for st in best:
            seq, cur = [], st
            while best[cur][1] is not None:
                seq += best[cur][1]; cur = best[cur][2]
            out[st] = " ".join(simplify(seq))
        return out

    def simplify(seq):
        out = []
        def amt(m): b = m.rstrip("'2"); return AMOUNTS[m[len(b):]]
        for m in seq:
            b = m.rstrip("'2")
            if out and out[-1].rstrip("'2") == b:
                t = (amt(out[-1]) + amt(m)) % 5; out.pop()
                if t: out.append(b + {1: "", 2: "2", 3: "2'", 4: "'"}[t])
            else: out.append(m)
        return out

    STEPS = []
    solved_slots = set()
    for frame, order, solved in (("A", order_A, SOLVED_A), ("B", order_B, SOLVED_B)):
        if frame == "B":
            # the white pieces, now underneath
            solved_slots = set()
            for _, cols in order_A: solved_slots |= set(home_slots(cols, SOLVED_B))
        for key, target in order:
            goal, table, nm, need = step_table(target, solved_slots, solved, frame)
            lens = [len(v.split()) for v in table.values()]
            print("%s %-8s %-26s %2d states, up to %2d turns (%d macros)  %.0fs" % (frame, key, "-".join(WORDS[c] for c in target), len(table), max(lens), nm, time.time() - t0), file=sys.stderr)
            if len(table) < need: raise SystemExit("a step can't reach every case (%d of %d)" % (len(table), need))
            STEPS.append((frame, key, target, {"".join("%03d" % s for s in st): a for st, a in table.items()}))
            solved_slots |= set(goal)

    # -- the last face (frame B's top): four steps, one algorithm per case
    ll_pieces = [i for i in slots_of_piece if 0 in Bt.pieces[i]["layers"] and kind(i) > 1]
    ll_edges = [i for i in ll_pieces if kind(i) == 2]; ll_corners = [i for i in ll_pieces if kind(i) == 3]
    E = sorted(k for i in ll_edges for k in slots_of_piece[i]); C = sorted(k for i in ll_corners for k in slots_of_piece[i])
    LL = set(E) | set(C)
    F2L = np.array([k for k in range(nslot) if k not in LL and len(Bt.pieces[piece_of_slot[k]]["layers"]) > 1])
    top = SOLVED_B[[k for k in range(nslot) if Bt.slots[k][1] == 0][0]]
    Uface = [k for k in range(nslot) if Bt.slots[k][1] == 0]
    # the library: U turns, and commutators round a U turn that keep the rest
    lib = {}
    def add_lib(seq):
        Q = perm(seq)
        if not np.all(Q[F2L] == F2L): return
        key = Q.tobytes()
        if key not in lib or len(seq) < len(lib[key][0]): lib[key] = (list(seq), Q)
    for s in AMOUNTS: add_lib(["U" + s])
    sides = ["F", "R", "L", "BR", "BL", "DR", "DL"]
    for X in [x + s for x in sides for s in ("", "'", "2", "2'")]:
        for a in [x + s for x in sides + ["U"] for s in AMOUNTS]:
            if a.rstrip("'2") == X.rstrip("'2"): continue
            Cj = [X, a, inv_name(X)]; Ci = [X, inv_name(a), inv_name(X)]
            for b in ("U", "U'", "U2", "U2'"):
                add_lib(Cj + [b] + Ci + [inv_name(b)])
                add_lib([b] + Cj + [inv_name(b)] + Ci)
    for seq in ("F R U R' U' F'", "F U R U' R' F'", "R U R' U R U2' R'", "R U2 R' U' R U' R'"):
        add_lib(seq.split())
    def nb(f, g): return abs(N[f] @ N[g] - 1 / 5 ** .5) < 1e-6
    ring = [f for f in range(12) if nb(0, f)]                          # (the faces round the top)
    for X in ring:
        for Y in ring:
            if X == Y or nb(X, Y): continue                            # (two apart: like R and L)
            x, y = face_name[X], face_name[Y]
            for u, ui in (("U", "U'"), ("U'", "U"), ("U2", "U2'"), ("U2'", "U2")):
                seq = [u, x, ui, y + "'", u, x + "'", ui, y]
                add_lib(seq); add_lib([inv_name(m) for m in reversed(seq)])
    for X in ring:
        for Y in range(12):
            if Y == 0 or Y in ring or not nb(X, Y): continue           # (a face below it)
            x, y = face_name[X], face_name[Y]
            Pm = [x + "'", y + "'", x, y]
            for a in range(1, 6):
                for b in range(1, 6):
                    for u in ("U", "U'", "U2", "U2'"):
                        add_lib(Pm * a + [u] + Pm * b + [inv_name(u)])
    print("last-face library: %d algorithms" % len(lib), file=sys.stderr)

    def ll_table(name, proj, keep):
        """keep(Q): may this algorithm be used here (what it must leave alone); proj(colours) -> the case."""
        ms = [(seq, Q) for seq, Q in lib.values() if keep(Q)]
        goal_cols = SOLVED_B
        g = proj(goal_cols)
        best = {g: (0, None, None, goal_cols)}
        heap = [(0, g)]
        while heap:
            c, key = heapq.heappop(heap)
            if best[key][0] < c: continue
            cols = best[key][3]
            for seq, Q in ms:
                Qi = np.empty_like(Q); Qi[Q] = np.arange(len(Q))
                prev_cols = [cols[j] for j in Qi]                     # (the colours this algorithm takes to cols)
                pk = proj(prev_cols); nc = c + len(seq)
                if pk not in best or nc < best[pk][0]:
                    best[pk] = (nc, seq, key, prev_cols); heapq.heappush(heap, (nc, pk))
        out = {}
        for key in best:
            seq, cur = [], key
            while best[cur][1] is not None:
                seq += best[cur][1]; cur = best[cur][2]
            out[key] = " ".join(simplify(seq))
        lens = [len(v.split()) for v in out.values() if v]
        print("last face %-12s %3d cases, %d algorithms usable, up to %d turns" % (name, len(out), len(ms), max(lens) if lens else 0), file=sys.stderr)
        return out

    def keeps(Q, slots): return all(Q[k] == k for k in slots)
    EO = ll_table("edge flips", lambda cols: "".join("1" if cols[k] == top else "0" for k in E), lambda Q: True)
    EP = ll_table("edges", lambda cols: "".join(cols[k] for k in E).replace("", ""),
                  lambda Q: all((Q[k] in Uface) == (k in Uface) for k in E))
    corner_pos = {i: slots_of_piece[i] for i in ll_corners}
    def cp_proj(cols): return "|".join("".join(sorted(cols[k] for k in ks)) for i, ks in sorted(corner_pos.items()))
    CP = ll_table("corner places", cp_proj, lambda Q: keeps(Q, E))
    def same_places(Q):
        for i, ks in corner_pos.items():
            if {int(Q[k]) for k in ks} != set(ks): return False
        return True
    CO = ll_table("corner twists", lambda cols: "".join(cols[k] for k in C), lambda Q: keeps(Q, E) and same_places(Q))

    # -- the pieces, for drawing (the screen's frame)
    geom = []
    for i, pc in enumerate(Bt.pieces):
        faces = []
        for kd, f, pts in pc["faces"]:
            if kd == "outer":
                cen = np.mean(pts, axis=0)
                faces.append(([tuple(round(float(v), 5) for v in Rf @ (cen + (p - cen) * 1.012)) for p in pts], 2, None))
                st = _rounded([tuple(p) for p in pts], 0.84, 0.05)
                faces.append(([tuple(round(float(v), 5) for v in Rf @ (np.array(p) + N[f] * 0.006)) for p in st], 1, face_name[f]))
            else:
                faces.append(([tuple(round(float(v), 5) for v in Rf @ p) for p in pts], 0, None))
        geom.append((tuple(round(float(v), 5) for v in Rf @ pc["centre"]), faces))

    out = os.path.join(APP, "megaminx_data.py")
    with open(out, "w") as fh:
        fh.write('"""The Megaminx (made by tools/make_megaminx.py: don\'t edit); used by megaminx.py."""\n')
        fh.write("CUT = %r\nFACES = %r\n" % (CUT, face_name))
        fh.write("NORMALS = %r\n" % ({face_name[f]: tuple(round(float(v), 6) for v in Rf @ N[f]) for f in range(12)},))
        fh.write("COLOURS = %r\nWORDS = %r\n" % (COLOURS, WORDS))
        fh.write("SLOT_PIECE = %r\n" % (piece_of_slot,))
        fh.write("SOLVED = %r\n" % (SOLVED_A,))
        fh.write("PERMS = {\n")
        for m in sorted(P): fh.write("    %r: %r,\n" % (m, tuple(int(v) for v in P[m])))
        fh.write("}\n")
        fh.write("GEOMETRY = [\n")
        for c, faces in geom: fh.write("    (%r, %r),\n" % (c, faces))
        fh.write("]\n")
        fh.write("STEPS = [\n")
        for frame, key, target, table in STEPS:
            fh.write("    (%r, %r, %r, {\n" % (frame, key, target))
            for st, a in sorted(table.items()): fh.write("        %r: %r,\n" % (st, a))
            fh.write("    }),\n")
        fh.write("]\n")
        fh.write("LL_EDGES = %r\nLL_CORNERS = %r\nTOP = %r\n" % (E, [tuple(ks) for i, ks in sorted(corner_pos.items())], top))
        for name, t in (("EO", EO), ("EP", EP), ("CP", CP), ("CO", CO)):
            fh.write("%s = {\n" % name)
            for k, a in sorted(t.items()): fh.write("    %r: %r,\n" % (k, a))
            fh.write("}\n")
    print("wrote", out, os.path.getsize(out), "bytes  (%.0f s)" % (time.time() - t0), file=sys.stderr)


if __name__ == "__main__":
    main()
