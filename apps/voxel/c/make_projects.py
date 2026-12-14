#!/usr/bin/env python3
"""projects.py's build plans as a C table (c/projects_gen.h), for the C app: the blocks of each, in projects.py's order
(the C app sorts them as voxel.py does). Run when projects.py changes (build.sh and install.sh do)."""
import os, sys
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, ".."))
from projects import PROJECTS                                                    # noqa: E402

MATERIALS = ["Oak log", "Oak planks", "Stone", "Stone bricks", "Copper ingot", "Block of copper", "Birch log", "Birch planks",
             "Spruce log", "Spruce planks", "Brick", "Bricks", "Sand", "Sandstone", "Red sand", "Red sandstone", "Snowball",
             "Snow block", "Prismarine shard", "Prismarine crystals", "Prismarine", "Sea lantern", "Nether quartz",
             "Block of quartz", "Iron ingot", "Block of iron", "Gold ingot", "Block of gold", "Lapis lazuli",
             "Block of lapis lazuli", "Andesite", "Polished andesite", "Grass"]
TERRAINS = ["grass", "desert", "snow", "water", "creek"]

out = ["/* made by make_projects.py from projects.py: don't edit */",
       "static const struct { const char *title; int terrain, first, n; } PROJECTS[] = {"]
blocks, first = [], 0
for title, model, terrain in PROJECTS:
    b = model()
    out.append('    { "%s", %d, %d, %d },' % (title.replace('"', '\\"'), TERRAINS.index(terrain), first, len(b)))
    for (x, y, z), m in b.items(): blocks.append("{%d,%d,%d,%d}" % (x, y, z, MATERIALS.index(m)))
    first += len(b)
out.append("};")
out.append("#define NPROJECTS %d" % len(PROJECTS))
out.append("static const uint8_t BLOCKS[%d][4] = {  /* x, y, z, material */" % len(blocks))
for i in range(0, len(blocks), 12): out.append("    " + ",".join(blocks[i:i + 12]) + ",")
out.append("};")
open(os.path.join(here, "projects_gen.h"), "w").write("\n".join(out) + "\n")
