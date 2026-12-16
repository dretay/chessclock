"""Bake the garden and wing texture atlas for the frame and STM32. Requires Pillow."""
from pathlib import Path
from io import BytesIO
from PIL import Image

here = Path(__file__).resolve().parent
textures = here / "textures"
fx = here.parent / "fx"

# One UV island for the right pair of wings, mirrored for the left pair.
# Each island starts just outside the thorax, at the same scale across species.
roots = [(274, 245), (782, 190), (1296, 238), (272, 742), (786, 728), (1296, 731)]
sheet = Image.open(textures / "wings.png").convert("RGBA")
assert sheet.size == (1536, 1024)
pack = bytearray(b"BF01")
for x, y in roots:
    wing = sheet.crop((x, y - 176, x + 240, y + 304))
    wing = wing.resize((88, 176), Image.Resampling.LANCZOS)
    index = wing.convert("RGB").quantize(256)
    pack.extend(bytes(index.getpalette()).ljust(768, b"\0"))
    pack.extend(index.tobytes())
    pack.extend(wing.getchannel("A").tobytes())

garden = Image.open(textures / "garden.png").convert("RGB").resize((800, 480), Image.Resampling.LANCZOS)
(fx / "garden.bin").write_bytes(pack + garden.tobytes())
jpeg = BytesIO()
garden.save(jpeg, "JPEG", quality=90, optimize=True)
(fx / "garden-mcu.bin").write_bytes(pack + jpeg.getvalue())
