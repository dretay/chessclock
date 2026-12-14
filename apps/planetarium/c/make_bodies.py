#!/usr/bin/env python3
"""bodies.py's tour as a C table (c/bodies_gen.h), for the C app. Run when bodies.py changes (build.sh and install.sh do)."""
import json, os, sys
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, ".."))
from bodies import TOUR                                                          # noqa: E402


def s(v): return "NULL" if v is None else json.dumps(v, ensure_ascii=False)


out = ["/* made by make_bodies.py from bodies.py: don't edit */",
       "typedef struct { const char *pic, *name; double period; int rx; bool backwards; } Moon;",
       "typedef struct { const char *key, *orbit, *kicker, *name, *tagline, *facts[4][2], *story, *art; int R; double k; bool iss;",
       "                 const Moon moons[5]; int nmoons; const char *scale; int scale_x, scale_y; const char *caption; } Body;",
       "static const Body TOUR[] = {"]
for b in TOUR:
    sc = b.get("scale") or (None, 0, 0)
    out.append("    { %s, %s, %s, %s, %s," % (s(b["key"]), s(b["orbit"]), s(b["kicker"]), s(b["name"]), s(b["tagline"])))
    out.append("      { %s }," % ", ".join("{ %s, %s }" % (s(l), s(v)) for l, v in b["facts"]))
    out.append("      %s," % s(b["story"]))
    out.append("      %s, %d, %r, %s," % (s(b["art"]), b["R"], float(b["k"]), "true" if b.get("iss") else "false"))
    out.append("      { %s }, %d," % (", ".join("{ %s, %s, %r, %d, %s }" % (s(m[0]), s(m[1]), float(m[2]), m[3], "true" if m[4] else "false")
                                                for m in b["moons"]) or "{ 0 }", len(b["moons"])))
    out.append("      %s, %d, %d, %s }," % (s(sc[0]), sc[1], sc[2], s(b["caption"])))
out.append("};")
out.append("#define NTOUR %d" % len(TOUR))
open(os.path.join(here, "bodies_gen.h"), "w").write("\n".join(out) + "\n")
