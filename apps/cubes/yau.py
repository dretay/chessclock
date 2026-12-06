"""The 4x4 by Yau, the method most 4x4 speedcubers use: the cross is built while the cube is still being
reduced, so the 3x3 part starts at F2L.

1. White and yellow centres (solve4's way: a turn, or set up, swap three, undo).
2. Three white edges: paired, then placed round the white centre (yau_cross.bin: each turn one nearer).
3. The other four centres, keeping those three edges.
4. The last white edge, paired and placed: the cross.
5. The other eight edges paired (solve4's 3-cycles; the last two, if crossed, its algorithms).
6. As a 3x3, by CFOP from F2L (cfop.py), with the 4x4's parity fixes when OLL or PLL meets a case no 3x3
   can have: one edge flipped, or two swapped.
"""
import os, random
import solve3, solve4, cfop, cfop_tables as CT
from solve4 import EDGES, FIRST, SLOT, T, lookup, translate, turned, to3, invert
from puzzle import Cube

METHOD_NAME = "Yau"
HERE = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(HERE, "yau_cross.bin"), "rb") as _f: CROSS3 = _f.read()
SIDES = "FRBL"
POS = {s: k for k, s in enumerate(CT.EDGE_SLOTS)}
OUTER = [f + q for f in "UDFBRL" for q in ("", "'", "2")]
WHERE3 = {m: [POS[cfop.where(m)[s]] for s in CT.EDGE_SLOTS] for m in OUTER}

TEXTS = dict(solve4.TEXTS)
TEXTS.update({
    "yc2": ("White & yellow centres", "Yau, the speedcubers' 4×4 method. First the white centre on top and "
            "yellow opposite it. The cross comes next, before the other centres."),
    "ycross3": ("Three cross edges", "Pair three of the white edges, each with its twin, then put them round "
                "the white centre. Only outer turns to place them: they keep the centres."),
    "yc4": ("The other centres", "Green, red, blue, orange: each between its cross edge's colour and the "
            "yellow, without disturbing those three edges."),
    "ycross4": ("Last cross edge", "Pair the last white edge and put it in: the white cross is done."),
    "edges": ("The other edges", "The eight edges left, each piece paired with its twin, three at a time, "
              "keeping the centres and the cross."),
})


def p3(p):
    """A 4x4 piece position as the 3x3's (the reduced cube's)."""
    return tuple(0 if abs(c) == 1 else (2 if c > 0 else -2) for c in p)


class Yau(solve4.Solver4):
    TEXTS = TEXTS
    L2E_CAPTION = "Two edges hold each other's pieces: swap one's two (the flip fix), then swap three"

    def white_edges(self):
        """{side colour: the white sticker's slot (the 3x3's EDGE_SLOTS numbering)} for the paired white edges."""
        out = {}
        for e, (q1, q2) in EDGES.items():
            if not self.paired(e): continue
            w = dict((c, nv) for nv, c in self.wings(q1))
            if "U" in w:
                side = [c for c in w if c != "U"][0]
                out[side] = POS[cfop.SLOT[(p3(q1), w["U"])]]
        return out

    def pair_white(self, st, need):
        """Pair white edges (each piece with its twin, 3-cycles) until need of them are."""
        for _ in range(30):
            done = [e for e in EDGES if self.paired(e) and "U" in [c for _, c in self.wings(EDGES[e][0])]]
            if len(done) >= need: return
            locked = {FIRST[SLOT[(p, nv)]] for e in done for p in EDGES[e] for nv, _ in self.wings(p)}
            by_colours = {}
            for es in EDGES.values():
                for p in es: by_colours.setdefault(frozenset(f for _, f in self.wings(p)), []).append(p)
            best = None
            for e in EDGES:
                if self.paired(e): continue
                for keep, other in (EDGES[e], EDGES[e][::-1]):
                    (n1, x), (n2, y) = self.wings(keep)
                    if "U" not in (x, y): continue
                    twin = [p for p in by_colours[frozenset((x, y))] if p != keep][0]
                    a = SLOT[(twin, [nv for nv, f in self.wings(twin) if f == x][0])]
                    b = SLOT[(other, n1)]
                    for c, n, alg, mm in lookup(T.WING, a, b):
                        if c in locked or c == FIRST[SLOT[(keep, n1)]]: continue
                        if best is None or n < best[0]: best = (n, translate(alg, mm), x, y)
            if best is None: raise RuntimeError("yau: no way to pair a white edge")
            side = best[3] if best[2] == "U" else best[2]
            self.do(st, "Pair the white-%s edge: set up, swap three, undo" % solve3.NAMES[side], best[1])
        raise RuntimeError("yau: white edges")

    def place(self, st, sides, dist, idx, caption):
        """Walk a cross table down: the white edges of sides into place round the white centre (outer turns)."""
        we = self.white_edges()
        t = [we[s] for s in sides]
        d = dist(idx(t)); out = []
        if d == 255: raise RuntimeError("yau: cross")
        while d:
            for m in OUTER:
                w = WHERE3[m]; u = [w[k] for k in t]
                if dist(idx(u)) == d - 1: out.append(m); t, d = u, d - 1; break
        self.do(st, caption, out)

    def cross3(self):
        st = self.stage("ycross3")
        self.pair_white(st, 3)
        we = self.white_edges()
        best = None
        for leave in range(4):                          # (the three paired, or of four the nearest three)
            keep = [SIDES[i] for i in range(4) if i != leave]
            if not all(s in we for s in keep): continue
            base = 24 ** 3 * leave
            k = CROSS3[base + (we[keep[0]] * 24 + we[keep[1]]) * 24 + we[keep[2]]]
            if best is None or k < best[0]: best = (k, leave, keep)
        _, leave, keep = best
        base = 24 ** 3 * leave
        self.place(st, keep, lambda i: CROSS3[base + i], lambda t: (t[0] * 24 + t[1]) * 24 + t[2],
                   "Put them round the white centre: %d outer turns" % best[0])
        self.cross_sides = keep

    def cross_slots(self, sides):
        """Every sticker slot of the cross edges in place (the centres must keep them)."""
        out = set()
        for s in sides:
            nv = solve4.FACE_NORMAL[s]
            e = (nv[0] * 3, 3, nv[2] * 3)
            for p in EDGES[e]: out |= {i for _, i in solve4.WING_SLOTS[p]}
        return out

    def cross_ok(self):
        return all(self.cols[i] == "U" or True for i in ()) and self.white_edges_home() == 4

    def white_edges_home(self):
        we = self.white_edges(); n = 0
        for s in SIDES:
            nv = solve4.FACE_NORMAL[s]
            if we.get(s) == POS[cfop.SLOT[((nv[0] * 2, 2, nv[2] * 2), (0, 1, 0))]]: n += 1
        return n

    def last_two(self):
        """Two edges left, each holding one of the other's pieces: no 3-cycle pairs them, and solve4's
        last-two algorithms turn the top (the cross). Instead, swap the two pieces of one of them (the flip
        fix, which moves nothing else), then a 3-cycle among their pieces, set up with an outer turn and
        undone: both pure, so the rest stays as it is."""
        cols = self.colours()
        loose = []
        for e, ps in EDGES.items():
            if not self.paired(e): loose += [i for p in ps for _, i in solve4.WING_SLOTS[p]]
        flips = {}
        for S in [[]] + [[f + q] for f in "RLUDFB" for q in ("", "'", "2")]:
            for g, mm in T.ROTS:
                alg = [mm[m] for m in solve4.OLL_PARITY.split()]
                seq = solve3.simplify(S + alg + [invert(m) for m in reversed(S)])
                c = turned(cols, seq)
                changed = frozenset(i for i in range(len(c)) if c[i] != cols[i])
                if changed and changed <= set(loose) and (changed not in flips or len(seq) < len(flips[changed][0])):
                    flips[changed] = (seq, c)
        best = None
        for seq, c0 in flips.values():
            for S in [[]] + [[f + q] for f in "RLUDFB" for q in ("", "'", "2")]:
                w = solve4.perm(" ".join(S)) if S else None
                inv = [0] * len(c0)
                if w:
                    for j, k in enumerate(w): inv[k] = j
                for a in loose:
                    for b in loose:
                        if a == b: continue
                        a2, b2 = (inv[a], inv[b]) if w else (a, b)
                        for _, n, alg, mm in lookup(T.WING, a2, b2):
                            full = seq + solve3.simplify(S + translate(alg, mm) + [invert(m) for m in reversed(S)])
                            if best is not None and len(full) >= len(best): continue
                            c = turned(cols, full)
                            if self.paired_count(c) == 12 and all(c[i] == cols[i] for i in range(len(c)) if i not in loose):
                                best = full
        if best is None: raise RuntimeError("yau: last two edges")
        return best

    def run(self):
        st = self.stage("yc2")
        locked = self.centre_face(st, "U", "U", set())
        locked = self.centre_face(st, "D", "D", locked)
        self.cross3()
        st = self.stage("yc4")
        keep = locked | self.cross_slots(self.cross_sides)
        for f in SIDES: keep = self.centre_face(st, f, f, keep)
        st = self.stage("ycross4")
        self.pair_white(st, 4)
        self.place(st, list(SIDES), lambda i: cfop.CROSS[i], lambda t: ((t[0] * 24 + t[1]) * 24 + t[2]) * 24 + t[3],
                   "Put it in: the white cross")
        self.edges()
        if self.white_edges_home() != 4: raise RuntimeError("yau: the cross came apart")
        Finish(self).run()
        if any(len({self.cols[i] for i in solve4.FACE_ALL[f]}) != 1 for f in solve4.FACE_ALL):
            raise RuntimeError("yau: not solved")
        for s in self.stages:
            if not s.parts: s.add("Already done", [], None)
        return self.stages


class Finish(cfop.Solver):
    """The reduced cube by CFOP from F2L: its moves made on the 4x4 too; the two parities."""
    def __init__(self, y):
        self.y = y
        super().__init__(to3(y.cols))
        self.stages = y.stages

    def do(self, st, caption, moves, focus=None):
        moves = solve3.simplify(moves.split() if isinstance(moves, str) else list(moves))
        if not moves: return
        self.cols = cfop.turned(self.cols, moves)
        # (a 3x3's wide turn is the face and its middle; the reduced 4x4's middle is both inner layers: 3Rw)
        moves = ["3" + m if "w" in m else m for m in moves]
        self.y.cols = turned(self.y.cols, moves)
        st.add(caption, moves, focus)

    def parity(self, st, caption, alg):
        moves = alg.split()
        self.y.cols = turned(self.y.cols, moves)
        c = to3(self.y.cols); self.cols = [c.at[s][2] for s in cfop.SLOTS]
        st.add(caption, moves, None)

    def last4(self, key, table, proj):
        st = self.stage(key)
        if proj(self.cols) not in table:
            if key == "oll":
                top = self.centre("U"); uf = cfop.SLOT[((0, 2, 2), (0, 1, 0))]
                for u in ("", "U", "U2", "U'"):
                    if cfop.turned(self.cols, u)[uf] != top: break
                if u: self.do(st, "Turn the top: a flipped edge in front", u)
                self.parity(st, "Parity: one edge flipped (only on a 4×4): the flip fix", solve4.OLL_PARITY)
            else:
                self.parity(st, "Parity: two edges swapped (only on a 4×4): the swap fix", solve4.PLL_PARITY)
        segs = table.get(proj(self.cols))
        if segs is None: raise RuntimeError("yau: %s case missing" % key)
        for name, alg in segs:
            if name == "AUF": self.do(st, "Line the top up", alg)
            else: self.do(st, "%s: this case's algorithm" % name, alg)

    def run(self):
        st = self.stage("over"); self.do(st, "Turn it over: white underneath", "x2")
        self.f2l()
        self.last4("oll", CT.OLL, self.p_oll)
        self.last4("pll", CT.PLL, self.p_pll)


def solve(cube): return Yau(cube).run()
scramble = solve4.scramble


if __name__ == "__main__":
    import sys, time
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 100
    rng = random.Random(1); tot = 0; t0 = time.time(); longest = 0; per = {}; par = [0, 0]
    for i in range(n):
        c = Cube(4); c.apply(" ".join(scramble(rng)))
        stages = solve(c)
        for s in stages: per[s.key[:5]] = per.get(s.key[:5], 0) + len(s.moves())
        caps = [cap for s in stages for cap, _, _ in s.parts]
        par[0] += any("edge flipped" in x for x in caps); par[1] += any("edges swapped" in x for x in caps)
        k = sum(len(s.moves()) for s in stages); tot += k; longest = max(longest, k)
        if i == 0:
            for s in stages:
                print("== %s (%d moves)" % (s.title, len(s.moves())))
                for cap, ms, _ in s.parts[:3]: print("   %-50s %s" % (cap[:50], " ".join(ms)))
    print("per step:", ", ".join("%s %.0f" % (k, v / n) for k, v in per.items()))
    print("%d solves ok, average %.0f moves (longest %d), %.0f ms each; flip parity %d, swap parity %d" % (
        n, tot / n, longest, (time.time() - t0) * 1000 / n, par[0], par[1]))
