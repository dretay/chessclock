"""A sheet of paper, folded flat, as pieces (facets): the paper's own polygons, each placed on the table
by a flat transform (a rotation, or a rotation and a turn over) and a layer number (higher: on top).

A fold is a line on the table, which side of it moves, and how: a valley fold brings that side up
towards you and over (it lands on top), a mountain fold takes it away and behind (it lands
underneath). Every piece the line crosses is cut in two along it first; that's the crease. A fold can
move every layer on its side ("all"), or only the front half of them ("front": the top flap) or the
back half ("back"). The cat folds just the two layers behind its ears ("back_pair").

frame(step, k) gives each piece's corners in 3D part way (k: 0..1) through a step, and the order to
draw them in; apply(step) makes the step's result the paper. Steps: ("fold", ...), ("turn",) (turn
the paper over, left to right), ("rotate", degrees), ("face", ...) (finishing marks or opening the folded shape in the renderer).
"""
import math


def cross(ax, ay, bx, by): return ax * by - ay * bx


class Piece:
    __slots__ = ("uv", "A", "b", "layer")

    def __init__(self, uv, A, b, layer):
        self.uv, self.A, self.b, self.layer = uv, A, b, layer     # uv: corners (paper), A: 2x2 (a, b, c, d), b: (x, y)

    def world(self):
        a, b_, c, d = self.A; bx, by = self.b
        return [(a * u + b_ * v + bx, c * u + d * v + by) for u, v in self.uv]

    def front_up(self):
        """Does the paper's front (its coloured side) face you?"""
        a, b_, c, d = self.A
        return a * d - b_ * c > 0


def _cut(uv, xy, px, py, dx, dy):
    """A convex piece cut by the line through (px, py) along (dx, dy): (left part, right part), each
    (uv, xy) or None; left is where cross(d, point - p) > 0."""
    s = [cross(dx, dy, x - px, y - py) for x, y in xy]
    eps = 1e-9
    if all(v >= -eps for v in s): return (uv, xy), None
    if all(v <= eps for v in s): return None, (uv, xy)
    L, R = ([], []), ([], [])
    n = len(xy)
    for i in range(n):
        j = (i + 1) % n
        si, sj = s[i], s[j]
        if si >= -eps: L[0].append(uv[i]); L[1].append(xy[i])
        if si <= eps: R[0].append(uv[i]); R[1].append(xy[i])
        if (si > eps and sj < -eps) or (si < -eps and sj > eps):
            t = si / (si - sj)
            pu = (uv[i][0] + (uv[j][0] - uv[i][0]) * t, uv[i][1] + (uv[j][1] - uv[i][1]) * t)
            pxy = (xy[i][0] + (xy[j][0] - xy[i][0]) * t, xy[i][1] + (xy[j][1] - xy[i][1]) * t)
            L[0].append(pu); L[1].append(pxy); R[0].append(pu); R[1].append(pxy)
    def ok(p):
        if len(p[1]) < 3: return None
        area = sum(cross(p[1][k][0], p[1][k][1], p[1][(k + 1) % len(p[1])][0], p[1][(k + 1) % len(p[1])][1]) for k in range(len(p[1])))
        return p if abs(area) > 1e-7 else None
    return ok(L), ok(R)


def fold_line(step):
    """(p, d, side): the fold's line (a point, a unit direction) and which side of it moves (+1 left, -1 right)."""
    if "bring" in step:                                      # (bring point A onto point B: the line half way, square to AB)
        (ax, ay), (bx, by) = step["bring"]
        px, py = (ax + bx) / 2, (ay + by) / 2
        dx, dy = -(by - ay), bx - ax
        mover = (ax, ay)
    else:
        (px, py), (qx, qy) = step["line"]
        dx, dy = qx - px, qy - py
        mover = step["moves"]
    n = math.hypot(dx, dy); dx, dy = dx / n, dy / n
    side = 1 if cross(dx, dy, mover[0] - px, mover[1] - py) > 0 else -1
    return (px, py), (dx, dy), side


class Paper:
    def __init__(self, uv, front_up=False, angle=0.0):
        """A sheet: its corners (paper units, anticlockwise), coloured side up or not, turned by angle
        degrees on the table."""
        c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
        A = (c, -s, s, c) if front_up else (-c, -s, -s, c)     # (white side up: turned over left to right)
        self.pieces = [Piece(list(uv), A, (0.0, 0.0), 0)]

    def copy(self):
        p = Paper.__new__(Paper)
        p.pieces = [Piece(list(q.uv), q.A, q.b, q.layer) for q in self.pieces]
        return p

    # -- a fold's pieces: cut along its line, which of them move

    def cut(self, step):
        (px, py), (dx, dy), side = fold_line(step)
        out = []
        for q in self.pieces:
            if step.get("layers") == "back_pair" and q.layer >= 2:
                out.append((q, False))
                continue
            l, r = _cut(q.uv, q.world(), px, py, dx, dy)
            for part, s in ((l, 1), (r, -1)):
                if part: out.append((Piece(part[0], q.A, q.b, q.layer), s == side))
        moving = [q for q, m in out if m]
        sel = step.get("layers", "all")
        if sel in ("front", "back") and moving:
            lo, hi = min(q.layer for q in moving), max(q.layer for q in moving)
            mid = (lo + hi) / 2
            out = [(q, m and ((q.layer > mid) if sel == "front" else (q.layer <= mid))) for q, m in out]
        return out, (px, py), (dx, dy), side

    def apply(self, step):
        """The step done: the paper as it is after it."""
        kind = step["kind"]
        if kind == "fold":
            pieces, (px, py), (dx, dy), side = self.cut(step)
            if step.get("unfold"):
                self.pieces = [q for q, m in pieces]; return self
            moving = [q for q, m in pieces if m]; still = [q for q, m in pieces if not m]
            if not moving: self.pieces = still; return self
            c2, s2 = dx * dx - dy * dy, 2 * dx * dy                  # (reflection across the line: [[c2, s2], [s2, -c2]])
            for q in moving:
                a, b_, c, d = q.A; bx, by = q.b
                q.A = (c2 * a + s2 * c, c2 * b_ + s2 * d, s2 * a - c2 * c, s2 * b_ - c2 * d)
                rx, ry = bx - px, by - py
                q.b = (px + c2 * rx + s2 * ry, py + s2 * rx - c2 * ry)
            lo, hi = min(q.layer for q in moving), max(q.layer for q in moving)
            if step.get("mode", "valley") == "valley":
                top = max(q.layer for q in pieces[0:0] + [q for q, _ in pieces])
                for q in moving: q.layer = top + 1 + (hi - q.layer)
            else:
                bottom = min(q.layer for q, _ in pieces)
                for q in moving: q.layer = bottom - 1 - (q.layer - lo)
            self.pieces = still + moving
        elif kind == "turn":
            for q in self.pieces:
                a, b_, c, d = q.A; q.A = (-a, -b_, c, d); q.b = (-q.b[0], q.b[1]); q.layer = -q.layer
        elif kind == "rotate":
            t = math.radians(step["angle"]); c, s = math.cos(t), math.sin(t)
            for q in self.pieces:
                a, b_, cc, d = q.A
                q.A = (c * a - s * cc, c * b_ - s * d, s * a + c * cc, s * b_ + c * d)
                q.b = (c * q.b[0] - s * q.b[1], s * q.b[0] + c * q.b[1])
        # (renumber the layers 0, 1, 2... keeping their order)
        order = sorted(set(q.layer for q in self.pieces))
        rank = {v: i for i, v in enumerate(order)}
        for q in self.pieces: q.layer = rank[q.layer]
        return self

    # -- part way through a step, in 3D

    def frame(self, step, k, reverse=None):
        """[(corners [(x, y, z)], front facing you?, how much it faces you 0..1)], in the order to draw
        them (far first), part way (k, 0..1) through step. With a camera reverse test, send the sheet coordinates and layer
        in place of the lighting for the perspective renderer."""
        def facet(q, pts, front, lit):
            return (pts, q.uv, q.layer) if reverse else (pts, front, lit)

        kind = step["kind"]
        e = 0.5 - 0.5 * math.cos(math.pi * max(0.0, min(1.0, k)))    # (eased in and out)
        if kind == "fold":
            pieces, (px, py), (dx, dy), side = self.cut(step)
            unfold = step.get("unfold")
            th = math.pi * (math.sin(math.pi * e) if unfold else e) * (0.9 if unfold else 1.0)
            if step.get("mode", "valley") == "valley": zs = 1
            else: zs = -1
            moving = sorted([q for q, m in pieces if m], key=lambda q: q.layer)
            still = sorted([q for q, m in pieces if not m], key=lambda q: q.layer)
            d = side * zs * math.sin(th)
            flipped = reverse(px, py, d * dy, -d * dx, math.cos(th)) if reverse else th > math.pi / 2
            if flipped: moving = moving[::-1]
            out = []
            def lay(q, rot):
                pts = []
                for x, y in q.world():
                    if rot:
                        along = (x - px) * dx + (y - py) * dy
                        nx_, ny_ = x - px - along * dx, y - py - along * dy       # (from the line, square to it)
                        r = math.hypot(nx_, ny_)
                        ux, uy = (nx_ / r, ny_ / r) if r > 1e-9 else (0.0, 0.0)
                        pts.append((px + along * dx + r * math.cos(th) * ux, py + along * dy + r * math.cos(th) * uy, zs * r * math.sin(th)))
                    else: pts.append((x, y, 0.0))
                f = q.front_up()
                if rot and flipped: f = not f
                return facet(q, pts, f, abs(math.cos(th)) if rot else 1.0)
            body = [lay(q, False) for q in still]
            mov = [lay(q, True) for q in moving]
            return (mov + body) if zs < 0 else (body + mov)
        if kind == "turn":
            th = math.pi * e
            ps = sorted(self.pieces, key=lambda q: q.layer)
            flipped = reverse(0, 0, -math.sin(th), 0, math.cos(th)) if reverse else th > math.pi / 2
            if flipped: ps = ps[::-1]
            out = []
            for q in ps:
                pts = [(x * math.cos(th), y, x * math.sin(th)) for x, y in q.world()]
                f = not q.front_up() if flipped else q.front_up()
                out.append(facet(q, pts, f, abs(math.cos(th))))
            return out
        if kind == "rotate":
            t = math.radians(step["angle"]) * e; c, s = math.cos(t), math.sin(t)
            return [facet(q, [(c * x - s * y, s * x + c * y, 0.0) for x, y in q.world()], q.front_up(), 1.0)
                    for q in sorted(self.pieces, key=lambda q: q.layer)]
        return [facet(q, [(x, y, 0.0) for x, y in q.world()], q.front_up(), 1.0) for q in sorted(self.pieces, key=lambda q: q.layer)]

    def bounds(self):
        xs = [x for q in self.pieces for x, _ in q.world()]; ys = [y for q in self.pieces for _, y in q.world()]
        return min(xs), min(ys), max(xs), max(ys)
