#!/usr/bin/env python3
"""Makes apps/sky/c/skydata.c (the C app's stars, star pictures and stories) from skydata.py and stories.py, in their
order: run it again after changing either.

    python3 apps/sky/tools/make_sky_c.py
"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
sys.path.insert(0, APP)
import skydata, stories                                          # noqa: E402


def c_str(s):
    """A C string literal (UTF-8; anything not plain ASCII as octal escapes)."""
    out = []
    for b in s.encode("utf-8"):
        c = chr(b)
        if c in '"\\': out.append("\\" + c)
        elif 32 <= b < 127: out.append(c)
        else: out.append("\\%03o" % b)
    return '"' + "".join(out) + '"'


def num(v): return repr(float(v)) + "f" if not float(v).is_integer() else "%d.0f" % v


def main():
    o = ["/* Night sky's data, made by tools/make_sky_c.py from skydata.py (d3-celestial's stars and star pictures: its",
         "   BSD notice is in skydata.py) and stories.py: don't edit. */",
         '#include "skydata.h"', ""]
    S = skydata.STARS
    o.append("const int32_t SKY_STARS[%d] = {" % len(S))
    for i in range(0, len(S), 24): o.append("    " + ", ".join(str(v) for v in S[i:i + 24]) + ",")
    o += ["};", "const int SKY_NSTARS = %d;" % (len(S) // 4), ""]
    o.append("const SkyName SKY_NAMES[] = {")
    o += ["    { %d, %s }," % (i, c_str(n)) for i, n in skydata.NAMES.items()]
    o += ["};", "const int SKY_NNAMES = %d;" % len(skydata.NAMES), ""]
    pts, polys, figs = [], [], []
    for abbr, pls in skydata.LINES.items():
        figs.append((abbr, len(polys), len(pls)))
        for pl in pls:
            polys.append((len(pts), len(pl)))
            pts += list(pl)
    o.append("const float SKY_LINE_PTS[%d][2] = {" % len(pts))
    for i in range(0, len(pts), 8): o.append("    " + ", ".join("{ %s, %s }" % (num(a), num(b)) for a, b in pts[i:i + 8]) + ",")
    o += ["};", "const SkyPoly SKY_POLYS[%d] = {" % len(polys)]
    for i in range(0, len(polys), 12): o.append("    " + ", ".join("{ %d, %d }" % p for p in polys[i:i + 12]) + ",")
    o += ["};", "const SkyFig SKY_FIGS[] = {"]
    o += ["    { %s, %d, %d }," % (c_str(a), f, n) for a, f, n in figs]
    o += ["};", "const int SKY_NFIGS = %d;" % len(figs), ""]
    o.append("const SkyCon SKY_CONS[] = {")
    o += ["    { %s, %s, %s, %s }," % (c_str(a), c_str(n), num(ra), num(dec)) for a, (n, ra, dec) in skydata.CONS.items()]
    o += ["};", "const int SKY_NCONS = %d;" % len(skydata.CONS), ""]
    o.append("const SkyStory SKY_STORIES[] = {")
    for a, (title, story, find) in stories.STORIES.items():
        o.append("    { %s, %s,\n      %s,\n      %s }," % (c_str(a), c_str(title), c_str(story), c_str(find)))
    o += ["};", "const int SKY_NSTORIES = %d;" % len(stories.STORIES), ""]
    o.append("const char *const SKY_PLANET_STORIES[5][2] = {")
    o += ["    { %s, %s }," % (c_str(n), c_str(s)) for n, s in stories.PLANETS.items()]
    o += ["};", "const char *const SKY_MOON_STORY = %s;" % c_str(stories.MOON),
          "const char *const SKY_SUN_UP = %s;" % c_str(stories.SUN_UP), ""]
    p = os.path.join(APP, "c", "skydata.c")
    open(p, "w").write("\n".join(o))
    print(p)


if __name__ == "__main__":
    main()
