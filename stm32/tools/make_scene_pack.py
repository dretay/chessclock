"""Pack a countdown app's scene for the STM32 cruise firmware (src/cruise/pack.h).

    uv run python stm32/tools/make_scene_pack.py [apps/cruise] [out.pack]

Takes the app's default scene (app.json scene.default) and writes one file to load into SDRAM with
tools/load_pack.sh. The files keep their Linux names so vacfx.c finds them as it always has, but nothing is
gzipped (the MCU has no zlib and no room for two copies):
  day/dusk/night.rgb.gz   RGB888 800x480 -> RGB565 little-endian (half the size: three fit in the 8 MB)
  cards.bin.gz            scaled to theme.json cards.scale here, exactly as vfx_cards_scale would, so the
                          firmware doesn't need room for a scaled copy
  mask, water, lights     as they are
  setup.bin               the vfx_* calls vacation.py makes from theme.json, in its order
  countdown.bin           the app's countdown: its labels, when it ends on the day, the trip's date, defaults
  theme.txt               the theme's own setting for Settings (app.json "settings": the cruise's ship...)
  ui.bin.gz               the Settings pages' pre-drawn text: the system's, cut to what the STM32's Settings shows
"""
import gzip
import json
import struct
import sys
import unicodedata
from pathlib import Path

W, H = 800, 480
ROOT = Path(__file__).resolve().parents[2]
app_dir = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else ROOT / "apps/cruise"
out_path = Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "stm32/build-cruise" / f"{app_dir.name}.pack"
flash_path = out_path.with_name(out_path.stem + "-flash.bin")      # (.bin: J-Link goes by the extension)
PACK_MAX, FLASH_PACK_MAX = 0xD06D4000 - 0xD0300000, 768 * 1024      # src/cruise/cruise_mem.h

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


# ---------------------------------------------------------------- setup.bin: vacation.py App.__init__'s calls
EFFECTS = {"water": 1, "wake": 2, "smoke": 4, "gulls": 8, "birds": 8, "dolphins": 16, "raft": 32, "twinkle": 64,
           "foam": 128, "fireflies": 256, "mist": 512}
calls = []


def call(cid, *args):
    calls.append(struct.pack("<ii", cid, len(args)) + struct.pack("<%di" % len(args), *[int(a) for a in args]))


if "effects" in s:
    call(1, sum(EFFECTS.get(e, 0) for e in s["effects"]))
do = s.get("dolphins") or {}
pt = (do.get("points") or [[-1, 0]])[0]
call(2, int(pt[0]), int(pt[1]), -1 if do.get("dir") == "left" else 1)
ff = s.get("fireflies") or {}
if ff.get("points"):
    xyr = [int(v) for p in ff["points"][:16] for v in (p[0], p[1], p[2] if len(p) > 2 else 30)]
    call(3, len(xyr) // 3, *xyr, int(float(ff.get("amount", 1.0)) * 256))
mi = s.get("mist") or {}
if len(mi.get("box") or []) == 4:
    call(4, *[int(v) for v in mi["box"]], int(float(mi.get("amount", 1.0)) * 256), 1 if mi.get("when") == "always" else 0)
fo = s.get("foam") or {}
if fo.get("points"):
    xyr = [int(v) for p in fo["points"][:16] for v in (p[0], p[1], p[2] if len(p) > 2 else 12)]
    call(5, len(xyr) // 3, *xyr, int(float(fo.get("amount", 1.0)) * 256),
         {"still": 0, "left": 1, "right": 2, "falling": 3, "toward": 4}.get(fo.get("flow", "still"), 0))
water = s.get("water") or {}
call(6, int(float(water.get("strength", 1.0)) * 256), int(float(water.get("speed", 1.0)) * 256))
call(7, int(float(s["lights_on"]) * 1000) if s.get("lights_on") is not None else -1)
show = s.get("show") or {}
prog = [int(v) for v in show.get("program", [])]
call(8, len(prog), *prog, int(float(show.get("secs", 12)) * 1000))
stacks = s.get("stacks", [[-50, -50], [-50, -50]])
call(9, s["horizon"], *stacks[0], *stacks[1], int(s.get("smoke_scale", 0.8) * 256), int(s.get("fireworks_scale", 0.85) * 256),
     *s.get("bow", [799, 479]), *s.get("stern", [0, 479]), c["center_x"], c["top"], c["gap"], c["label_gap"])
call(10, 256)                                         # (cards.bin is already at cards.scale)
if c.get("scale3") and c["scale3"] != 1:
    print("note: cards.scale3 %s not applied (the three-digit copy needs room the MCU doesn't have)" % c["scale3"])
call(11, 0)
tube = [v for p in s.get("tube", []) for v in p]
mast = s.get("mast", [-1, 0])
call(12, mast[0], mast[1], int(s.get("ambient_scale", 1.0) * 256), len(tube) // 2, *tube)
sm = s.get("smoke") or {}
if sm.get("points"):
    xy = [int(v) for p in sm["points"][:8] for v in p]
    rate = int(sm.get("rate", 4)); dense = float(sm.get("density", 1.2 + rate * 0.2))
    call(13, len(xy) // 2, *xy, int(float(sm.get("scale", 0.8)) * 256), int(float(sm.get("wind", 0)) * 256), rate, int(dense * 256))
bx = [int(v) for b in (sm.get("behind") or [])[:16] for v in b[:4]]
call(14, len(bx) // 4, *bx)

# ---------------------------------------------------------------- countdown.bin
cd = app.get("countdown", {})
hh, mm = (int(v) for v in cd.get("time", "16:00").split(":"))
conf = {}                                             # the runtime's defaults, then the app's (as on the board)
for path in (ROOT / "apps/countdown/countdown.conf", app_dir / "defaults.conf"):
    if path.exists():
        for line in path.read_text().splitlines():
            if "=" in line and not line.lstrip().startswith("#"):
                k, v = line.split("=", 1); conf[k.strip()] = v.strip()
trip = conf.get("TRIP_DATE") or conf.get("SAIL_DATE") or "2027-02-16"
y, m, d = (int(v) for v in trip.split("-"))
fw_mode = {"random": 0, "show": 1, "both": 2, "off": 3}.get(conf.get("FIREWORKS_MODE", "random"), 0)
sh_, sm_ = (int(v) for v in conf.get("FIREWORKS_SHOW_TIME", "21:00").split(":"))
countdown = struct.pack("<iiiiii32s32siiii", 2, 0 if s.get("fireworks", True) is False else 1, hh * 60 + mm, y, m, d,
                        cd.get("after", "Already sailed")[:31].encode(), cd.get("date_label", "Sail date")[:31].encode(),
                        fw_mode, int(conf.get("FIREWORKS_EVERY_MIN", "15")), sh_, sm_)


# ---------------------------------------------------------------- theme.txt (vacation_settings.py load_theme_setting)
SWAPS = {"\u2018": "'", "\u2019": "'", "\u201c": '"', "\u201d": '"', "\u2013": "-", "\u2014": "-", "\u2026": "...", "\u00a0": " ",
         "\u2122": "", "\u00ae": "", "\u00a9": ""}
def plain(t):
    t = unicodedata.normalize("NFKD", "".join(SWAPS.get(ch, ch) for ch in str(t)))
    return "".join(ch for ch in t if 32 <= ord(ch) < 127)
specs = app.get("settings") or []
theme_txt = ""
if specs:
    sp = specs[0]
    if "options" in sp: opts = list(sp["options"])
    else:
        src = sp.get("options_from", ""); stem, ext = src.rsplit(".", 1) if "." in src else (src, "")
        try: opts = sorted({r["name"] for r in json.loads((app_dir / f"{stem}_example.{ext}").read_text()).get("rides", [])})
        except (OSError, ValueError, KeyError): opts = []
    short = {plain(k): v for k, v in (app.get("short_names") or {}).items()}
    def opt_label(name):
        t = short.get(plain(name), plain(name)).strip('"'); strip = sp.get("strip", "")
        return t[len(strip):] if strip and t.startswith(strip) else t
    opts = sorted(opts, key=lambda n: opt_label(n).lower()) if "options" not in sp else opts
    cur = conf.get(sp["key"], "")
    if sp.get("type") != "many":
        cur = cur or sp.get("default") or (conf.get(sp["fallback"], "") if sp.get("fallback") else "")
    lines = [sp["key"], plain(sp.get("label", "")), plain(sp.get("note", "")), sp.get("type", "one"), cur]
    lines += ["%s\t%s" % (o, opt_label(o)) for o in opts[:64]]
    theme_txt = "\n".join(lines) + "\n"


# ---------------------------------------------------------------- ui.bin.gz: what the STM32's Settings draws
def ui_subset():
    b = gzip.decompress((ROOT / "apps/system/ui/ui.bin.gz").read_bytes())
    n = struct.unpack_from("<H", b, 4)[0]; o = 6; keep = []
    whole = {"title|Settings", "title|Fireworks", "title|Theme settings", "title|Device",
             "label|Today", "label|Schedule", "label|Random", "label|Show time", "label| days to go", "label| day to go",
             "label|Today's the day!", "label|Saved", "label|No changes",
             "small|date & time", "small|bursts", "small|nightly show", "small|back to the countdown", "small|Fireworks ›",
             "small|Theme ›", "small|Device ›", "small|Demo show", "small|Demo show on exit", "small|fireworks!",
             "small|Nothing to set for this theme", "label|Nothing to set for this theme", "label|Nothing to choose from yet",
             "arrow|up", "arrow|down"}
    for k in range(n):
        name = b[o:o + 64].split(b"\0")[0].decode(); w, h = struct.unpack_from("<HH", b, o + 64)
        end = o + 74 + w * h
        font, _, text = name.partition("|")
        if (name in whole or font in ("button", "value") or (font == "chip" and text not in [z for _, z in ZONES])
                or (font in ("small", "label") and len(text) == 1)):
            keep.append(b[o:end])
        o = end
    return b"VUI1" + struct.pack("<H", len(keep)) + b"".join(keep)
ZONES = [("", z) for z in ("US Eastern", "US Central", "US Mountain", "Arizona", "US Pacific", "Alaska", "Hawaii", "Atlantic",
                           "Puerto Rico", "Mexico City", "UTC", "London", "Paris", "Athens", "Dubai", "Shanghai", "Tokyo", "Sydney")]

# ---------------------------------------------------------------- the pack
# (the pack's last 80 KB is uncached, being next to the panel's buffer: the night plate's end goes there, read only
# when the light changes; what's read every frame goes first)
files = []
for opt in ("water.raw.gz", "twinkle.bin.gz"):
    if (scene_dir / opt).exists():
        files.append((opt, gz(opt)))
mask = "mask.raw.gz" if (scene_dir / "mask.raw.gz").exists() else "ship.raw.gz"
files.append((mask, gz(mask)))
for plate in ("day", "dusk", "night"):
    files.append((f"{plate}.rgb.gz", rgb565(gz(f"{plate}.rgb.gz"))))
files.append(("lights.bin.gz", gz("lights.bin.gz")))
files.append(("cards.bin.gz", scale_cards(gz("cards.bin.gz"), int(float(c.get("scale", 1.0)) * 256))))
files.append(("setup.bin", b"".join(calls)))
files.append(("countdown.bin", countdown))
files.append(("theme.txt", theme_txt.encode()))
files.append(("ui.bin.gz", ui_subset()))

# what goes in flash: the biggest of the read-only pictures that fit (the rest is read every frame, or small)
FLASH_OK = ("cards.bin.gz", "lights.bin.gz", "day.rgb.gz", "dusk.rgb.gz", "night.rgb.gz", "ui.bin.gz")
flash_files, room = [], FLASH_PACK_MAX - 16 - 48 * 4 - 32 * 4
for name, data in sorted([f for f in files if f[0] in FLASH_OK], key=lambda f: -len(f[1])):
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


write_pack(files, out_path, PACK_MAX)              # -> SDRAM, 0xD0300000
write_pack(flash_files, flash_path, FLASH_PACK_MAX)  # -> internal flash, 0x08040000
