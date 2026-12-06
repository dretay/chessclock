"""Building puzzles that are a solid cut by planes parallel to its faces (the Megaminx, the Face Turning
Octahedron): their pieces, stickers, and turns as permutations. Used on the Mac by tools/make_*.py,
which write the result as a data module the board only reads.

A puzzle here: face directions (unit normals; the solid is every point p with p . n <= 1 for each),
and a cut depth c (a face's layer is every point with p . n > c). A piece is the part of the solid
inside some layers and outside the rest: always a convex solid, so the renderer can draw it.
"""
import itertools, math
import numpy as np

EPS = 1e-7


def polytope(planes):
    """Corners and faces of {p : a . p <= b for (a, b) in planes}: (points, [(plane index, [point
    indices in order])]), or None if it has no volume."""
    A = np.array([a for a, b in planes], dtype=float); B = np.array([b for a, b in planes], dtype=float)
    pts = []
    for i, j, k in itertools.combinations(range(len(planes)), 3):
        M = A[[i, j, k]]
        if abs(np.linalg.det(M)) < 1e-9: continue
        p = np.linalg.solve(M, B[[i, j, k]])
        if np.all(A @ p <= B + 1e-7):
            if not any(np.linalg.norm(p - q) < 1e-6 for q in pts): pts.append(p)
    if len(pts) < 4: return None
    P = np.array(pts)
    if np.linalg.matrix_rank(P[1:] - P[0], tol=1e-6) < 3: return None
    faces = []
    for i, (a, b) in enumerate(planes):
        on = [q for q in range(len(P)) if abs(P[q] @ np.array(a) - b) < 1e-6]
        if len(on) < 3: continue
        if np.linalg.matrix_rank(P[on[1:]] - P[on[0]], tol=1e-6) < 2: continue
        n = np.array(a, dtype=float); n /= np.linalg.norm(n)
        cen = P[on].mean(axis=0)
        e1 = P[on[0]] - cen; e1 /= np.linalg.norm(e1); e2 = np.cross(n, e1)
        on.sort(key=lambda q: math.atan2((P[q] - cen) @ e2, (P[q] - cen) @ e1))
        faces.append((i, on))
    return P, faces


def pieces(normals, cut, max_layers=4):
    """Every piece: (the layers it's in, its corners, its faces [(kind, plane's face index, points)]);
    kind: "outer" (on the solid's face: a sticker), "cut" (on a cut plane: inside)."""
    N = [np.array(n, dtype=float) / np.linalg.norm(n) for n in normals]
    out = []
    for k in range(0, max_layers + 1):
        for inside in itertools.combinations(range(len(N)), k):
            planes, tags = [], []
            for f, n in enumerate(N):
                planes.append((n, 1.0)); tags.append(("outer", f))
                if f in inside: planes.append((-n, -cut)); tags.append(("cut", f))
                else: planes.append((n, cut)); tags.append(("cut", f))
            got = polytope(planes)
            if got is None: continue
            P, faces = got
            out.append((inside, P, [(tags[i][0], tags[i][1], [P[q] for q in on]) for i, on in faces]))
    return out


def rotation(axis, angle):
    a = np.array(axis, dtype=float); a /= np.linalg.norm(a)
    K = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
    return np.eye(3) + math.sin(angle) * K + (1 - math.cos(angle)) * K @ K


def frame(up, front):
    """The rotation putting direction up at +y and front towards +z (as near as it can)."""
    y = np.array(up, dtype=float); y /= np.linalg.norm(y)
    f = np.array(front, dtype=float); z = f - (f @ y) * y; z /= np.linalg.norm(z)
    x = np.cross(y, z)
    return np.array([x, y, z])


class Built:
    """A puzzle built: pieces (centre, layers, faces), stickers (piece, face), and turn permutations."""

    def __init__(self, normals, cut, order, max_layers=4):
        self.N = [np.array(n, dtype=float) / np.linalg.norm(n) for n in normals]
        self.cut, self.order = cut, order
        self.pieces = []
        for inside, P, faces in pieces(normals, cut, max_layers):
            self.pieces.append({"layers": inside, "centre": P.mean(axis=0), "points": P, "faces": faces})
        self.slots = []                               # (piece, face index)
        for i, pc in enumerate(self.pieces):
            for kind, f, poly in pc["faces"]:
                if kind == "outer": self.slots.append((i, f))
        self.slot_of = {s: k for k, s in enumerate(self.slots)}

    def find_piece(self, c):
        for i, pc in enumerate(self.pieces):
            if np.linalg.norm(pc["centre"] - c) < 1e-5: return i
        raise ValueError("no piece at %s" % (c,))

    def find_face(self, n):
        for f, m in enumerate(self.N):
            if np.linalg.norm(m - n) < 1e-5: return f
        raise ValueError("no face facing %s" % (n,))

    def perm(self, R, moving):
        """The slots' permutation (new[j] = old[P[j]]) for rotation R of the pieces moving(piece)."""
        P = list(range(len(self.slots)))
        for k, (i, f) in enumerate(self.slots):
            if not moving(i): continue
            j = self.find_piece(R @ self.pieces[i]["centre"]); g = self.find_face(R @ self.N[f])
            P[self.slot_of[(j, g)]] = k
        return P

    def turn(self, f, q=1):
        """Face f turned q steps clockwise (looking at it)."""
        R = rotation(self.N[f], -q * 2 * math.pi / self.order)
        return self.perm(R, lambda i: f in self.pieces[i]["layers"])

    def whole(self, R):
        return self.perm(R, lambda i: True)


def compose(*perms):
    P = list(range(len(perms[0])))
    for Q in perms: P = [P[i] for i in Q]
    return P
