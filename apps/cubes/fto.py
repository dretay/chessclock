"""The Face Turning Octahedron: an octahedron, each of its eight faces turning a third of a turn.

Like the Megaminx, worked out on the Mac (tools/make_fto.py -> fto_data.py): its 72 stickers, where
each turn takes them, the pieces' shapes, and its method's steps as tables. Its three triangles of a
colour look the same, so the puzzle here is which sticker is where (not just colours): a step's piece
is then a particular one, for the highlight.

Faces (named as if U were on top; it's drawn with a corner up, so U faces the upper front): F, BR, BL
share U's edges; R, L, B are opposite BL, BR, F; D is opposite U. A turn: a face's name, clockwise looking at it, a third of a
turn; ' the other way. x2 turns the whole puzzle over.

The method, a piece at a time: white on top (corners, edges, triangles, the rest of the top layer);
turn it over; the middle (edges, triangles); the last layer (corners, edges, triangles). Triangles go
three at a time, with commutators: A B A' B'.
"""
import math, random
import solve3
import fto_data as D

NAME = "Face Turning Octahedron"
FACE_WORDS = {"U": "upper front", "F": "lower front", "BR": "upper right", "BL": "upper left", "R": "lower right",
              "L": "lower left", "B": "lower back", "D": "upper back"}
NSLOT = len(D.SOLVED)
# (drawn with a corner up, the way it's usually held: tilted back about x, white's face to the upper front)
_A = -math.atan(2 ** 0.5)
TILT = ((1.0, 0.0, 0.0), (0.0, math.cos(_A), math.sin(_A)), (0.0, -math.sin(_A), math.cos(_A)))
def tilt(p): return tuple(sum(TILT[i][j] * p[j] for j in range(3)) for i in range(3))
NORMALS = {f: tilt(n) for f, n in D.NORMALS.items()}
SLOTS_OF_PIECE = {}
for _k, _i in enumerate(D.SLOT_PIECE): SLOTS_OF_PIECE.setdefault(_i, []).append(_k)
FACE_SLOTS = {}                        # (the slots of each face, from where its colour is when solved)
for _k, _c in enumerate(D.SOLVED): FACE_SLOTS.setdefault(_c, []).append(_k)


def invert(m): return m if m == "x2" else (m[:-1] if m.endswith("'") else m + "'")
def is_rotation(m): return m == "x2"


def simplify(moves):
    out = []
    for m in moves:
        if out and m != "x2" and out[-1].rstrip("'") == m.rstrip("'"):
            t = ((-1 if out[-1].endswith("'") else 1) + (-1 if m.endswith("'") else 1)) % 3
            b = m.rstrip("'"); out.pop()
            if t: out.append(b if t == 1 else b + "'")
        elif out and m == "x2" and out[-1] == "x2": out.pop()
        else: out.append(m)
    return out


class Move:
    def __init__(self, name):
        self.name = name; self.face = name.rstrip("'")
        self.q = -1 if name.endswith("'") else 1
        self.perm = D.PERMS[name]


class FTO:
    kind = "fto"

    def __init__(self, ids=None):
        self.ids = list(ids) if ids is not None else list(range(NSLOT))   # (the sticker at each slot: its home)

    def copy(self): return FTO(self.ids)
    def move(self, name): return Move(name)

    def apply(self, mv):
        if isinstance(mv, str):
            for m in mv.split(): self.apply(Move(m))
            return self
        c = self.ids
        self.ids = [c[i] for i in mv.perm]
        return self

    def colours(self): return [D.SOLVED[h] for h in self.ids]

    def solved(self):
        cols = self.colours()
        return all(len({cols[k] for k in ks}) == 1 for ks in FACE_SLOTS.values())

    def turn_spec(self, mv):
        if mv.name == "x2": return (1.0, 0.0, 0.0), -9.0, 9.0, math.pi
        return NORMALS[mv.face], D.CUT, 9.0, -mv.q * 2 * math.pi / 3

    def home_moves(self):
        for seq in ([], ["x2"]):
            t = self.copy()
            for m in seq: t.apply(m)
            if t.colours() == D.SOLVED: return seq
        return []

    def piece_of(self, focus):
        """focus: a sticker's home slot; its piece, as drawn."""
        return None if focus is None else D.SLOT_PIECE[focus]


def describe(m):
    if m == "x2": return "whole puzzle: turn it over"
    return "%s face, %s" % (FACE_WORDS[m.rstrip("'")], "anticlockwise" if m.endswith("'") else "clockwise")


def geometry():
    out, index = [], {}
    for i, (c, faces) in enumerate(D.GEOMETRY):
        out.append((tilt(c), [([tilt(p) for p in pts], D.COLOURS[col] if kd == 1 else (22, 22, 26), kd) for pts, kd, col in faces]))
        index[i] = i
    return out, index


# ---------------------------------------------------------------------- the method

STAGES = {
    "corners": ("White corners", "White at the upper front. First its three corners: each has four colours, and "
                "goes where they all match."),
    "edges": ("White edges", "Then the three white edges, between the corners."),
    "whites": ("White triangles", "The three white triangles in the middle of the white face. Triangles of "
               "a colour are all alike: any one will do."),
    "sides": ("The top layer", "Finish the top layer: the triangles round it, just under the white. Pieces "
              "are moved three at a time now, with commutators (A B A' B'), so nothing done comes undone."),
    "over": ("Turn it over", "White goes round to the back: the rest is built from it."),
    "midedges": ("Middle edges", "The six edges round the middle."),
    "midtris": ("Middle triangles", "Then the middle's triangles."),
    "llcorners": ("Last corners", "The last layer: its three corners first, with a commutator each."),
    "lledges": ("Last edges", "Its edges: these go round three at a time, so the last falls into place."),
    "lltris": ("Last triangles", "And the last triangles, three at a time. Then it's done."),
}


class Solver:
    def __init__(self, p):
        self.c = p.copy(); self.stages = []

    def stage(self, key):
        s = solve3.Stage.__new__(solve3.Stage)
        s.key = key; s.title, s.body = STAGES[key]; s.parts = []
        self.stages.append(s); return s

    def do(self, st, caption, moves, focus=None):
        moves = simplify(moves.split() if isinstance(moves, str) else list(moves))
        for m in moves: self.c.apply(m)
        if moves: st.add(caption, moves, focus)

    def candidates(self, target, solved_slots):
        """Each piece with these colours not in a solved place: (its state, a sticker's home)."""
        where = [0] * NSLOT
        for k, h in enumerate(self.c.ids): where[h] = k
        out = []
        for i, hs in SLOTS_OF_PIECE.items():
            cols = [D.SOLVED[h] for h in hs]
            if sorted(cols) != sorted(target): continue
            now = [where[h] for h in hs]
            if set(now) & solved_slots: continue
            out.append(("".join("%02d" % now[cols.index(c)] for c in target), hs[0]))
        return out

    def run(self):
        st, solved_slots, frame = None, set(), "A"
        for fr, key, target, table in D.STEPS:
            if fr == "B" and frame == "A":
                s = self.stage("over"); self.do(s, "Turn it over: white to the back", "x2"); frame = "B"
                xp = D.PERMS["x2"]; back = {v: k for k, v in enumerate(xp)}
                solved_slots = {back[k] for k in solved_slots}
            if st is None or st.key != key: st = self.stage(key)
            best = None
            for state, focus in self.candidates(target, solved_slots):
                alg = table.get(state)
                if alg is not None and (best is None or len(alg.split()) < len(best[0].split())): best = (alg, focus)
            if best is None: raise RuntimeError("fto: no way for %s" % (target,))
            alg, focus = best
            goal = min(table, key=lambda s: len(table[s].split()) if table[s] == "" else 999)
            words = "-".join(D.WORDS[c] for c in target)
            what = {4: "corner", 2: "edge", 1: "triangle"}[len(target)]
            if alg: self.do(st, ("The %s %s" if len(target) > 1 else "A %s %s") % (words, what), alg, focus)
            solved_slots |= {int(goal[i:i + 2]) for i in range(0, len(goal), 2)}
        for s in self.stages:
            if not s.parts: s.add("Right already", [], None)
        if not self.c.solved(): raise RuntimeError("fto: not solved")
        return self.stages


def scramble(rng=random, n=30):
    out = []
    faces = list(D.NORMALS)
    while len(out) < n:
        f = rng.choice(faces)
        if out and out[-1].rstrip("'") == f: continue
        out.append(f + rng.choice(("", "'")))
    return out


def solve(p): return Solver(p).run()
def new_puzzle(): return FTO()


if __name__ == "__main__":
    import sys, time
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 100
    rng = random.Random(1); tot = 0; t0 = time.time(); longest = 0
    for i in range(n):
        p = FTO(); p.apply(" ".join(scramble(rng)))
        stages = solve(p)
        k = sum(len(s.moves()) for s in stages); tot += k; longest = max(longest, k)
        if i == 0:
            for s in stages:
                print("== %s (%d moves, %d parts)" % (s.title, len(s.moves()), len(s.parts)))
                for cap, ms, _ in s.parts[:2]: print("   %-40s %s" % (cap[:40], " ".join(ms)))
    print("%d solves ok, average %.0f moves (longest %d), %.1f ms each" % (n, tot / n, longest, (time.time() - t0) * 1000 / n))
