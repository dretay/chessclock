"""Bake the desktop art for the standalone and multi-app builds. Requires Pillow."""
from pathlib import Path
from PIL import Image

here = Path(__file__).resolve().parent
fx = here.parent / "fx"
desk = Image.open(here / "desk.png").convert("RGB").resize((480, 480), Image.Resampling.LANCZOS)
desk.save(fx / "desk-small.jpg", quality=40, optimize=True)

# Give the brighter objects in the corners their own palettes so that
# walnut tones do not consume the entire colour budget.
tile = 96
with (fx / "desk.bin").open("wb") as out:
    for y in range(0, desk.height, tile):
        for x in range(0, desk.width, tile):
            part = desk.crop((x, y, x + tile, y + tile)).quantize(256)
            out.write(bytes(part.getpalette()).ljust(768, b"\0"))
            out.write(part.tobytes())
