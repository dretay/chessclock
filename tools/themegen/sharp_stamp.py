"""What a countdown app's sharper pictures for the ESP32-P4 (detail.py: detail.jpg, light.jpg, cards.jpg, cards_a.png) were
made from, so they're made again when that changes (esp32/tools/make_assets.py), not shipped stale: a new photo's scene
under the old one's detail, windows' light where the windows were, the old cards' style over the new.

sharp.json beside them: {"from": a hash of the scene's own files (its plates, lights, mask, theme...) and of the code that
draws them}. The photo's work folder (tools/themegen/work/APP/) isn't in git: what it makes is in the scene's files."""
import hashlib, json, os

HERE = os.path.dirname(os.path.abspath(__file__))
MADE = ("detail.jpg", "light.jpg", "cards.jpg", "cards_a.png", "sharp.json", "preview.png")
CODE = ("detail.py",)                                  # (the card style is in cards.bin.gz, the plates are files)


def stamp(scene_dir):
    h = hashlib.sha256()
    for name in sorted(os.listdir(scene_dir)):
        path = os.path.join(scene_dir, name)
        if name in MADE or not os.path.isfile(path): continue
        h.update(name.encode() + b"\0" + open(path, "rb").read())
    for name in CODE:
        h.update(name.encode() + b"\0" + open(os.path.join(HERE, name), "rb").read())
    return h.hexdigest()[:16]


def write(scene_dir):
    with open(os.path.join(scene_dir, "sharp.json"), "w") as f: json.dump({"from": stamp(scene_dir)}, f)


def fresh(scene_dir):
    """Whether they're there, and made from what the scene is now."""
    try: made = json.load(open(os.path.join(scene_dir, "sharp.json"))).get("from")
    except (OSError, ValueError): return False
    return made == stamp(scene_dir) and all(os.path.exists(os.path.join(scene_dir, n)) for n in MADE[:4])
