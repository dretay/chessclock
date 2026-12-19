"""The assets partition (main/assets.h): the countdown apps' scenes, the apps' pictures, and their icons.

    python3 tools/make_assets.py out.bin ROOM APP...     (tools/build.sh runs it)

The scenes are scene packs as the STM32's (stm32/tools/make_scene_pack.py --whole: RGB565 pictures, the cards at their
size), deflated: they're inflated into PSRAM when the app starts; their three big pictures apart, as JPEGs (half the size). A pack is made again only when its app's files,
or what makes it, changed. The cruise's map and the icons are JPEGs too.
Beside OUT it writes assets_id.h: which assets these are, for the firmware that goes with them."""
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
    return [packed(f"scene/{app}", bytes(pack)), *got]


# the apps' pictures, as kp_asset's names (kit/kit_port.h): the files they're built with elsewhere
ART = {"aquarium": "fx/lagoon.bin", "build": "fx/fleet.bin", "butterfly": "fx/garden.bin", "chess": "c/chess.bin",
       "origami": "fx/desk.bin", "tree": "fx/meadow.bin", "voxel": "fx/bench.bin"}
FILES = {"earth": ["*.rgb.gz", "*.idx.gz"], "planetarium": ["art/*"]}
PHOTOS = {"earth_day.rgb.gz": (1024, 512), "earth_night.rgb.gz": (1024, 512)}
DEFLATED, JPEG = 0, 1
TILE_QUALITY, PLATE_QUALITY, ICON_QUALITY = 86, 90, 92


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


with ThreadPoolExecutor(4) as pool:
    common_ui()
    files = [packed("ui/countdown", common_ui())] + [f for got in pool.map(make, ids) for f in got]
at = 48 + 56 * len(files)
head, data = b"", b""
for name, size, body, how in files:
    head += struct.pack("<40sIIII", name.encode(), at + len(data), len(body), size, how)
    data += body + bytes(-len(body) % 4)
total = at + len(data)
if total > room:
    sys.exit(f"the assets are {total} bytes: more than the {room} of their partition (partitions.csv)")
start, rest = struct.pack("<4sIII", b"ASF2", len(files), total, 0), head + data
ident = hashlib.sha512(start + rest).digest()[:32]
out.write_bytes(start + ident + rest)
line = f'#define ASSETS_ID "{ident.hex()}"\n'
header = out.parent / "assets_id.h"
if not header.exists() or header.read_text() != line:
    header.write_text(line)
print(f"{out}: {len(files)} assets, {total / 1048576:.1f} MB of {room / 1048576:.1f}")
