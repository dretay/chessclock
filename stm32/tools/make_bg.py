"""Make a 1024x600 RGB565 background for the STM32 countdown from an app scene.

    uv run python stm32/tools/make_bg.py [scene.rgb.gz | picture.png] [out.bin]

A scene .rgb.gz is the Linux app's raw 800x480 RGB888 plate. The output is a 16-byte header
(b"BG565\\0\\0\\0", width, height as little-endian u16, 4 spare bytes) then the pixels, little-endian
RGB565, row by row. tools/load_bg.sh puts it in SDRAM, where the firmware picks it up.
"""
import gzip
import struct
import sys
from pathlib import Path

from PIL import Image

W, H = 1024, 600
here = Path(__file__).resolve().parent
src = Path(sys.argv[1]) if len(sys.argv) > 1 else here.parents[1] / "apps/cruise/scenes/dream/day.rgb.gz"
out = Path(sys.argv[2]) if len(sys.argv) > 2 else here.parent / "build/bg.bin"

if src.name.endswith(".rgb.gz"):
    im = Image.frombytes("RGB", (800, 480), gzip.decompress(src.read_bytes()))
else:
    im = Image.open(src).convert("RGB")

# Cover 1024x600: scale to fill, crop the overflow evenly.
scale = max(W / im.width, H / im.height)
im = im.resize((round(im.width * scale), round(im.height * scale)), Image.LANCZOS)
left, top = (im.width - W) // 2, (im.height - H) // 2
im = im.crop((left, top, left + W, top + H))

rgb = im.tobytes()
px = bytearray(W * H * 2)
for i in range(W * H):
    r, g, b = rgb[3 * i], rgb[3 * i + 1], rgb[3 * i + 2]
    struct.pack_into("<H", px, i * 2, ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
out.parent.mkdir(parents=True, exist_ok=True)
out.write_bytes(b"BG565\0\0\0" + struct.pack("<HHI", W, H, 0) + px)
print(f"{out}: {W}x{H} RGB565 from {src.name}, {out.stat().st_size} bytes")
