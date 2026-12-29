"""The assets partition (main/assets.h): the countdown apps' scenes, the apps' pictures, and their icons.

    python3 tools/make_assets.py out.bin ROOM APP...     (tools/build.sh runs it)

The scenes are scene packs as the STM32's (stm32/tools/make_scene_pack.py --whole: RGB565 pictures, the cards at their
size), deflated: they're inflated into PSRAM when the app starts; their three big pictures apart, as JPEGs (half the size). A pack is made again only when its app's files,
or what makes it, changed. The cruise's map and the icons are JPEGs too.
OUT has every app's (for the checks on the Mac, and a board flashed with them all); beside it, packs/APP.bin has one app's,
with every app's icon (the Apps page shows them all): only one app's pictures are on the board at a time, fetched when
another is chosen (main/packs.c). Beside OUT it writes assets_id.h: which assets these are, OUT's and each pack's, for the
firmware that goes with them."""
import functools
import gzip
import hashlib
import io
import json
import struct
import subprocess
import sys
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
MAKER = ROOT / "stm32/tools/make_scene_pack.py"
out, room, ids = Path(sys.argv[1]), int(sys.argv[2], 0), sys.argv[3:]
work = out.parent / "scenes"
work.mkdir(parents=True, exist_ok=True)


def scene(app):
    path = work / f"{app}.pack"
    needs = [MAKER, ROOT / "apps/countdown/countdown.conf", ROOT / "apps/system/ui/ui.bin.gz", *(ROOT / "apps/countdown/c").glob("*.c"),
             *(f for f in (ROOT / "apps" / app).rglob("*") if f.is_file() and "__pycache__" not in f.parts)]
    if not path.exists() or path.stat().st_mtime < max(f.stat().st_mtime for f in needs):
        r = subprocess.run([sys.executable, str(MAKER), str(ROOT / "apps" / app), str(path), "--whole"], capture_output=True, text=True)
        if r.returncode:
            path.unlink(missing_ok=True)
            sys.exit(f"{app}: {r.stdout}{r.stderr}")
    return path.read_bytes()


def entry(pack, want):
    for i in range(struct.unpack_from("<I", pack, 4)[0]):
        name, at, size = struct.unpack_from("<40sII", pack, 16 + 48 * i)
        if name.rstrip(b"\0").decode() == want:
            return bytes(pack[at:at + size])


@functools.cache
def common_ui():
    """The pre-drawn text of the first scene that isn't the ships' (that one has more)."""
    trips = [a for a in ids if "default" in json.loads((ROOT / "apps" / a / "app.json").read_text()).get("scene", {})]
    return entry(scene(next(a for a in trips if a != "cruise")), "ui.bin.gz")


def plates(app, pack):
    """A pack with its plates blanked (they deflate to nothing), and the plates as JPEGs from the scene's own."""
    manifest = json.loads((ROOT / "apps" / app / "app.json").read_text())["scene"]
    folder = ROOT / "apps" / app / manifest.get("dir", "scenes") / manifest["default"]
    pack, got = bytearray(pack), []
    for i in range(struct.unpack_from("<I", pack, 4)[0]):
        name, at, size = struct.unpack_from("<40sII", pack, 16 + 48 * i)
        name = name.rstrip(b"\0").decode()
        if name in ("day.rgb.gz", "dusk.rgb.gz", "night.rgb.gz"):
            assert size == 800 * 480 * 2
            pack[at:at + size] = bytes(size)
            got.append(jpeg(f"plate/{app}/{name.split('.')[0]}", 800, 480, gzip.decompress((folder / name).read_bytes()), PLATE_QUALITY, 0))
        if name == "ui.bin.gz" and bytes(pack[at:at + size]) == common_ui():      # (the same in most: once)
            pack[at:at + size] = bytes(size)
    if sharp_fresh(app, folder):                         # (made from another scene: worse than none)
        detail = folder / "detail.jpg"                       # (sharper on the panel: tools/themegen/detail.py, as it is)
        if detail.exists():
            got.append((f"detail/{app}", 1280 * 768 * 3, detail.read_bytes(), JPEG))
        light = folder / "light.jpg"                         # (and where its windows' light goes, at that size)
        if light.exists():
            got.append((f"light/{app}", 1280 * 768 * 3, light.read_bytes(), JPEG))
        cards, alpha = folder / "cards.jpg", folder / "cards_a.png"      # (its flip cards twice the size: their colour, how much is card)
        if cards.exists() and alpha.exists():
            a = Image.open(alpha).convert("L")
            got.append((f"cards/{app}", a.width * a.height * 3, cards.read_bytes(), JPEG))
            got.append(packed(f"cardsa/{app}", struct.pack("<HH", a.width, a.height // 20) + a.tobytes()))    # (a half's size first)
    hi = ROOT / "apps/system/ui/ui_hi.bin.gz"            # (its text 1.6 times the size: the panel's, for the pages drawn again there)
    if hi.exists():
        got.append(packed(f"uihi/{app}", ui_hi(entry(bytes(pack), "ui.bin.gz") if any(entry(bytes(pack), "ui.bin.gz")) else common_ui())))
    return [packed(f"scene/{app}", bytes(pack)), *got]


def sharp_fresh(app, folder):
    """Whether the app's sharper pictures (detail.py) are made from its scene as it is now: if not, made again (the photo's
    work folder is on this machine), or left out with a warning (the board then shows that app as the engine draws it)."""
    sys.path.insert(0, str(ROOT / "tools/themegen"))
    import sharp_stamp
    if sharp_stamp.fresh(str(folder)):
        return True
    if (ROOT / "tools/themegen/work" / app / "photo.jpg").exists():
        print(f"{app}: its scene changed since its sharper pictures were made: making them again (tools/themegen/detail.py)", file=sys.stderr)
        r = subprocess.run([sys.executable, str(ROOT / "tools/themegen/detail.py"), app], capture_output=True, text=True)
        if r.returncode == 0 and sharp_stamp.fresh(str(folder)):
            return True
        print(f"{app}: detail.py failed: {r.stderr.strip()[-300:]}", file=sys.stderr)
    print(f"WARNING: {app}: its sharper pictures (detail.jpg, light.jpg, cards) are older than its scene, and can't be made "
          f"again here (no tools/themegen/work/{app}/): left out, the board shows it as the engine draws it", file=sys.stderr)
    return False


def ui_images(blob):
    """A ui.bin's images: (name, its bytes) in order."""
    b = gzip.decompress(blob) if blob[:2] == b"\x1f\x8b" else blob
    n, o, out = struct.unpack_from("<H", b, 4)[0], 6, []
    for _ in range(n):
        w, h = struct.unpack_from("<HH", b, o + 64)
        out.append((b[o:o + 64].split(b"\0")[0].decode(), b[o:o + 74 + w * h])); o += 74 + w * h
    return out


def ui_hi(scene_ui):
    """ui_hi.bin.gz's images, those the scene's ui.bin has (the STM32's subset: the words its C uses)."""
    want = {name for name, _ in ui_images(scene_ui)}
    keep = [im for name, im in ui_images((ROOT / "apps/system/ui/ui_hi.bin.gz").read_bytes()) if name in want]
    return b"VUI1" + struct.pack("<H", len(keep)) + b"".join(keep)


# the apps' pictures, as kp_asset's names (kit/kit_port.h): the files they're built with elsewhere
ART = {"aquarium": "fx/lagoon.bin", "build": "fx/fleet.bin", "butterfly": "fx/garden.bin", "chess": "c/chess.bin",
       "origami": "fx/desk.bin", "tree": "fx/meadow.bin", "voxel": "fx/bench.bin"}
FILES = {"earth": ["*.rgb.gz", "*.idx.gz"], "planetarium": ["art/*"]}
PHOTOS = {"earth_day.rgb.gz": (1024, 512), "earth_night.rgb.gz": (1024, 512)}
DEFLATED, JPEG = 0, 1
TILE_QUALITY, PLATE_QUALITY, ICON_QUALITY = 86, 95, 92      # (the plates: 95, or the night's stars ring)


def packed(name, data):
    return name, len(data), zlib.compress(data, 9), DEFLATED


def jpeg(name, w, h, rgb, quality, subsampling):
    b = io.BytesIO()
    Image.frombytes("RGB", (w, h), rgb).save(b, "JPEG", quality=quality, subsampling=subsampling, optimize=True)
    return name, w * h * 3, b.getvalue(), JPEG


def tile(path, name):
    """A map tile, 256x256: a JPEG; its size is that of its RGB."""
    path_out = work / (name.replace("/", "_") + ".jpg")
    if not path_out.exists() or path_out.stat().st_mtime < path.stat().st_mtime:
        path_out.write_bytes(jpeg(name, 256, 256, gzip.decompress(path.read_bytes()), TILE_QUALITY, 2)[2])
    return name, 256 * 256 * 3, path_out.read_bytes(), JPEG


def make(app):
    folder = ROOT / "apps" / app
    manifest = json.loads((ROOT / "apps" / app / "app.json").read_text())
    got, done = [], []
    if manifest.get("runtime") == "countdown":
        done += plates(app, scene(app))
    icon = ROOT / "apps" / app / "icon.rgb.gz"
    if icon.exists():
        rgb = gzip.decompress(icon.read_bytes())
        if len(rgb) == 240 * 144 * 3:
            done.append(jpeg(f"icon/{app}", 240, 144, rgb, ICON_QUALITY, 0))
        else:
            print(f"{icon}: not 240x144, left out")
    if app in ART:
        got.append((f"art/{app}", (folder / ART[app]).read_bytes()))
    for pattern in FILES.get(app, ()):
        for f in sorted(folder.glob(pattern)):
            if f.name != "icon.rgb.gz":
                if f.name in PHOTOS:
                    done.append(jpeg(f"{app}/{f.name.removesuffix('.gz')}", *PHOTOS[f.name], gzip.decompress(f.read_bytes()), PLATE_QUALITY, 0))
                    continue
                got.append((f"{app}/{f.name.removesuffix('.gz')}", gzip.decompress(f.read_bytes()) if f.suffix == ".gz" else f.read_bytes()))
    return done + [packed(*g) for g in got] + [tile(f, f"{app}/{f.parent.name}/{f.name.split('.')[0]}") for f in sorted(folder.glob("map/tiles/*/*.rgb.gz"))]


def write(path, files):
    """The assets file (assets.h's format): its id."""
    at = 48 + 56 * len(files)
    head, data = b"", b""
    for name, size, body, how in files:
        head += struct.pack("<40sIIII", name.encode(), at + len(data), len(body), size, how)
        data += body + bytes(-len(body) % 4)
    start, rest = struct.pack("<4sIII", b"ASF2", len(files), at + len(data), 0), head + data
    ident = hashlib.sha512(start + rest).digest()[:32]
    path.write_bytes(start + ident + rest)
    return ident.hex()


with ThreadPoolExecutor(4) as pool:
    common_ui()
    each = dict(zip(ids, pool.map(make, ids)))
ui = packed("ui/countdown", common_ui())
icons = [f for app in ids for f in each[app] if f[0] == f"icon/{app}"]
everything = write(out, [ui] + [f for app in ids for f in each[app]])
(out.parent / "packs").mkdir(exist_ok=True)
lines, biggest = [], (0, "")
for app in ids:
    countdown = json.loads((ROOT / "apps" / app / "app.json").read_text()).get("runtime") == "countdown"
    files = ([ui] if countdown else []) + icons + [f for f in each[app] if not f[0].startswith("icon/")]
    path = out.parent / "packs" / f"{app}.bin"
    ident = write(path, files)
    size = path.stat().st_size
    if size > room:
        sys.exit(f"{app}'s pictures are {size} bytes: more than the {room} of their partition (partitions.csv)")
    biggest = max(biggest, (size, app))
    lines.append(f'    {{ "{app}", "{ident}", {size} }},')
text = (f'#define ASSETS_ID "{everything}"      /* all of them (OUT) */\n'
        "/* each app's, with every app's icon: only the chosen one's are on the board (packs.c) */\n"
        "static const struct { const char *app, *id; long size; } PACKS[] = {\n" + "\n".join(lines) + "\n};\n")
header = out.parent / "assets_id.h"
if not header.exists() or header.read_text() != text:
    header.write_text(text)
print(f"{out}: {sum(len(f) for f in each.values()) + 1} assets, {out.stat().st_size / 1048576:.1f} MB; one app's: at most "
      f"{biggest[0] / 1048576:.1f} MB ({biggest[1]}) of {room / 1048576:.1f}")
