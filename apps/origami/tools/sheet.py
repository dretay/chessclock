#!/usr/bin/env python3
"""Contact sheet of every model's steps (the paper after each), drawn with Pillow: for checking the
models' folds on a desktop.   python3 apps/origami/tools/sheet.py OUT.png"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from PIL import Image, ImageDraw
import paper, models
C = 160; SC = 50
rows = models.MODELS
cols = max(len(m["steps"]) for m in rows) + 1
img = Image.new("RGB", (cols * C, len(rows) * C), (40, 44, 56)); d = ImageDraw.Draw(img)
def draw(p, ox, oy, m):
    for pts, front, lit in p.frame({"kind": "face"}, 1):
        col = m["colour"] if front else m["back"]
        d.polygon([(ox + C / 2 + x * SC, oy + C / 2 - y * SC) for x, y, z in pts], fill=col, outline=(0, 0, 0))
for r, m in enumerate(rows):
    p = paper.Paper(m["sheet"], m["front_up"], m["angle"])
    draw(p, 0, r * C, m)
    for i, st in enumerate(m["steps"]):
        p.apply(st); draw(p, (i + 1) * C, r * C, m)
        d.text(((i + 1) * C + 4, r * C + 4), str(i + 1), fill=(255, 255, 255))
img.save(sys.argv[1]); print(sys.argv[1])
