"""Pack the aquarium source textures for the embedded renderer.

Usage: python apps/aquarium/tools/pack.py apps/aquarium/tools/textures
Input is reef.png (5:3) and animals.png (1536x1024 RGBA, two rows).
Requires Pillow and numpy only when rebuilding the artwork.
"""
from pathlib import Path
import sys
from io import BytesIO
import numpy as np
from PIL import Image


def water(image):
    # Fit a local line through each 4x4 RGB block. Alternate nearest
    # quantization and a least-squares fit of the two endpoint colours.
    rgb = np.array(image.convert("RGB").resize((800, 480), Image.Resampling.LANCZOS), dtype=np.float32)
    tiles = rgb.reshape(120, 4, 200, 4, 3).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 3)
    mid = tiles.mean(axis=1)
    delta = tiles - mid[:, None, :]
    axis = np.linalg.eigh(delta.transpose(0, 2, 1) @ delta)[1][:, :, -1]
    proj = (axis[:, None, :] * delta).sum(axis=2)
    lo, hi = (mid + f(proj, axis=1)[:, None] * axis for f in (np.min, np.max))
    for step in range(4):
        d = hi - lo
        t = ((tiles - lo[:, None, :]) * d[:, None, :]).sum(axis=2)
        code = np.rint(3 * t / np.maximum(1, (d * d).sum(axis=1, keepdims=True))).clip(0, 3)
        if step == 3:
            break
        k = code / 3
        mean = k.mean(axis=1, keepdims=True)
        v = k - mean
        d = (delta * v[:, :, None]).sum(axis=1) / np.maximum(.01, (v * v).sum(axis=1, keepdims=True))
        lo = (mid - mean * d).clip(0, 255)
        hi = (mid + (1 - mean) * d).clip(0, 255)

    ends = np.rint(np.column_stack((lo, hi))).astype(np.uint8)
    ends[:, 0] = np.minimum(254, ends[:, 0])
    values = (code.reshape(-1, 4, 4) @ [1, 4, 16, 64]).astype(np.uint8)
    data = bytearray()
    for i, span in enumerate(np.ptp(tiles, axis=1).max(axis=1)):
        if span < 8:
            data.append(255)
            data.extend(mid[i].round().astype(np.uint8).tobytes())
        else:
            data.extend(ends[i].tobytes())
            data.extend(values[i].tobytes())
    return data


# UV islands, in species order. Padding keeps filtering inside the island.
islands = [(9, 151, 361, 223, 104), (394, 168, 365, 177, 62),
           (772, 76, 362, 427, 100), (1156, 124, 369, 307, 108),
           (4, 573, 373, 375, 104), (385, 654, 373, 191, 94),
           (776, 646, 369, 213, 108), (1155, 658, 377, 218, 86)]


def material(sheet, x, y, w, h, width, compact=False):
    width = round(width * (.52 if compact else 1.26))
    tex = sheet.crop((x, y, x + w, y + h))
    tex = tex.resize((width, round(h * width / w)), Image.Resampling.LANCZOS)
    colors = 63 if compact else 255
    palette = tex.convert("RGB").quantize(colors)
    data = bytearray(tex.size)
    data.extend(palette.getpalette())
    assert len(data) == 2 + colors * 3
    # 0 is clear. Most texels are opaque and need just one byte.
    # Partial coverage is carried by a separate stream of edge samples.
    alpha = np.array(tex.getchannel("A"))
    if compact:
        alpha = np.where(alpha < 50, 0, np.where(alpha > 210, 255, alpha))
    indices = np.where(alpha < 6, 0, np.array(palette) + 1)
    data.extend(indices.tobytes())
    for pos in np.flatnonzero((alpha >= 6) & (alpha < 240)):
        data.extend(int(pos).to_bytes(2, "little"))
        data.append(int(alpha.flat[pos]))
    data.extend(b"\xff\xff")
    return data


source = Path(sys.argv[1])
sheet = Image.open(source / "animals.png").convert("RGBA")
assert sheet.size == (1536, 1024)
pack = bytearray(b"AQ01")
for rect in islands:
    pack.extend(material(sheet, *rect))
print(len(pack), "bytes for animals")
pack.extend(water(Image.open(source / "reef.png")))
print(len(pack), "bytes total")
(Path(__file__).resolve().parents[1] / "fx" / "lagoon.bin").write_bytes(pack)

# The optional five-app STM32 bundle uses the shared baseline JPEG decoder.
compact = bytearray(b"AQ02")
for rect in islands:
    compact.extend(material(sheet, *rect, compact=True))
jpeg = BytesIO()
reef = Image.open(source / "reef.png").convert("RGB").resize((800, 480), Image.Resampling.LANCZOS)
reef.save(jpeg, format="JPEG", quality=30, optimize=True)
compact.extend(jpeg.getvalue())
print(len(compact), "bytes in the multi-app firmware")
(Path(__file__).resolve().parents[1] / "fx" / "lagoon-small.bin").write_bytes(compact)
