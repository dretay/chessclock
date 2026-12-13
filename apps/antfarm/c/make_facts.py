#!/usr/bin/env python3
"""facts.py (the ant facts, the jobs and their colours, the foods, the names) as C, for the C app:
apps/antfarm/c/facts_gen.h. build.sh runs it when facts.py is newer."""
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import facts  # noqa: E402


def s(v): return '"%s"' % v.replace("\\", "\\\\").replace('"', '\\"')
def rgb(c): return "0x%02x%02x%02xu" % tuple(c)


ROLE_ORDER = ["digger", "forager", "nurse", "guard", "queen"]
out = ["/* Made by make_facts.py from ../facts.py: don't edit. */", "#pragma once", ""]
out.append("static const char *const FACTS[] = {\n%s\n};" % ",\n".join("    " + s(f) for f in facts.FACTS))
out.append("#define NFACTS %d" % len(facts.FACTS))
out.append("enum { DIGGER, FORAGER, NURSE, GUARD, QUEEN };")
out.append("static const char *const ROLE_NAMES[] = { %s };" % ", ".join(s(facts.ROLES[r][0]) for r in ROLE_ORDER))
out.append("static const uint32_t ROLE_COLORS[] = { %s, 0 };" % ", ".join(rgb(facts.ROLE_COLORS[r]) for r in ROLE_ORDER[:4]))
out.append("static const struct { int role; const char *label; } KEY[] = { %s };" % ", ".join(
    "{ %s, %s }" % (r.upper(), s(label)) for r, label in facts.KEY))
out.append("#define NKEY %d" % len(facts.KEY))
foods = facts.FOODS + [facts.STRAWBERRY]
out.append("static const struct { const char *kind, *words; uint32_t rgb; } FOODS[] = {\n%s\n};" % ",\n".join(
    "    { %s, %s, %s }" % (s(k), s(w), rgb(c)) for k, w, c in foods))
out.append("#define NFOODS %d                       /* (the last: the strawberry, an event's) */" % len(facts.FOODS))
out.append("#define STRAWBERRY %d" % len(facts.FOODS))
out.append("static const char *const NAMES[] = {\n%s\n};" % ",\n".join("    " + s(n) for n in facts.NAMES))
out.append("#define NNAMES %d" % len(facts.NAMES))
out.append("#define QUEEN_NAME %s" % s(facts.QUEEN))
open(os.path.join(HERE, "facts_gen.h"), "w").write("\n".join(out) + "\n")
