"""Makes fto_data.py: the Face Turning Octahedron's pieces (for drawing), its turns as permutations of
its 72 stickers, and its beginner method's steps as tables, so the board only looks things up.

The method, a piece at a time:
  white on top: its corners, edges, triangles, then the rest of the top layer
  turn it over (x2)
  the middle: edges, triangles
  the last layer: corners, edges, triangles

Each piece goes in by the shortest chain of moves that leave every piece already solved where it was:
turns, "out of the way, turn, back" (X a X'), and commutators (A B A' B', with A and B turns or X a X':
the way FTO triangles are moved three at a time). Each step's table covers every place and way round
the piece can be.

    python3 apps/cubes/tools/make_fto.py
"""
import heapq, itertools, math, os, sys, time
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
sys.path.insert(0, HERE); sys.path.insert(0, APP)
import poly
from pyraminx import _rounded

CUT = 1 / 3
RAW = [(a, b, c) for a in (1, -1) for b in (1, -1) for c in (1, -1)]
COLOURS = {"U": (245, 245, 240), "F": (0, 155, 72), "BR": (205, 22, 48), "BL": (0, 70, 173), "D": (255, 210, 0),
           "B": (130, 50, 180), "R": (255, 120, 0), "L": (150, 150, 155)}
WORDS = {"U": "white", "F": "green", "BR": "red", "BL": "blue", "D": "yellow", "B": "purple", "R": "orange", "L": "grey"}


def main():
    t0 = time.time()
    Bt = poly.Built(RAW, CUT, 3, 4)
    N = Bt.N
    # name the faces: U (1,1,1) on top; F the face sharing an edge with U nearest the front
    U = 0
    up_nb = [f for f in range(8) if abs(N[f] @ N[U] - 1 / 3) < 1e-6]
    Rf0 = poly.frame(N[U], N[up_nb[0]])
    F = up_nb[0]
    Rf = Rf0
    name = {}
    for f in range(8):
        v = Rf @ N[f]; az = math.degrees(math.atan2(v[0], v[2]))
        if f == U: name[f] = "U"
        elif v[1] < -0.9: name[f] = "D"
        elif v[1] > 0:
            name[f] = "F" if abs(az) < 1 else ("BR" if az > 0 else "BL")
        else:
            name[f] = "B" if abs(abs(az) - 180) < 1 else ("R" if az > 0 else "L")
    assert sorted(name.values()) == sorted(COLOURS), name
    face_name = [name[f] for f in range(8)]
    nslot = len(Bt.slots)
    SOLVED = [face_name[f] for (_, f) in Bt.slots]
    ID = np.arange(nslot)

    P = {}
    for f in range(8):
        P[face_name[f]] = np.array(Bt.turn(f, 1)); P[face_name[f] + "'"] = np.array(Bt.turn(f, -1))
    over_axis = Rf.T @ np.array([1.0, 0, 0])
    P["x2"] = np.array(Bt.whole(poly.rotation(over_axis, math.pi)))
    TURNS = [face_name[f] + s for f in range(8) for s in ("", "'")]
    def inv(m): return m if m == "x2" else (m[:-1] if m.endswith("'") else m + "'")
    def perm(seq):
        Q = ID
        for m in seq: Q = Q[P[m]]
        return Q
    def simplify(seq):
        out = []
        for m in seq:
            if out and out[-1].rstrip("'") == m.rstrip("'") and m != "x2":
                t = ((-1 if out[-1].endswith("'") else 1) + (-1 if m.endswith("'") else 1)) % 3
                b = m.rstrip("'"); out.pop()
                if t == 1: out.append(b)
                elif t == 2: out.append(b + "'")
            else: out.append(m)
        return out

    piece_of_slot = [i for (i, f) in Bt.slots]
    slots_of_piece = {}
    for k, (i, f) in enumerate(Bt.slots): slots_of_piece.setdefault(i, []).append(k)
    def nst(i): return len(slots_of_piece.get(i, []))         # 4 corner, 2 edge, 1 triangle
    def height(i): return (Rf @ Bt.pieces[i]["centre"])[1]

    # the library: turns, X a X', and commutators of those
    singles = [[m] for m in TURNS]
    conj = [[X, a, inv(X)] for X in TURNS for a in TURNS if a.rstrip("'") != X.rstrip("'")]
    base = singles + conj
    lib_seqs, lib_perms = [], []
    for s in base: lib_seqs.append(s); lib_perms.append(perm(s))
    bp = [perm(s) for s in base]; bpi = [np.argsort(q) for q in bp]
    for i, A in enumerate(base):
        for j, B in enumerate(base):
            if i == j: continue
            seq = simplify(A + B + [inv(m) for m in reversed(A)] + [inv(m) for m in reversed(B)])
            if not seq: continue
            lib_seqs.append(seq); lib_perms.append(bp[i][bp[j]][bpi[i]][bpi[j]])
    LP = np.array(lib_perms)
    for s, q in zip(lib_seqs[:50], LP[:50]): assert np.array_equal(perm(s), q)
    print("library: %d sequences  (%.0f s)" % (len(lib_seqs), time.time() - t0), file=sys.stderr)

    def macros_for(solved_slots):
        S = np.array(sorted(solved_slots), dtype=int)
        ok = np.all(LP[:, S] == S, axis=1) if len(S) else np.ones(len(LP), bool)
        best = {}
        for k in np.nonzero(ok)[0]:
            key = LP[k].tobytes()
            if key not in best or len(lib_seqs[k]) < len(best[key][0]): best[key] = (lib_seqs[k], LP[k])
        return list(best.values())

    def reachable(goal):
        seen = {goal}; q = [goal]
        while q:
            st = q.pop()
            for m in TURNS:
                Qi = np.argsort(P[m]); nxt = tuple(int(Qi[s]) for s in st)
                if nxt not in seen: seen.add(nxt); q.append(nxt)
        return seen

    def table_for(goal, macros):
        best = {goal: (0, None, None)}; heap = [(0, goal)]
        for _ in [0]:
            pass
        while heap:
            c, st = heapq.heappop(heap)
            if best[st][0] < c: continue
            for seq, Q in macros:
                prev = tuple(int(Q[s]) for s in st)
                nc = c + len(seq)
                if prev not in best or nc < best[prev][0]:
                    best[prev] = (nc, seq, st); heapq.heappush(heap, (nc, prev))
        out = {}
        for st in best:
            seq, cur = [], st
            while best[cur][1] is not None: seq += best[cur][1]; cur = best[cur][2]
            out[st] = " ".join(simplify(seq))
        return out

    # the steps: (frame, key, piece positions in order)
    SOLVED_B = [SOLVED[j] for j in P["x2"]]
    top = [i for i in slots_of_piece if 0 in Bt.pieces[i]["layers"]]
    mid = [i for i in slots_of_piece if i not in top and height(i) > -0.5 and abs(height(i)) < 0.5 and not any(face_name[f] == "D" for f in Bt.pieces[i]["layers"])]
    def az(i): c = Rf @ Bt.pieces[i]["centre"]; return math.atan2(c[0], c[2])
    def on_U(i): return any(Bt.slots[k][1] == U for k in slots_of_piece[i])
    plan = [("A", "corners", sorted([i for i in top if nst(i) == 4], key=az)),
            ("A", "edges", sorted([i for i in top if nst(i) == 2], key=az)),
            ("A", "whites", sorted([i for i in top if nst(i) == 1 and on_U(i)], key=az)),
            ("A", "sides", sorted([i for i in top if nst(i) == 1 and not on_U(i)], key=az)),
            ("B", "midedges", sorted([i for i in mid if nst(i) == 2], key=az)),
            ("B", "midtris", sorted([i for i in mid if nst(i) == 1], key=az)),
            ("B", "llcorners", sorted([i for i in top if nst(i) == 4], key=az)),
            ("B", "lledges", sorted([i for i in top if nst(i) == 2], key=az)),
            ("B", "lltris", sorted([i for i in top if nst(i) == 1], key=lambda i: (not on_U(i), az(i))))]
    count = sum(len(p) for _, _, p in plan)
    assert count == len(slots_of_piece) - sum(1 for i in slots_of_piece if nst(i) == 0), count
    STEPS = []
    solved_slots = set()
    for frame, key, pcs in plan:
        sol = SOLVED if frame == "A" else SOLVED_B
        if frame == "B" and not any(f == "B" for f, *_ in STEPS):
            Px = P["x2"]; Pxi = np.argsort(Px)
            solved_slots = {int(Pxi[s]) for s in solved_slots}
        for n, i in enumerate(pcs):
            goal = tuple(slots_of_piece[i])
            target = tuple(sol[k] for k in goal)
            last = (frame, key) == ("B", "lltris") and n == len(pcs) - 1
            macros = macros_for(solved_slots)
            table = table_for(goal, macros)
            need = {st for st in reachable(goal) if not (set(st) & solved_slots)}
            missing = need - set(table)
            lens = [len(a.split()) for a in table.values()]
            print("%s %-9s %-26s %3d of %3d states, up to %2d turns (%d macros)  %.0fs" % (frame, key, "-".join(WORDS[c] for c in target), len(need) - len(missing), len(need), max(lens), len(macros), time.time() - t0), file=sys.stderr)
            for setups in ([[m] for m in TURNS], [[m, n] for m in TURNS for n in TURNS if m.rstrip("'") != n.rstrip("'")]):
                if not missing: break
                S = np.array(sorted(solved_slots), dtype=int)
                extra = []
                for su in setups:
                    Ps = perm(su); Psi = np.argsort(Ps)
                    M = Ps[LP][:, Psi]
                    ok = np.nonzero(np.all(M[:, S] == S, axis=1))[0]
                    for k in ok: extra.append((simplify(su + lib_seqs[k] + [inv(x) for x in reversed(su)]), M[k]))
                have = {q.tobytes() for _, q in macros}
                macros = macros + [(sq, q) for sq, q in extra if q.tobytes() not in have]
                table = table_for(goal, macros)
                missing = need - set(table); lens = [len(a.split()) for a in table.values()]
                print("    + set-ups of %d: %d macros, %d of %d states, up to %d turns" % (len(setups[0]), len(macros), len(need) - len(missing), len(need), max(lens)), file=sys.stderr)
            if missing: print("    (%d states not reached: if a solve ever meets one, fto.py says so)" % len(missing), file=sys.stderr)
            STEPS.append((frame, key, target, {"".join("%02d" % s for s in st): a for st, a in table.items() if st in need or st == goal}))
            solved_slots |= set(goal)

    # pieces for drawing (the screen's frame), and which drawn piece each sticker is on
    drawn = [i for i in range(len(Bt.pieces)) if Bt.pieces[i]["layers"] or nst(i)]
    index = {i: n for n, i in enumerate(drawn)}
    geom = []
    for i in drawn:
        pc = Bt.pieces[i]; faces = []
        for kd, f, pts in pc["faces"]:
            if kd == "outer":
                cen = np.mean(pts, axis=0)
                faces.append(([tuple(round(float(v), 5) for v in Rf @ (cen + (p - cen) * 1.012)) for p in pts], 2, None))
                st = _rounded([tuple(p) for p in pts], 0.80, 0.05)
                faces.append(([tuple(round(float(v), 5) for v in Rf @ (np.array(p) + N[f] * 0.006)) for p in st], 1, face_name[f]))
            else:
                faces.append(([tuple(round(float(v), 5) for v in Rf @ p) for p in pts], 0, None))
        geom.append((tuple(round(float(v), 5) for v in Rf @ pc["centre"]), faces))

    out = os.path.join(APP, "fto_data.py")
    with open(out, "w") as fh:
        fh.write('"""The Face Turning Octahedron (made by tools/make_fto.py: don\'t edit); used by fto.py."""\n')
        fh.write("CUT = %r\n" % CUT)
        fh.write("NORMALS = %r\n" % ({face_name[f]: tuple(round(float(v), 6) for v in Rf @ N[f]) for f in range(8)},))
        fh.write("COLOURS = %r\nWORDS = %r\n" % (COLOURS, WORDS))
        fh.write("SLOT_PIECE = %r\n" % ([index[i] for i in piece_of_slot],))
        fh.write("SOLVED = %r\n" % (SOLVED,))
        fh.write("PERMS = {\n")
        for m in sorted(P): fh.write("    %r: %r,\n" % (m, tuple(int(v) for v in P[m])))
        fh.write("}\nGEOMETRY = [\n")
        for c, faces in geom: fh.write("    (%r, %r),\n" % (c, faces))
        fh.write("]\nSTEPS = [\n")
        for frame, key, target, table in STEPS:
            fh.write("    (%r, %r, %r, {\n" % (frame, key, target))
            for st, a in sorted(table.items()): fh.write("        %r: %r,\n" % (st, a))
            fh.write("    }),\n")
        fh.write("]\n")
    print("wrote", out, os.path.getsize(out), "bytes  (%.0f s)" % (time.time() - t0), file=sys.stderr)


if __name__ == "__main__":
    main()
