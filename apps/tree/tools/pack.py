"""Bake the meadow plate. Each 4x4 tile has two RGB endpoints and 16 two-bit indices."""
from pathlib import Path
import numpy as np
from PIL import Image

here = Path(__file__).resolve().parent
image = Image.open(here / "meadow.png").convert("RGB")
pixels = np.array(image.resize((800, 480), Image.Resampling.LANCZOS), dtype=np.float32)
blocks = pixels.reshape(120, 4, 200, 4, 3).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 3)
# Project onto the principal axis, then refit the endpoints to the quantized levels.
centers = blocks.mean(axis=1)
delta = blocks - centers[:, None]
axis = np.linalg.eigh(delta.transpose(0, 2, 1) @ delta)[1][:, :, -1]
t = (axis[:, None] * delta).sum(axis=2)
lo = centers + t.min(axis=1)[:, None] * axis
hi = centers + t.max(axis=1)[:, None] * axis
for _ in range(4):
    slope = hi - lo
    level = ((blocks - lo[:, None]) * slope[:, None]).sum(axis=2)
    index = np.rint(3 * level / np.maximum(1, (slope * slope).sum(axis=1, keepdims=True))).clip(0, 3)
    offset = index.mean(axis=1, keepdims=True)
    weight = index - offset
    step = (weight[:, :, None] * delta).sum(axis=1) / np.maximum(1, (weight * weight).sum(axis=1, keepdims=True))
    lo = (centers - offset * step).clip(0, 255)
    hi = (centers + (3 - offset) * step).clip(0, 255)
indices = index.reshape(-1, 4, 4) @ [1, 4, 16, 64]
data = np.column_stack((lo, hi, indices)).round().astype(np.uint8)
(here.parent / "fx" / "meadow.bin").write_bytes(data.tobytes())
