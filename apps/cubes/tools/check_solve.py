#!/usr/bin/env python3
"""Lessons from the Python solvers, as text, to compare with the C ones (tools/check_solve.c):

    python3 tools/check_solve.py PUZZLE N [SEED] > py.txt     (scrambles and lessons: PUZZLE 3, 2, 4, 5, P, S, M, O, Q, 3C, 3R, 2O, 4Y)
    build/native/cubes_check < py.txt > c.txt                 (the C, on the same scrambles)
"""
import os, random, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import cubes


def lesson_text(stages):
    out = []
    for st in stages:
        out.append("== %s | %s | %s" % (st.key, st.title, st.body))
        for cap, ms, focus in st.parts:
            out.append("-- %s | %s | %s" % (cap, " ".join(ms), "" if focus is None else str(focus) if isinstance(focus, int) else "".join(str(f) for f in focus)))
    return out


def main():
    p, n = sys.argv[1], int(sys.argv[2])
    rng = random.Random(int(sys.argv[3]) if len(sys.argv) > 3 else 1)
    code = int(p) if p.isdigit() else p
    adv = cubes.ADVANCED.get(code)
    kind = cubes.kind_of(adv[0] if adv else code)
    method = adv[1] if adv else kind.method
    for _ in range(n):
        scr = method.scramble(rng)
        print("# %s %s" % (p, " ".join(scr)))
        print("\n".join(lesson_text(method.solve(kind.new_puzzle().apply(" ".join(scr))))))


if __name__ == "__main__":
    main()
