"""The Megaminx: a dodecahedron, each of its twelve faces turning a fifth of a turn.

Its corners don't sit on a grid, so it isn't modelled by coordinates like the cubes: tools/
make_megaminx.py works out (on the Mac) where every one of its 132 stickers goes for each turn, the
pieces' shapes for drawing, and its method's steps as tables (megaminx_data.py). Here the puzzle is just
its stickers' colours, and a turn is a lookup.

Faces: U on top; F (front), R, BR, BL, L round it; DR, DL, DBR, DBL, B round the bottom; D underneath.
Turns: a face's name, clockwise looking at it a fifth of a turn; ' the other way; 2 two fifths. y turns
the whole puzzle about U; x2 turns it over.

The method:
1. White star: the five white edges round the white centre.
2. White corners.
3. Turn it over: white underneath.
4. The layers up the sides, lowest first, a piece at a time.
5. The last face: flip its edges up, put its edges in place, its corners in place, then twist them.
"""
import math, random
import solve3
import megaminx_data as D

NAME = "Megaminx"
FACE_WORDS = {"U": "top", "F": "front", "R": "right", "BR": "back-right", "BL": "back-left", "L": "left",
              "DR": "down-right", "DL": "down-left", "DBR": "down-back-right", "DBL": "down-back-left", "B": "back", "D": "bottom"}
AMOUNT = {"": 1, "2": 2, "2'": -2, "'": -1}
NSLOT = len(D.SOLVED)


def split(name):
    b = name.rstrip("'2"); return b, name[len(b):]


def invert(name):
    b, s = split(name)
    return b + {"": "'", "'": "", "2": "2'", "2'": "2"}[s]


def simplify(moves):
    out = []
    for m in moves:
        b, s = split(m)
        if out and split(out[-1])[0] == b:
            mod = 2 if b == "x" else 5
            t = (AMOUNT[split(out[-1])[1]] if b != "x" else 1) + (AMOUNT[s] if b != "x" else 1)
            t %= mod; out.pop()
            if t: out.append(b + ({1: "", 2: "2", 3: "2'", 4: "'"}[t] if b != "x" else "2"))
        else:
            out.append(m)
    return out


def is_rotation(m): return split(m)[0] in ("x", "y")


class Move:
    def __init__(self, name):
        self.name = name; self.face, s = split(name)
        self.q = 2 if self.face == "x" else AMOUNT[s]
        self.perm = D.PERMS[name]


class Megaminx:
    kind = "megaminx"

    def __init__(self, cols=None):
        self.cols = list(cols or D.SOLVED)

    def copy(self): return Megaminx(self.cols)

    def move(self, name): return Move(name)

    def apply(self, mv):
        if isinstance(mv, str):
            for m in mv.split(): self.apply(Move(m))
            return self
        c = self.cols
        self.cols = [c[i] for i in mv.perm]
        return self

    def colours(self): return self.cols

    def solved(self):
        by = {}
        for k, c in enumerate(self.cols): by.setdefault(FACE_OF_SLOT[k], set()).add(c)
        return all(len(v) == 1 for v in by.values())

    def turn_spec(self, mv):
        if mv.face == "x": return (1.0, 0.0, 0.0), -9.0, 9.0, math.pi
        if mv.face == "y": return D.NORMALS["U"], -9.0, 9.0, -mv.q * 2 * math.pi / 5
        return D.NORMALS[mv.face], D.CUT, 9.0, -mv.q * 2 * math.pi / 5

    def home_moves(self):
        best = None
        for a in ("", "x2"):
            for b in ("", "y", "y2", "y2'", "y'"):
                seq = [m for m in (a, b) if m]
                t = self.copy()
                for m in seq: t.apply(m)
                if t.cols == D.SOLVED and (best is None or len(seq) < len(best)): best = seq
        return best or []

    def piece_of(self, focus):
        """A piece (its index in the drawing) by its colours."""
        if not focus: return None
        for i, ks in SLOTS_OF_PIECE.items():
            if sorted(D.SOLVED[k] for k in ks) == sorted(focus): return i
        return None


SLOTS_OF_PIECE = {}
for k, i in enumerate(D.SLOT_PIECE): SLOTS_OF_PIECE.setdefault(i, []).append(k)
FACE_OF_SLOT = []                     # (which face each sticker is on: its solved colour's face)
for k in range(NSLOT): FACE_OF_SLOT.append(D.SOLVED[k])


def describe(m):
    b, s = split(m)
    if b == "x": return "whole puzzle: turn it over"
    if b == "y": return "whole puzzle: turn it " + ("left" if AMOUNT[s] > 0 else "right") + (", two fifths" if "2" in s else "")
    way = "clockwise" if AMOUNT[s] > 0 else "anticlockwise"
    return "%s face, %s%s" % (FACE_WORDS[b], "two fifths " if "2" in s else "", way)


def geometry():
    out, index = [], {}
    for i, (c, faces) in enumerate(D.GEOMETRY):
        fs = []
        for pts, kd, col in faces:
            fs.append((pts, D.COLOURS[col] if kd == 1 else (22, 22, 26), kd))
        out.append((c, fs))
        index[i] = i
    return out, index


# ---------------------------------------------------------------------- the method

STAGES = {
    "star": ("White star", "Hold white on top. Bring the five white edges up round the white centre, each "
             "with its other colour matching the face below it."),
    "corners": ("White corners", "Now the five white corners, between the edges. Turns of faces with "
                "nothing white on them are free; to use one that has, move it out of the way and back."),
    "over": ("Turn it over", "White goes underneath: the rest is built up from it, a layer at a time."),
    "layer": ("Layer %d", "The next ring of pieces up the sides, one at a time. Pieces come up to the "
              "top, where turns are free, then go down into their places."),
    "eo": ("Last face: edges up", "The last face, in four steps. First turn every edge so its top colour "
           "faces up: one algorithm for whichever case it is."),
    "ep": ("Last face: edges", "Put the top edges in their places."),
    "cp": ("Last face: corners", "Put the top corners in their places (twisted, maybe)."),
    "co": ("Last face: twists", "Twist the corners round. Then it's done."),
}


class Solver:
    def __init__(self, p):
        self.c = p.copy(); self.stages = []

    def stage(self, key, n=None):
        s = solve3.Stage.__new__(solve3.Stage)
        title, body = STAGES[key]
        s.key = key if n is None else "%s%d" % (key, n)
        s.title = title % n if n is not None else title
        s.body = body; s.parts = []
        self.stages.append(s); return s

    def do(self, st, caption, moves, focus=None):
        moves = simplify(moves.split() if isinstance(moves, str) else list(moves))
        for m in moves: self.c.apply(m)
        if moves: st.add(caption, moves, focus)

    def where(self, target):
        """The slots the piece with these colours' stickers are on, in the order of its colours."""
        cols = self.c.cols
        for i, ks in SLOTS_OF_PIECE.items():
            here = [cols[k] for k in ks]
            if sorted(here) == sorted(target):
                return tuple(ks[here.index(c)] for c in target)
        raise RuntimeError("megaminx: no piece %s" % (target,))

    def pieces(self):
        st, layer = None, 0
        for frame, key, target, table in D.STEPS:
            if frame == "B" and not getattr(self, "turned", False):
                s = self.stage("over"); self.do(s, "Turn it over: white underneath", "x2"); self.turned = True
            if st is None or st.key != (key if not key.startswith("layer") else "layer%d" % int(key[5:])):
                st = self.stage("layer", int(key[5:])) if key.startswith("layer") else self.stage(key)
            state = "".join("%03d" % s for s in self.where(target))
            alg = table.get(state)
            if alg is None: raise RuntimeError("megaminx: no way for %s" % (target,))
            words = "-".join(D.WORDS[c] for c in target)
            kind = "corner" if len(target) == 3 else "edge"
            if alg: self.do(st, "The %s %s" % (words, kind), alg, target)

    def last(self):
        cols = lambda: self.c.cols
        E, C = D.LL_EDGES, D.LL_CORNERS
        steps = [("eo", D.EO, lambda c: "".join("1" if c[k] == D.TOP else "0" for k in E), "Flip the top edges up: this case's algorithm"),
                 ("ep", D.EP, lambda c: "".join(c[k] for k in E), "Swap the top edges round: this case's algorithm"),
                 ("cp", D.CP, lambda c: "|".join("".join(sorted(c[k] for k in ks)) for ks in C), "Swap the top corners round: this case's algorithm"),
                 ("co", D.CO, lambda c: "".join(c[k] for ks in C for k in ks) if False else "".join(c[k] for k in sorted(k for ks in C for k in ks)), "Twist the top corners: this case's algorithm")]
        for key, table, proj, caption in steps:
            st = self.stage(key)
            alg = table.get(proj(cols()))
            if alg is None: raise RuntimeError("megaminx: last face case missing (%s)" % key)
            if alg: self.do(st, caption, alg)
            else: st.add("Right already", [], None)

    def run(self):
        self.pieces(); self.last()
        if not self.c.solved(): raise RuntimeError("megaminx: not solved")
        return self.stages


def scramble(rng=random, n=45):
    out = []
    faces = list(D.NORMALS)
    while len(out) < n:
        f = rng.choice(faces)
        if out and split(out[-1])[0] == f: continue
        out.append(f + rng.choice(("", "'", "2", "2'")))
    return out


def solve(p): return Solver(p).run()
def new_puzzle(): return Megaminx()


if __name__ == "__main__":
    import sys, time
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 100
    rng = random.Random(1); tot = 0; t0 = time.time(); longest = 0
    for i in range(n):
        p = Megaminx(); scr = scramble(rng); p.apply(" ".join(scr))
        stages = solve(p)
        k = sum(len(s.moves()) for s in stages); tot += k; longest = max(longest, k)
        if i == 0:
            for s in stages:
                print("== %s (%d moves, %d parts)" % (s.title, len(s.moves()), len(s.parts)))
                for cap, ms, _ in s.parts[:2]: print("   %-44s %s" % (cap[:44], " ".join(ms)))
    print("%d solves ok, average %.0f moves (longest %d), %.0f ms each" % (n, tot / n, longest, (time.time() - t0) * 1000 / n))
