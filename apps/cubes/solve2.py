"""The 2x2's beginner method: a 2x2 is a 3x3 with only its corners, so it's the 3x3's corner steps
(solve3.py's own code): a white layer (R' D' R D), then turned over, the yellow corners placed (cycled)
and twisted (R' D' R D again).

A 2x2 has no centres to say where a colour goes, so the first white corner put on top (white up) is the
reference: the others go where they match it (puzzle.Cube.ref; centre() reads the colours from it).
"""
import random
import solve3
from puzzle import Cube

TEXTS = {
    "layer": ("White layer",
              "A 2×2 has no centres: put any white corner on top, white up, and build around it. "
              "Bring each other white corner under its slot and repeat R' D' R D, as on the 3×3."),
    "ycorners": ("Place corners",
                 "Turn it over: yellow on top. Find a corner already in its right place (twisted is "
                 "fine), hold it front-right, and cycle the other three."),
    "twist": ("Twist corners",
              "Repeat R' D' R D until the front-right corner shows yellow on top, then turn the TOP to "
              "bring the next one there. The bottom looks broken halfway: trust it."),
}
solve3.STAGE_INFO.update({"layer": TEXTS["layer"]})


class Solver2(solve3.Solver):
    TEXTS = TEXTS
    adjust_top = True

    def cross_ok(self): return True                # (no edges)
    def top_edges_ok(self): return True

    def white_corners(self):
        return [p for p, sts in self.c.pieces().items() if "U" in [f for _, f in sts]]

    def first_corner(self, st):
        """Any white corner on top, white up: the reference the rest are built around."""
        k = self.k
        for p, sts in sorted(self.c.pieces().items()):
            if p[1] > 0 and (0, 1, 0, "U") in [(nv[0], nv[1], nv[2], f) for nv, f in sts]:
                self.c.ref = tuple(f for _, f in sts)
                self.focus = self.c.ref
                self.do(st, "A white corner is already on top, white up: build around it", [])
                return
        # one in the bottom (else pop one down from the top)
        down = [p for p in self.white_corners() if p[1] < 0]
        if not down:
            p = self.white_corners()[0]
            self.focus = tuple(f for _, f in self.c.pieces()[p])
            self.front_slot_to(st, p, "Turn the cube: a white corner front-right")
            self.do(st, "Pop it down into the bottom layer", solve3.SEXY_DOWN)
            down = [p for p in self.white_corners() if p[1] < 0]
        cols = tuple(f for _, f in self.c.pieces()[down[0]])
        self.focus = cols
        for d in ("", "D", "D2", "D'"):
            t = self.c.copy()
            if d: t.apply(d)
            if self._piece_at(t, (k, -k, k), cols):
                if d: self.do(st, "Turn the bottom: a white corner front-right", d)
                break
        n = 0
        while self.c.colour_at((k, k, k), (0, 1, 0)) != "U" and n < 6:
            self.do(st, "Any corner will do: R' D' R D  (%d)" % (n + 1), solve3.SEXY_DOWN); n += 1
        # (whichever white corner that brought up, white up: R' D' R D swaps the two, so maybe not this one)
        self.c.ref = tuple(f for _, f in self.c.pieces()[(k, k, k)])
        self.stages[-1].parts[-1] = self.stages[-1].parts[-1][:2] + (self.c.ref,)

    def run(self):
        st = self.stage("layer")
        self.first_corner(st)
        self.corners(st)
        self.ycorners(flip=True)
        self.twist()
        return self.stages


def scramble(rng=random, n=11):
    return solve3.scramble(rng, n)


def solve(cube):
    return Solver2(cube).run()


if __name__ == "__main__":
    import sys, time
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 200
    rng = random.Random(1)
    tot, t0, longest = 0, time.time(), 0
    for i in range(n):
        c = Cube(2); scr = scramble(rng); c.apply(" ".join(scr))
        stages = solve(c)
        k = sum(len(s.moves()) for s in stages)
        tot += k; longest = max(longest, k)
        if i == 0:
            print("scramble:", " ".join(scr))
            for s in stages:
                print("== %s" % s.title)
                for cap, ms, _ in s.parts: print("   %-50s %s" % (cap, " ".join(ms)))
    print("%d solves ok, average %.0f moves (longest %d), %.1f ms each" % (n, tot / n, longest, (time.time() - t0) * 1000 / n))
