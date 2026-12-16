"""Palette-compress the visible part of the workshop for the firmware."""
from pathlib import Path
from PIL import Image

here = Path(__file__).resolve().parent
img = Image.open(here / "bench.png").convert("RGB")
img = img.resize((800, 480), Image.Resampling.LANCZOS).crop((0, 0, 576, 480))
img = img.resize((480, 400), Image.Resampling.LANCZOS).quantize(256)
(here.parent / "fx" / "bench.bin").write_bytes(bytes(img.getpalette()) + img.tobytes())
