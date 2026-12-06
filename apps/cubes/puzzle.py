"""Twisty puzzles as geometry: a puzzle is a solid whose surface is cut into stickers by planes, and a
move turns everything on one side of a cut about that cut's axis. The cubes (2x2, 3x3, 4x4) are built
here; the Pyraminx and Skewb fit the same model (a different solid, different cut planes).

The state is a list of stickers. Each sticker knows its piece's centre and its own direction (unit
normal), both in the puzzle's frame, and its colour. A move rotates the stickers of the pieces it turns;
it never changes colours. The renderer (fx/cubefx.c, or render_py below for previews) draws pieces from
the same list, so one model serves animation, solving and drawing.

Cube coordinates: x right, y up, z towards the viewer (F). Piece centres for an n-cube are in
-(n-1)/2 .. (n-1)/2, doubled here (integers: 2*coord) so they compare exactly after rotations.
"""
import math

# the face colours (standard Western scheme: white opposite yellow, green front, red right)
COLOURS = {"U": (245, 245, 240), "D": (255, 210, 0), "F": (0, 155, 72), "B": (0, 70, 173),
           "R": (205, 22, 48), "L": (255, 88, 0)}
FACE_NORMAL = {"U": (0, 1, 0), "D": (0, -1, 0), "F": (0, 0, 1), "B": (0, 0, -1), "R": (1, 0, 0), "L": (-1, 0, 0)}
NORMAL_FACE = {v: k for k, v in FACE_NORMAL.items()}
# face letter -> (axis, side): R is the +x layer, turned clockwise looking at it (a negative turn about +x)
OPPOSITE = {"U": "D", "D": "U", "F": "B", "B": "F", "R": "L", "L": "R"}
FACE_AXIS = {"R": (0, 1), "L": (0, -1), "U": (1, 1), "D": (1, -1), "F": (2, 1), "B": (2, -1)}


def rot90(v, axis, q):
    """v (an int triple) turned q quarter turns (positive: anticlockwise looking down the +axis)."""
    x, y, z = v
    for _ in range(q % 4):
        if axis == 0: y, z = -z, y
        elif axis == 1: z, x = -x, z
        else: x, y = -y, x
    return (x, y, z)


def rot(v, axis, a):
    """v turned by a radians about an axis (0, 1, 2), positive anticlockwise looking down +axis."""
    x, y, z = v; c, s = math.cos(a), math.sin(a)
    if axis == 0: return (x, y * c - z * s, y * s + z * c)
    if axis == 1: return (x * c + z * s, y, -x * s + z * c)
    return (x * c - y * s, x * s + y * c, z)


class Move:
    """One turn: an axis, which layers (as doubled coordinates on that axis), how many quarter turns
    (anticlockwise looking down +axis), and its name in standard notation."""
    __slots__ = ("name", "axis", "layers", "q")

    def __init__(self, name, axis, layers, q):
        self.name, self.axis, self.layers, self.q = name, axis, frozenset(layers), q

    def __repr__(self): return self.name


class Cube:
    """An n x n x n cube. Stickers: [piece (doubled ints), normal (ints), face letter it shows]."""
    kind = "cube"

    def __init__(self, n=3):
        self.n = n
        self.k2 = n - 1                               # (the outer layer's doubled coordinate)
        self.ref = None                               # (an even cube's reference corner: see centre())
        self.stickers = []
        r = range(-self.k2, self.k2 + 1, 2)
        for f, nv in FACE_NORMAL.items():
            ax = [i for i in range(3) if nv[i]][0]
            o = [i for i in range(3) if i != ax]
            for a in r:
                for b in r:
                    p = [0, 0, 0]; p[ax] = self.k2 * nv[ax]; p[o[0]] = a; p[o[1]] = b
                    self.stickers.append([tuple(p), nv, f])
        self.index()

    def index(self):
        self.at = {(s[0], s[1]): s for s in self.stickers}

    def copy(self):
        c = Cube.__new__(Cube); c.n, c.k2, c.ref = self.n, self.k2, self.ref
        c.stickers = [list(s) for s in self.stickers]; c.index(); return c

    # -- notation

    def move(self, name):
        """A Move for standard notation: R U' F2; on bigger cubes Rw (the outer two layers), 3Rw (three) and r (the
        inner slice next to R, alone: as 4x4 beginner guides write it); slices M E S; whole-cube
        rotations x y z."""
        base = name.rstrip("'2")
        q = 2 if name.endswith("2") or name.endswith("2'") else (-1 if name.endswith("'") else 1)
        k = self.k2
        if base in ("x", "y", "z"):
            axis = "xyz".index(base)
            return Move(name, axis, range(-k, k + 1, 2), -q)
        if base in ("M", "E", "S"):                    # middle slices follow L, D, F
            axis, side = {"M": (0, -1), "E": (1, -1), "S": (2, 1)}[base]
            mid = [0] if self.n % 2 else [c for c in range(-k + 2, k - 1, 2)]   # (odd cubes: the one middle layer)
            return Move(name, axis, mid, -q * side)
        if base[0].isdigit():                         # 3Rw: the outer three layers (a 3x3's Rw, on a reduced 4x4)
            n = int(base[0]); axis, side = FACE_AXIS[base[1]]
            return Move(name, axis, [side * (k - 2 * i) for i in range(n)], -q * side)
        f = base[0].upper()
        axis, side = FACE_AXIS[f]
        if base.endswith("w"): layers = [side * k] + ([side * (k - 2)] if self.n > 2 else [])     # Rw: two layers
        elif base.islower(): layers = [side * (k - 2)]                                          # r: the inner slice alone
        else: layers = [side * k]
        return Move(name, axis, layers, -q * side)

    def turn_spec(self, mv):
        """(axis, band lo, band hi, angle) for the renderer: the pieces whose centres, along the axis, are
        in the band turn by the angle (radians, anticlockwise about the axis)."""
        axis = [0.0, 0.0, 0.0]; axis[mv.axis] = 1.0
        return axis, min(mv.layers) / 2 - 0.25, max(mv.layers) / 2 + 0.25, mv.q * math.pi / 2

    def moves(self, text):
        return [self.move(m) for m in text.split()] if isinstance(text, str) else list(text)

    # -- turning

    def turning(self, mv, piece):
        return piece[mv.axis] in mv.layers

    def apply(self, mv):
        if isinstance(mv, str):
            for m in self.moves(mv): self.apply(m)
            return self
        for s in self.stickers:
            if s[0][mv.axis] in mv.layers:
                s[0] = rot90(s[0], mv.axis, mv.q); s[1] = rot90(s[1], mv.axis, mv.q)
        self.index()
        return self

    # -- looking at it

    def colour_at(self, piece, normal):
        """The face letter of the sticker on piece (doubled coords) facing normal; None if none."""
        s = self.at.get((piece, normal))
        return s[2] if s else None

    def centre(self, face):
        """The colour (face letter) a face is to be: for an odd cube, its middle sticker's. An even cube
        has no centres: with a reference corner (ref: its colours; the first one a solver places), what
        that corner's stickers say (its three faces, and their opposites); else the face's own letter."""
        nv = FACE_NORMAL[face]
        if self.n % 2 == 0:
            if not self.ref: return face
            ref = sorted(self.ref)
            for pos, sts in self.pieces().items():
                if sorted(f for _, f in sts) == ref:
                    for snv, f in sts:
                        if snv == nv: return f
                        if snv == tuple(-c for c in nv): return OPPOSITE[f]
            return face
        p = tuple(self.k2 * c for c in nv)
        return self.colour_at(p, nv)

    def solved(self):
        faces = {}
        for p, nv, f in self.stickers:
            faces.setdefault(nv, set()).add(f)
        return all(len(v) == 1 for v in faces.values())

    def pieces(self):
        """{piece position: [(normal, face letter), ...]} for every piece on the surface."""
        out = {}
        for p, nv, f in self.stickers: out.setdefault(p, []).append((nv, f))
        return out


def invert(name):
    if name.endswith("2"): return name
    return name[:-1] if name.endswith("'") else name + "'"


def simplify(moves):
    """Merge neighbouring turns of the same face (R R -> R2, R R' -> nothing). Names only, outer turns
    and rotations; keeps the order otherwise."""
    out = []
    def amount(m): return 2 if m.endswith("2") else (3 if m.endswith("'") else 1)
    def base(m): return m.rstrip("'2")
    for m in moves:
        if out and base(out[-1]) == base(m):
            t = (amount(out[-1]) + amount(m)) % 4
            out.pop()
            if t: out.append(base(m) + {1: "", 2: "2", 3: "'"}[t])
        else:
            out.append(m)
    return out


# ---------------------------------------------------------------------- geometry (for the renderer)

def _rounded_square(centre, u, v, half, radius, steps=3):
    """A rounded square's corners: centre, its two in-plane unit directions, half its side."""
    pts = []
    for cx, cy, a0 in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
        for k in range(steps):
            a = math.radians(a0 + 90 * k / (steps - 1))
            px = cx * (half - radius) + radius * math.cos(a)
            py = cy * (half - radius) + radius * math.sin(a)
            pts.append(tuple(centre[i] + u[i] * px + v[i] * py for i in range(3)))
    return pts


def cube_geometry(n, colours=COLOURS):
    """The pieces of a solved n-cube for the renderer: [(centre, [(corners, rgb, kind)])] (kind: 1 a
    sticker, 2 body on the outside, 0 body inside), in
    units of one piece (the cube spans -n/2..n/2), and {frozenset of face letters... (by solved
    position, doubled ints): index}."""
    k2 = n - 1
    out, index = [], {}
    r = range(-k2, k2 + 1, 2)
    for x in r:
        for y in r:
            for z in r:
                p = (x, y, z)
                if max(abs(x), abs(y), abs(z)) != k2: continue
                c = tuple(v / 2 for v in p)
                faces = []
                for f, nv in FACE_NORMAL.items():
                    ax = [i for i in range(3) if nv[i]][0]
                    u = [0, 0, 0]; v = [0, 0, 0]
                    o = [i for i in range(3) if i != ax]
                    u[o[0]] = 1; v[o[1]] = 1
                    fc = tuple(c[i] + nv[i] * 0.5 for i in range(3))
                    h = 0.506 if p[ax] * nv[ax] == k2 else 0.5      # (outside faces overlap a little: no seams showing through)
                    body = [tuple(fc[i] + u[i] * a + v[i] * b for i in range(3)) for a, b in ((h, h), (-h, h), (-h, -h), (h, -h))]
                    faces.append((body, (22, 22, 26), 2 if p[ax] * nv[ax] == k2 else 0))   # (2: the outside)
                    if p[ax] * nv[ax] == k2:                     # on the outside: a sticker
                        sc = tuple(c[i] + nv[i] * 0.506 for i in range(3))
                        faces.append((_rounded_square(sc, u, v, 0.44, 0.11), colours[f], True))
                index[p] = len(out)
                out.append((c, faces))
    return out, index
