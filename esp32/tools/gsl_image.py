"""The GSL3680's firmware out of the vendor's C table ({register, value} pairs: 0xF0 picks a page, 0x00..0x7C are its 32
words) into the pages touch.c loads, checked against the hash of the version it was written for.

    python3 -I gsl_image.py esp_lcd_gsl3680.h gsl3680.bin"""
import hashlib
import re
import struct
import sys

SHA256 = "400078432df0bd3cf0d2c1216ba160dbdfab17f16c09dde383cf47fc8cb39789"
text = re.sub(r"/\*.*?\*/|//[^\n]*", "", open(sys.argv[1], encoding="utf-8", errors="replace").read(), flags=re.S)
pages = []
for reg, val in re.findall(r"\{\s*(0x[0-9a-fA-F]+)\s*,\s*(0x[0-9a-fA-F]+)\s*\}", text):
    reg, val = int(reg, 16), int(val, 16)
    if reg == 0xF0:
        pages.append((val, {}))
    else:
        pages[-1][1][reg] = val
image = b"".join(struct.pack("<33I", n, *(words.get(r, 0) for r in range(0, 128, 4))) for n, words in pages)
if hashlib.sha256(image).hexdigest() != SHA256:
    sys.exit(f"{sys.argv[1]}: not the touch firmware expected ({len(pages)} pages, {hashlib.sha256(image).hexdigest()})")
open(sys.argv[2], "wb").write(image)
print(f"{sys.argv[2]}: {len(pages)} pages, {len(image)} bytes")
