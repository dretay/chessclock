"""Pack a countdown app's scene for the STM32 (src/countdown/pack.h): the frame's countdown (apps/countdown/c/) runs
there on the app's own files, found in the pack by name.

    uv run python stm32/tools/make_scene_pack.py [apps/cruise] [out.pack] [--whole]

Takes the app's default scene (app.json scene.default) and writes two packs for tools/load_pack.sh: the SDRAM one and
a flash one (-flash.bin: the biggest read-only files that fit). The files keep their Linux names, but nothing's gzipped
(the MCU has no zlib, and no room for two copies):
  day/dusk/night.rgb.gz   RGB888 800x480 -> RGB565 little-endian (half the size)
  cards.bin.gz            scaled to theme.json cards.scale here, exactly as vfx_cards_scale would (the theme.json
                          packed says 1), so the firmware doesn't need room for a scaled copy
  mask, water, lights     as they are
  theme.json, app.json, defaults.conf, the runtime's countdown.conf, an options_from example: as they are
  ui.bin.gz               the system's pre-drawn text: every font's characters, and the whole words the countdown's C
                          has (the rest, the app's own words too, is drawn a character at a time)
--whole: one pack, of any size, for a board with the room (the ESP32-P4: esp32/tools/make_assets.py).
Left out: settings_bg.rgb.gz (Settings has the countdown behind it, softened), the screens' files (the STM32 has none).
"""
import codecs
import gzip
import json
import re
import struct
import sys
from pathlib import Path

W, H = 800, 480
ROOT = Path(__file__).resolve().parents[2]
whole = "--whole" in sys.argv
if whole:
    sys.argv.remove("--whole")
app_dir = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else ROOT / "apps/cruise"
out_path = Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / f"stm32/build-{app_dir.name}" / f"{app_dir.name}.pack"
flash_path = out_path.with_name(out_path.stem + "-flash.bin")      # (.bin: J-Link goes by the extension)
PACK_MAX, FLASH_PACK_MAX = 0xD06D4000 - 0xD02C0000, 256 * 1024      # src/kids/kids_mem.h (KIDS_PACK)

app = json.loads((app_dir / "app.json").read_text())
scene_dir = app_dir / app.get("scene", {}).get("dir", "scenes") / app.get("scene", {}).get("default", "")
s = json.loads((scene_dir / "theme.json").read_text())
c = s["cards"]


def gz(name):
    return gzip.decompress((scene_dir / name).read_bytes())


# ---------------------------------------------------------------- plates
def rgb565(rgb):
    out = bytearray(W * H * 2)
    for i in range(W * H):
        r, g, b = rgb[3 * i], rgb[3 * i + 1], rgb[3 * i + 2]
        struct.pack_into("<H", out, 2 * i, ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
    return bytes(out)


# ---------------------------------------------------------------- cards (vacfx.c vfx_cards_scale / scaled)
def scaled(src, sw, sh, dw, dh):
    """vacfx.c's scaled(): bilinear on premultiplied RGBA, the same arithmetic."""
    d = bytearray(dw * dh * 4)
    for y in range(dh):
        fy = (y + 0.5) * sh / dh - 0.5
        fy = max(fy, 0.0)
        y0 = min(int(fy), sh - 1); y1 = y0 + 1 if y0 + 1 < sh else y0; ty = fy - y0
        for x in range(dw):
            fx = (x + 0.5) * sw / dw - 0.5
            fx = max(fx, 0.0)
            x0 = min(int(fx), sw - 1); x1 = x0 + 1 if x0 + 1 < sw else x0; tx = fx - x0
            for ch in range(4):
                a = src[(y0 * sw + x0) * 4 + ch] * (1 - tx) + src[(y0 * sw + x1) * 4 + ch] * tx
                b = src[(y1 * sw + x0) * 4 + ch] * (1 - tx) + src[(y1 * sw + x1) * 4 + ch] * tx
                d[(y * dw + x) * 4 + ch] = int(a * (1 - ty) + b * ty + 0.5) & 255
    return bytes(d)


def scale_cards(cb, q8):
    """cards.bin at q8/256 (vfx_cards_scale's clamp and integer sizes); labels and banner stay as they are."""
    q8 = min(max(q8, 102), 333)
    if q8 == 256:
        return cb
    assert cb[:4] == b"VFC1"
    cw, ch = struct.unpack_from("<HH", cb, 4)
    flag = cb[8:9]
    o = 9
    sox, soy, sw, sh = struct.unpack_from("<hhHH", cb, o); o += 8
    shadow = cb[o:o + sw * sh * 4]; o += sw * sh * 4
    half = ch // 2
    tops, bots = [], []
    for _ in range(10):
        tops.append(cb[o:o + cw * half * 4]); o += cw * half * 4
        bots.append(cb[o:o + cw * half * 4]); o += cw * half * 4
    rest_start = o
    labels = []
    for _ in range(2):
        lw, lh = struct.unpack_from("<HH", cb, o); o += 4
        labels.append((lw, lh, cb[o:o + lw * lh * 4])); o += lw * lh * 4
    banner = colon = None
    if o + 4 <= len(cb):
        bw, bh = struct.unpack_from("<HH", cb, o); o += 4
        banner = (bw, bh, cb[o:o + bw * bh * 4]); o += bw * bh * 4
    if o + 4 <= len(cb):
        kw, kh = struct.unpack_from("<HH", cb, o); o += 4
        colon = (kw, kh, cb[o:o + kw * kh * 4]); o += kw * kh * 4

    nw, nh = cw * q8 // 256, half * q8 // 256
    nsw, nsh = sw * q8 // 256, sh * q8 // 256
    n = bytearray(b"VFC1" + struct.pack("<HH", nw, nh * 2) + flag)
    cdiv = lambda v: int(v * q8 / 256)                # (C's division: toward zero, also for a negative offset)
    n += struct.pack("<hhHH", cdiv(sox), cdiv(soy), nsw, nsh)
    n += scaled(shadow, sw, sh, nsw, nsh)
    for t, b in zip(tops, bots):
        n += scaled(t, cw, half, nw, nh) + scaled(b, cw, half, nw, nh)
    for lw, lh, px in labels:
        n += struct.pack("<HH", lw, lh) + px
    if banner:
        n += struct.pack("<HH", banner[0], banner[1]) + banner[2]
    if colon:
        kw2, kh2 = colon[0] * q8 // 256, colon[1] * q8 // 256
        n += struct.pack("<HH", kw2, kh2) + scaled(colon[2], colon[0], colon[1], kw2, kh2)
    return bytes(n)


# ---------------------------------------------------------------- ui.bin.gz: what the countdown on the STM32 draws
FONTS = ("title", "label", "small", "value", "button", "chip", "arrow")
corpus = "".join(p.read_text() for p in (ROOT / "apps/countdown/c").glob("*.c"))
words = {codecs.escape_decode(w.encode())[0].decode("utf-8", "replace")     # (the C's own words, its \xE2\x80\xBA
         for w in re.findall(r'"((?:[^"\\]|\\.)*)"', corpus)}               # decoded; the app's: a character at a time)


ships = whole and any(x.get("type") == "ships" for x in app.get("screens") or [])      # (the fleet map's little ships, their names, its credit)


def ui_subset():
    b = gzip.decompress((ROOT / "apps/system/ui/ui.bin.gz").read_bytes())
    n = struct.unpack_from("<H", b, 4)[0]; o = 6; keep = []
    for k in range(n):
        name = b[o:o + 64].split(b"\0")[0].decode(); w, h = struct.unpack_from("<HH", b, o + 64)
        end = o + 74 + w * h
        font, _, text = name.partition("|")
        if (font in FONTS and (len(text) == 1 or font == "arrow" or text in words)) or (ships and font.startswith(("boat", "ship", "chip", "tiny"))):
            keep.append(b[o:end])
        o = end
    return b"VUI1" + struct.pack("<H", len(keep)) + b"".join(keep)


# ---------------------------------------------------------------- the pack
# (the pack's last 80 KB is uncached, being next to the panel's buffer: the night plate's end goes there, read only
# when the light changes; what's read every frame goes first)
files = []
for opt in ("water.raw.gz", "twinkle.bin.gz"):
    if (scene_dir / opt).exists():
        files.append((opt, gz(opt)))
mask = "mask.raw.gz" if (scene_dir / "mask.raw.gz").exists() else "ship.raw.gz"
files.append((mask, gz(mask)))
files.append(("cards.bin.gz", scale_cards(gz("cards.bin.gz"), int(float(c.get("scale", 1.0)) * 256))))
for plate in ("day", "dusk", "night"):
    files.append((f"{plate}.rgb.gz", rgb565(gz(f"{plate}.rgb.gz"))))
files.append(("lights.bin.gz", gz("lights.bin.gz")))
theme = dict(s, cards=dict(c, scale=1.0))
if not whole:
    theme["cards"].pop("scale3", None)
if not whole and c.get("scale3") and c["scale3"] != 1:
    print("note: cards.scale3 %s not applied (the three-digit copy needs room the MCU doesn't have)" % c["scale3"])
files.append(("theme.json", json.dumps(theme).encode()))
files.append(("app.json", (app_dir / "app.json").read_bytes()))
files.append(("countdown.conf", (ROOT / "apps/countdown/countdown.conf").read_bytes()))
if (app_dir / "defaults.conf").exists():
    files.append(("defaults.conf", (app_dir / "defaults.conf").read_bytes()))
for sp in app.get("settings") or []:                   # (a theme setting's choices from a file: its example)
    src = sp.get("options_from", "")
    if src:
        stem, _, ext = src.rpartition(".")
        ex = app_dir / f"{stem}_example.{ext}"
        if ex.exists():
            files.append((ex.name, ex.read_bytes()))
files.append(("ui.bin.gz", ui_subset()))
if whole:                                              # (with room for the screens: their examples; the map, its tiles apart)
    have = {name for name, _ in files}
    files += [(f.name, f.read_bytes()) for f in sorted([*app_dir.glob("*_example.json"), *app_dir.glob("map/map.json"), *app_dir.glob("map/sea.bin")])
              if f.name not in have]

# what goes in flash: the biggest of the read-only files that fit (the rest is read every frame, or written)
FLASH_OK = ("ui.bin.gz", "lights.bin.gz", "theme.json", "app.json", "countdown.conf", "defaults.conf")
flash_files, room = [], FLASH_PACK_MAX - 16 - 48 * 8 - 32 * 8
for name, data in sorted([f for f in files if f[0] in FLASH_OK or f[0].endswith("_example.json")], key=lambda f: -len(f[1])):
    if len(data) + 31 <= room:
        flash_files.append((name, data)); room -= (len(data) + 31) & ~31
files = [f for f in files if f not in flash_files]


def write_pack(files, path, limit):
    ENTRY = 48
    offset = (16 + ENTRY * len(files) + 31) & ~31
    entries, blobs = [], bytearray()
    for name, data in files:
        entries.append(struct.pack("<40sII", name.encode(), offset, len(data)))
        pad = ((len(data) + 31) & ~31) - len(data)
        blobs += data + b"\0" * pad
        offset += len(data) + pad
    header = b"VPK1" + struct.pack("<III", len(files), offset, 0) + b"".join(entries)
    header += b"\0" * (((len(header) + 31) & ~31) - len(header))
    pack = header + bytes(blobs)
    assert len(pack) == offset, (len(pack), offset)
    if len(pack) > limit:
        sys.exit(f"{path.name} is {len(pack)} bytes: more than the {limit} the firmware has room for")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(pack)
    print(f"{path}: {len(files)} files, {len(pack) / 1024:.0f} KB of {limit // 1024} (scene {scene_dir.relative_to(ROOT)})")
    for name, data in files:
        print(f"  {name:16s} {len(data):9d}")


if whole:
    write_pack(files + flash_files, out_path, 1 << 30)
else:
    write_pack(files, out_path, PACK_MAX)                # -> SDRAM, 0xD02C0000
    write_pack(flash_files, flash_path, FLASH_PACK_MAX)  # -> internal flash, 0x08040000
