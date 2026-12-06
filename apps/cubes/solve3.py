"""The 3x3's beginner (layer-by-layer) method, solved the way a person learning it would: hold the cube,
turn the whole cube to bring the piece you're working on to the front, line it up with the top, and run
the step's algorithm. Every turn it makes is a real move, so the app can show each one.

solve(cube) -> a lesson: [Stage], each with parts (a caption and its moves). Cheap enough for the
board (no searching: the cross uses a small table made on the Mac, tools/make_cross_table.py).

Held: white on top for the first two stages, then turned over (yellow on top) for the rest.
"""
import random
from puzzle import Cube, FACE_NORMAL, NORMAL_FACE, simplify

NAMES = {"U": "white", "D": "yellow", "F": "green", "B": "blue", "R": "red", "L": "orange"}

# a white edge's place, relative to its slot held at the front-top: (piece, white sticker's normal)
# -> the turns that put it in, leaving the other top edges alone (tools/make_cross_table.py)
CROSS = {
    ((0, 2, 2), (0, 1, 0)): "",
    ((-2, 0, 2), (-1, 0, 0)): "F",
    ((0, -2, 2), (0, -1, 0)): "F2",
    ((2, 0, 2), (1, 0, 0)): "F'",
    ((-2, -2, 0), (0, -1, 0)): "D F2",
    ((0, -2, -2), (0, -1, 0)): "D2 F2",
    ((2, -2, 0), (0, -1, 0)): "D' F2",
    ((-2, -2, 0), (-1, 0, 0)): "L' F L",
    ((-2, 0, -2), (-1, 0, 0)): "U2 B' U2",
    ((-2, 0, -2), (0, 0, -1)): "U L U'",
    ((-2, 0, 2), (0, 0, 1)): "U L' U'",
    ((2, -2, 0), (1, 0, 0)): "R F' R'",
    ((2, 0, -2), (0, 0, -1)): "U' R' U",
    ((2, 0, -2), (1, 0, 0)): "U2 B U2",
    ((2, 0, 2), (0, 0, 1)): "U' R U",
    ((0, -2, -2), (0, 0, -1)): "L D L' F",
    ((0, -2, 2), (0, 0, 1)): "F' U' R U",
    ((0, 2, 2), (0, 0, 1)): "F U' R U",
}

SEXY_DOWN = "R' D' R D"                     # the corner trigger (white corners, and the last stage)
RIGHT_EDGE = "U R U' R' U' F' U F"
LEFT_EDGE = "U' L' U L U F U' F'"
YELLOW_CROSS = "F R U R' U' F'"
SUNE = "R U R' U R U2 R' U"
CORNER_CYCLE = "U R U' L' U R' U' L"

STAGES = [
    ("cross", "White cross",
     "Hold white on top. Bring each white edge up beside the white centre, its other colour matching "
     "the centre below it."),
    ("corners", "White corners",
     "Turn the bottom until a white corner sits under its slot, then repeat R' D' R D until it pops "
     "into place, white on top."),
    ("middle", "Middle layer",
     "Turn the cube over: yellow on top. Find a top edge with no yellow, line its front colour up with "
     "its centre, then drop it down to the side its top colour matches."),
    ("ycross", "Yellow cross",
     "Make a yellow cross on top: from a dot, an L (held top-left) or a line (held level), F R U R' U' F' "
     "moves it on a shape at a time."),
    ("yedges", "Yellow edges",
     "Turn the top so two edges match their centres, hold them at the back and right, and swap the "
     "other two."),
    ("ycorners", "Place corners",
     "Find a yellow corner already in its right place (twisted is fine), hold it front-right, and cycle "
     "the other three."),
    ("twist", "Twist corners",
     "Repeat R' D' R D until the front-right corner shows yellow on top, then turn the TOP to bring the "
     "next one there. The cube looks broken halfway: trust it."),
]
STAGE_INFO = {k: (t, b) for k, t, b in STAGES}


class Stage:
    def __init__(self, key):
        self.key = key
        self.title, self.body = STAGE_INFO.get(key, (key, ""))
        self.parts = []                     # [(caption, [move names], focus: the piece's colours, or None)]

    def add(self, caption, moves, focus=None):
        moves = moves.split() if isinstance(moves, str) else list(moves)
        if moves: self.parts.append((caption, moves, focus))

    def moves(self): return [m for _, ms, _ in self.parts for m in ms]


class Solver:
    def __init__(self, cube):
        self.c = cube.copy()
        self.k = self.c.k2                   # (the outer layer, doubled: 2 on a 3x3, 1 on a 2x2)
        self.stages = []
        self.focus = None                   # (the piece being worked on: its colours, for the app to pick out)

    TEXTS = {}                               # (a puzzle's own wording for a stage: key -> (title, body))

    def stage(self, key):
        s = Stage(key)
        if key in self.TEXTS: s.title, s.body = self.TEXTS[key]
        self.stages.append(s); return s

    def do(self, stage, caption, moves, focus=None):
        moves = moves.split() if isinstance(moves, str) else list(moves)
        moves = simplify(moves)
        for m in moves: self.c.apply(m)
        stage.add(caption, moves, focus or self.focus)

    # -- finding pieces

    def find(self, *colours):
        """The piece with exactly these colours: (position, {colour: normal})."""
        want = sorted(colours)
        for p, sts in self.c.pieces().items():
            if sorted(f for _, f in sts) == want:
                return p, {f: nv for nv, f in sts}
        raise ValueError(colours)

    def face_of(self, colour):
        """Which face (letter, as held now) has this colour's centre."""
        for f in "UDFBRL":
            if self.c.centre(f) == colour: return f

    def turn_to_front(self, stage, colour, caption=None):
        """y turns (the whole cube) bringing the centre of this colour to the front."""
        f = self.face_of(colour)
        m = {"F": "", "R": "y", "B": "y2", "L": "y'"}[f]
        if m: self.do(stage, caption or "Turn the cube: %s in front" % NAMES[colour], m)

    def front_slot_to(self, stage, pos, caption):
        """y turns bringing a side position (x, z) to the front-right (or front, for an edge's z>0)."""
        x, z = (pos[0] > 0) - (pos[0] < 0), (pos[2] > 0) - (pos[2] < 0)
        if x != 0 and z != 0:                      # a corner column: to front-right (x>0, z>0)
            m = {(1, 1): "", (1, -1): "y", (-1, -1): "y2", (-1, 1): "y'"}[(x, z)]
        else:                                      # an edge column: to the front
            m = {(0, 1): "", (1, 0): "y", (0, -1): "y2", (-1, 0): "y'"}[(x, z)]
        if m: self.do(stage, caption, m)

    # -- the stages

    def cross(self):
        st = self.stage("cross")
        done = set()
        while len(done) < 4:
            # the white edge whose case is shortest next (greedy: what a person does, roughly)
            best = None
            for col in "FRBL":
                if col in done: continue
                p, nv = self.find("U", col)
                f = self.face_of(col)
                q = {"F": 0, "R": 1, "B": 2, "L": 3}[f]
                rp, rn = p, nv["U"]
                for _ in range(q):                 # as it would be after turning col's centre to the front
                    from puzzle import rot90
                    rp, rn = rot90(rp, 1, -1), rot90(rn, 1, -1)
                alg = CROSS.get((rp, rn))
                cost = len(alg.split()) if alg is not None else 9
                if best is None or cost < best[0]: best = (cost, col, p)
            _, col, p = best
            self.focus = ("U", col)
            pos, nv = self.find("U", col)
            if pos[1] == 2 and self.face_of(col) != NORMAL_FACE[(0, 0, 1) if pos[2] > 0 else ((0, 0, -1) if pos[2] < 0 else ((1, 0, 0) if pos[0] > 0 else (-1, 0, 0)))]:
                # in another top slot: lift it out from that side first
                self.front_slot_to(st, pos, "Turn the cube: the stray white edge in front")
                self.do(st, "Lift the %s edge out of the top" % (NAMES[col]), "F2")
            self.turn_to_front(st, col, "Turn the cube: %s centre in front" % NAMES[col])
            pos, nv = self.find("U", col)
            alg = CROSS[(pos, nv["U"])]
            self.do(st, "Bring the white-%s edge up beside its centre" % NAMES[col], alg)
            done.add(col)
        self.check(lambda: self.cross_ok(), "cross")

    def _cross_ok(self):
        for f in "FRBL":
            col = self.c.centre(f); nv = FACE_NORMAL[f]
            p = (nv[0] * 2, 2, nv[2] * 2)
            if self.c.colour_at(p, (0, 1, 0)) != "U" or self.c.colour_at(p, nv) != col: return False
        return True

    def corner_ok(self, a, b):
        """The white corner a-b is in its slot (top, between a's and b's centres), white up."""
        p, nv = self.find("U", a, b)
        fa, fb = FACE_NORMAL[self.face_of(a)], FACE_NORMAL[self.face_of(b)]
        return nv["U"] == (0, 1, 0) and nv[a] == fa and nv[b] == fb

    def corners(self, st=None):
        st = st or self.stage("corners")
        pairs = [("F", "R"), ("R", "B"), ("B", "L"), ("L", "F")]
        for _ in range(8):
            todo = [pr for pr in pairs if not self.corner_ok(*pr)]
            if not todo: break
            # one already in the bottom first (easier), else one stuck in the top
            def where(pr): return self.find("U", *pr)[0]
            todo.sort(key=lambda pr: where(pr)[1])
            a, b = todo[0]
            self.focus = ("U", a, b)
            p = where((a, b))
            if p[1] > 0:                                   # stuck in the top: pop it down
                self.front_slot_to(st, p, "Turn the cube: the stuck corner front-right")
                self.do(st, "Pop it down into the bottom layer", SEXY_DOWN)
                p = where((a, b))
            # hold its slot front-right: a and b's centres at F and R (either order: whichever is the slot)
            fa, fb = self.face_of(a), self.face_of(b)
            slot = tuple(FACE_NORMAL[fa][i] * self.k + FACE_NORMAL[fb][i] * self.k for i in range(3))
            self.front_slot_to(st, (slot[0], 0, slot[2]), "Turn the cube: the %s-%s slot front-right" % (NAMES[a], NAMES[b]))
            p = where((a, b))
            # turn the bottom until the corner is under the slot (front-right-down)
            for d in ("", "D", "D2", "D'"):
                t = self.c.copy()
                if d: t.apply(d)
                if t.pieces() and self._piece_at(t, (self.k, -self.k, self.k), ("U", a, b)):
                    if d: self.do(st, "Turn the bottom: the corner under its slot", d)
                    break
            n = 0
            while not self.corner_ok(a, b) and n < 6:
                self.do(st, "R' D' R D  (%d)" % (n + 1), SEXY_DOWN); n += 1
        self.check(lambda: self.cross_ok() and all(self.corner_ok(*pr) for pr in pairs), self.stages[-1].key)

    @staticmethod
    def _piece_at(cube, pos, colours):
        return sorted(f for (_, f) in cube.pieces().get(pos, [])) == sorted(colours)

    def middle_ok(self):
        """Every middle edge in place (held yellow up)."""
        for f, g in (("F", "R"), ("R", "B"), ("B", "L"), ("L", "F")):
            nf, ng = FACE_NORMAL[f], FACE_NORMAL[g]
            p = (2 * (nf[0] + ng[0]), 0, 2 * (nf[2] + ng[2]))
            if self.c.colour_at(p, nf) != self.c.centre(f) or self.c.colour_at(p, ng) != self.c.centre(g): return False
        return True

    def bottom_ok(self):
        """The white face (now underneath) and its ring."""
        for p, nv, f in self.c.stickers:
            if p[1] == -2 and f != self.c.colour_at((nv[0] * 2, nv[1] * 2, nv[2] * 2), nv): return False
        return True

    def middle(self):
        st = self.stage("middle")
        self.focus = None
        self.do(st, "Turn the cube over: yellow on top", "x2")
        for _ in range(12):
            if self.middle_ok(): break
            # a top edge with no yellow
            cand = []
            for p, sts in self.c.pieces().items():
                cols = [f for _, f in sts]
                if p[1] == 2 and len(sts) == 2 and "D" not in cols: cand.append((p, dict((f, nv) for nv, f in sts)))
            if not cand:
                # all four top edges have yellow: a middle edge is in wrong; pop one out with the right-hand algorithm
                for f, g in (("F", "R"), ("R", "B"), ("B", "L"), ("L", "F")):
                    nf, ng = FACE_NORMAL[f], FACE_NORMAL[g]
                    p = (2 * (nf[0] + ng[0]), 0, 2 * (nf[2] + ng[2]))
                    if self.c.colour_at(p, nf) != self.c.centre(f) or self.c.colour_at(p, ng) != self.c.centre(g):
                        self.focus = (self.c.colour_at(p, nf), self.c.colour_at(p, ng))
                        self.front_slot_to(st, p, "Turn the cube: the wrong middle edge front-right")
                        self.do(st, "Pop it out: the right-hand algorithm", RIGHT_EDGE)
                        break
                continue
            p, cols = cand[0]
            side = [f for f, nv in cols.items() if nv[1] == 0][0]       # its colour on the side
            top = [f for f, nv in cols.items() if nv[1] == 1][0]
            self.focus = (side, top)
            self.turn_to_front(st, side, "Turn the cube: %s centre in front" % NAMES[side])
            p, cols = self.find(side, top)
            for u in ("", "U", "U2", "U'"):
                t = self.c.copy()
                if u: t.apply(u)
                if self._piece_at(t, (0, 2, 2), (side, top)): break
            if u: self.do(st, "Turn the top: %s on %s" % (NAMES[side], NAMES[side]), u)
            if self.c.centre("R") == top:
                self.do(st, "It goes right: the right-hand algorithm", RIGHT_EDGE)
            else:
                self.do(st, "It goes left: the left-hand algorithm", LEFT_EDGE)
        self.check(lambda: self.middle_ok() and self.bottom_ok(), "middle")

    def top_yellow_edges(self):
        return {f for f in "FRBL" if self.c.colour_at((FACE_NORMAL[f][0] * 2, 2, FACE_NORMAL[f][2] * 2), (0, 1, 0)) == "D"}

    def ycross(self):
        self.focus = None
        st = self.stage("ycross")
        for _ in range(5):
            y = self.top_yellow_edges()
            if len(y) == 4: break
            if len(y) % 2:                                   # (only a 4x4: one edge flipped)
                self.oll_parity(st); continue
            if len(y) == 2:
                if y in ({"F", "B"}, {"L", "R"}):                # a line: hold it level (left-right)
                    if y == {"F", "B"}: self.do(st, "A line: turn the top to hold it level", "U")
                    self.do(st, "Line: F R U R' U' F'", YELLOW_CROSS)
                else:                                          # an L: hold it at the back and left
                    for u in ("", "U", "U2", "U'"):
                        t = self.c.copy()
                        if u: t.apply(u)
                        if {f for f in "FRBL" if t.colour_at((FACE_NORMAL[f][0] * 2, 2, FACE_NORMAL[f][2] * 2), (0, 1, 0)) == "D"} == {"B", "L"}: break
                    if u: self.do(st, "An L: turn the top so it points back and left", u)
                    self.do(st, "L shape: F R U R' U' F'", YELLOW_CROSS)
            else:
                self.do(st, "A dot: F R U R' U' F'", YELLOW_CROSS)
        self.check(lambda: len(self.top_yellow_edges()) == 4 and self.middle_ok() and self.bottom_ok(), "ycross")

    def edges_matching(self, cube=None):
        c = cube or self.c
        return {f for f in "FRBL" if c.colour_at((FACE_NORMAL[f][0] * 2, 2, FACE_NORMAL[f][2] * 2), FACE_NORMAL[f]) == c.centre(f)}

    def oll_parity(self, st): raise RuntimeError("solve3: an odd yellow cross (a 3x3 can't have one)")
    def top_parity_ok(self): return True
    def pll_parity(self, st): raise RuntimeError("solve3: parity")

    def yedges(self):
        st = self.stage("yedges")
        if not self.top_parity_ok(): self.pll_parity(st)
        for _ in range(4):
            # the top's best alignment
            best = max(("", "U", "U2", "U'"), key=lambda u: len(self.edges_matching(self.c.copy().apply(u) if u else self.c)))
            m = self.edges_matching(self.c.copy().apply(best) if best else self.c)
            if best: self.do(st, "Turn the top: %d edges match" % len(m), best)
            if len(m) == 4: break
            # two adjacent: back and right; else (two opposite) anywhere, and again
            hold = None
            for y in ("", "y", "y2", "y'"):
                t = self.c.copy()
                if y: t.apply(y)
                if self.edges_matching(t) == {"B", "R"}: hold = y; break
            if hold is not None:
                if hold: self.do(st, "Turn the cube: matched edges back and right", hold)
                self.do(st, "Swap the front and left edges", SUNE)
            else:
                self.do(st, "Opposite pair: once, from anywhere", SUNE)
        self.check(lambda: len(self.edges_matching()) == 4 and self.middle_ok() and self.bottom_ok(), "yedges")

    def cross_ok(self):
        return self._cross_ok()

    def corner_placed(self, cube, pos):
        """The top corner at pos is the one that belongs there (any twist)."""
        x, z = pos
        nx, nz = (1 if x > 0 else -1, 0, 0), (0, 0, 1 if z > 0 else -1)
        want = sorted(["D", cube.centre(NORMAL_FACE[nx]), cube.centre(NORMAL_FACE[nz])])
        return sorted(f for _, f in cube.pieces()[(x, self.k, z)]) == want

    adjust_top = False

    def corners_even(self, cube, corners):
        """The top corners' order is even (a 3-cycle away, or two at most): each corner's home, followed round."""
        home = {}
        for p in corners:
            cols = sorted(f for _, f in cube.pieces()[(p[0], self.k, p[1])])
            for q in corners:
                nx, nz = (1 if q[0] > 0 else -1, 0, 0), (0, 0, 1 if q[1] > 0 else -1)
                if cols == sorted(["D", cube.centre(NORMAL_FACE[nx]), cube.centre(NORMAL_FACE[nz])]): home[p] = q
        if len(home) != 4: return False
        seen, swaps = set(), 0
        for p in corners:
            n = 0
            while p not in seen: seen.add(p); p = home[p]; n += 1
            if n: swaps += n - 1
        return swaps % 2 == 0

    def top_edges_ok(self):
        return len(self.edges_matching()) == 4

    def ycorners(self, flip=False):
        st = self.stage("ycorners")
        if flip:
            self.focus = None
            self.do(st, "Turn the cube over: yellow on top", "x2")
        k = self.k
        corners = [(k, k), (k, -k), (-k, -k), (-k, k)]
        if self.adjust_top:
            # (a 2x2: no edges to keep the corners in an even order, so turn the top until they are,
            # with as many in place as can be)
            best = None
            for u in ("", "U", "U'", "U2"):
                t = self.c.copy()
                if u: t.apply(u)
                if not self.corners_even(t, corners): continue
                n = sum(self.corner_placed(t, p) for p in corners)
                if best is None or n > best[0]: best = (n, u)
            if best[1]: self.do(st, "Turn the top: as many corners home as can be", best[1])
        for _ in range(5):
            placed = [p for p in corners if self.corner_placed(self.c, p)]
            if len(placed) == 4: break
            if placed:
                self.front_slot_to(st, (placed[0][0], 0, placed[0][1]), "Turn the cube: the right corner front-right")
                self.do(st, "Cycle the other three", CORNER_CYCLE)
            else:
                self.do(st, "None placed yet: cycle once from anywhere", CORNER_CYCLE)
        self.check(lambda: all(self.corner_placed(self.c, p) for p in corners) and self.top_edges_ok(), "ycorners")

    def twist(self):
        st = self.stage("twist")
        k = self.k
        def twisted(cube): return cube.colour_at((k, k, k), (0, 1, 0)) != "D"
        for i in range(4):
            # the nearest twisted corner to the front-right, turning only the top
            for u in ("", "U", "U'", "U2"):
                t = self.c.copy()
                if u: t.apply(u)
                if twisted(t): break
            else:
                break
            if u: self.do(st, "Turn the TOP (not the cube): a twisted corner front-right", u)
            n = 0
            while twisted(self.c) and n < 6:
                self.do(st, "R' D' R D  (%d)" % (n + 1), SEXY_DOWN); n += 1
        for u in ("", "U", "U2", "U'"):
            t = self.c.copy()
            if u: t.apply(u)
            if t.solved(): break
        if u: self.do(st, "Turn the top: solved!", u)
        self.check(self.c.solved, "twist")

    def check(self, ok, name):
        if not ok(): raise RuntimeError("solve3: stage %s didn't finish" % name)

    def run(self):
        self.cross(); self.corners(); self.middle(); self.ycross(); self.yedges(); self.ycorners(); self.twist()
        return self.stages


def scramble(rng=random, n=22):
    """A random-move scramble (no face twice running, no X Y X on opposite faces)."""
    out = []
    opposite = {"U": "D", "D": "U", "F": "B", "B": "F", "R": "L", "L": "R"}
    while len(out) < n:
        f = rng.choice("UDFBRL")
        if out and out[-1][0] == f: continue
        if len(out) >= 2 and out[-1][0] == opposite[f] and out[-2][0] == f: continue
        out.append(f + rng.choice(("", "'", "2")))
    return out


def solve(cube):
    return Solver(cube).run()


if __name__ == "__main__":
    import sys, time
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 200
    rng = random.Random(1)
    tot, t0, longest = 0, time.time(), 0
    for i in range(n):
        c = Cube(3); scr = scramble(rng); c.apply(" ".join(scr))
        stages = solve(c)
        k = sum(len(s.moves()) for s in stages)
        tot += k; longest = max(longest, k)
        if i == 0:
            print("scramble:", " ".join(scr))
            for s in stages:
                print("== %s" % s.title)
                for cap, ms, _ in s.parts: print("   %-50s %s" % (cap, " ".join(ms)))
    print("%d solves ok, average %.0f moves (longest %d), %.1f ms each" % (n, tot / n, longest, (time.time() - t0) * 1000 / n))
