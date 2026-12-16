"""After blender -b --factory-startup -P apps/build/tools/machines.py, run this with Pillow.
Store a shared color table and (index, coverage) pairs. Zero coverage encodes
a transparent run of index pixels. Dimensions are in display pixels.
"""
import os
from pathlib import Path
from PIL import Image

root = Path(os.getenv("BUILD_RENDERS", "/tmp/fleet"))
names = ["dump", "mixer", "tracks"] + [f"house{i}" for i in range(17)] + [f"drum{i}" for i in range(10)]
images = []
for name in names:
    src = Image.open(root / (name + ".png")).convert("RGBA")
    images.append(src.resize((src.width // 3, src.height // 3), Image.Resampling.LANCZOS))

atlas = Image.new("RGB", (max(im.width for im in images), sum(im.height for im in images)))
y = 0
for im in images:
    atlas.paste(im, (0, y))
    y += im.height
palette = atlas.quantize(256)
colors = palette.getpalette()
data = bytearray()
for r, g, b in zip(*[iter(colors)] * 3):
    data.extend((b, g, r, 0))
assert len(data) == 1024
for im in images:
    data.extend(im.size)
    indexed = im.convert("RGB").quantize(palette=palette, dither=Image.Dither.NONE)
    run = 0
    for i, a in zip(indexed.tobytes(), im.getchannel("A").tobytes()):
        if a < 4 and run < 255:
            run += 1
            continue
        if run:
            data.extend((run, 0))
            run = 0
        if a < 4:
            run = 1
        else:
            data.extend((i, a))
    if run:
        data.extend((run, 0))
(Path(__file__).resolve().parents[1] / "fx" / "fleet.bin").write_bytes(data)
print(len(data), "bytes")
