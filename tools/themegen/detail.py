#!/usr/bin/env python3
"""A countdown app's scene, sharper on a screen bigger than 800x480: its detail at the ESP32-P4 panel's 1280x768.

    python3 tools/themegen/detail.py APP...             (work/APP/ and apps/APP/scenes/<its scene>/; all of them: --all)
    python3 tools/themegen/detail.py APP --sheet OUT    also a picture: the plates as they were, as they are now, the photo
    python3 tools/themegen/detail.py APP --cards        only the cards (below)

The scene engine draws at 800x480 everywhere (its effects, cards, water), and the panel shows that 1.6 times the size. This
is what's missing: the scene's day, dusk and night made again from its photo at the panel's size (photo_scene.py's way:
the same crop, grade, mask and skies), and how much brighter or darker each panel pixel is than the 800x480 plate shows,
scaled as the board scales it (esp32/main/frame.c). The board multiplies its panel pixels by that wherever the picture is
the plain background (not the water, cards, smoke...), in the plates' mix for the time of day.

detail.jpg, beside the scene's plates: 1280x768, red the day's, green the dusk's, blue the night's, 64 = as it is (0.5 to
2 times). Where the plate isn't what the photo makes (its stars, anything painted on it), there's none.

light.jpg: where the windows' light goes at that size (the engine adds it to whole 800x480 pixels: squares, enlarged).
Into the glass: where the photo is darker than the plate enlarged shows, out of the frames and rails, as much light in
all round about as before (64 = as it is, all three channels the same).

sharp.json: what they were all made from (sharp_stamp.py): esp32/tools/make_assets.py makes them again when the scene
changes, or leaves them out if it can't (no work/APP/).

cards.jpg and cards_a.png: the flip cards (scene_pack.py's, in the scene's card_style) twice the size, the ten one under
another, their colour (premultiplied: black where there's no card) and how much of each pixel is card. The board draws
them, shrunk to the size the cards are shown at, over the engine's own wherever the picture is still those."""
import gzip, json, os, sys
import numpy as np
from PIL import Image, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__)); REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE); import photo_scene as ps
W, H = 800, 480
PW, PH = 1280, 768                                     # the panel's picture (frame.h: 5 of the scene's pixels, 8 of its)
PLATES = ("day", "dusk", "night")
APPS = ("cruise", "castle", "epcot", "universal", "new-york-city", "backpacking")
K = 12                                                 # (darks: a ratio of nothing is noise)
LIGHT_POWER = 3                                        # (how firmly the light keeps to the glass)

# frame.c's scaling: panel pixel k of each eight comes from the five's pixel FROM[k] and the next, PART[k] 32nds of the way
FROM = np.array([0, 1, 2, 2, 3, 3, 4, 5]) - 1
PART = np.array([26, 14, 2, 22, 10, 30, 18, 6])


def scene_dir(app):
    conf = json.load(open(os.path.join(REPO, "apps", app, "app.json")))
    sc = conf.get("scene") or {}
    root = os.path.join(REPO, "apps", app, sc.get("dir", "scenes"))
    name = sc.get("default") or sorted(d for d in os.listdir(root) if os.path.isdir(os.path.join(root, d)))[0]
    return os.path.join(root, name)


def as_board(rgb):
    """What the board has of a plate: RGB565, spread back to 8 bits as the panel does."""
    q = rgb.astype(np.uint16)
    r, g, b = q[..., 0] >> 3, q[..., 1] >> 2, q[..., 2] >> 3
    return np.stack([r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2], -1).astype(np.float32)


def scaled(img):
    """An 800x480 picture (H, W, channels) at the panel's size, as frame.c scales it."""
    def axis(n):
        k = np.arange(n * 8 // 5)
        a = (k // 8) * 5 + FROM[k % 8]
        return np.clip(a, 0, n - 1), np.clip(a + 1, 0, n - 1), PART[k % 8] / 32.0
    x0, x1, fx = axis(W); y0, y1, fy = axis(H)
    rows = img[y0] * (1 - fy)[:, None, None] + img[y1] * fy[:, None, None]
    return rows[:, x0] * (1 - fx)[None, :, None] + rows[:, x1] * fx[None, :, None]


def lum(a): return a[..., 0] * 0.299 + a[..., 1] * 0.587 + a[..., 2] * 0.114


def plates_hi(app):
    """The scene's day, dusk and night at 1280x768, made as photo_scene.make makes them at 800x480; and how much of each
    pixel is the made-up sky of the dusk and night (0..1)."""
    work = os.path.join(HERE, "work", app)
    conf = json.load(open(os.path.join(work, "scene.json")))
    if conf.get("plates_fixed"): sys.exit(f"{app}: its plates were made by hand, not from its photo")
    full = Image.open(os.path.join(work, "photo.jpg")).convert("RGB")
    crop = tuple(conf["crop"]) if conf.get("crop") else None
    day = full.crop(ps.crop_box(full, crop)).resize((PW, PH), Image.LANCZOS)
    notsky = Image.open(os.path.join(work, "mask.png")).convert("L").resize((W, H))
    notsky = notsky.point(lambda v: 255 if v > 127 else 0).resize((PW, PH), Image.BILINEAR)
    sky = notsky.point(lambda v: 255 - v).filter(ImageFilter.GaussianBlur(1.5 * PW / W))
    hz = round(conf["horizon"] * PH / H)
    dusk = Image.composite(ps.sky_gradient(ps.DUSK_SKY, hz, (PW, PH)), ps.grade(day, 0, 1, hz), sky)
    night = Image.composite(ps.sky_gradient(ps.NIGHT_SKY, hz, (PW, PH)), ps.grade(day, 1, 0, hz), sky)
    return [np.asarray(p, np.float32) for p in (day, dusk, night)], np.asarray(sky, np.float32) / 255


def detail(app, sheet=None):
    sd = scene_dir(app)
    lo = [np.frombuffer(gzip.decompress(open(os.path.join(sd, f"{p}.rgb.gz"), "rb").read()), np.uint8).reshape(H, W, 3) for p in PLATES]
    hi, sky = plates_hi(app)
    maps, shown = [], []
    for name, l, h in zip(PLATES, lo, hi):
        # the same picture? (the photo at 800x480 as the plate was made, against the plate: stars, paint, a changed grade)
        ref = np.asarray(Image.fromarray(h.round().astype(np.uint8)).resize((W, H), Image.LANCZOS), np.float32)
        off = np.abs(lum(ref) - lum(l.astype(np.float32))) > 10
        near = np.asarray(Image.fromarray((off * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(5)), np.float32)
        same = 1 - np.asarray(Image.fromarray(near.astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.5)), np.float32) / 255
        up = scaled(l.astype(np.float32))         # (not as the board has it: the 16 bits' steps are the panel's either way)
        d = (lum(h) + K) / (lum(up) + K)
        d = 1 + (d - 1) * scaled(same[..., None])[..., 0]
        if name != "day": d = 1 + (d - 1) * (1 - sky)     # (a made-up sky has no detail: only the two sizes' rounding, as lines)
        maps.append(np.clip(d * 64, 32, 128))
        print(f"{app} {name}: {off.mean() * 100:.1f}% of it isn't the photo's; detail {np.abs(d - 1).mean() * 100:.1f}% on average")
        shown.append((up, np.clip(up * (np.clip(d, 0.5, 2))[..., None], 0, 255), h))
    # the light's map, from the day's photo: more of it where it's darker than the 800x480 shows (the glass), so much
    # less where it's lighter (frames, rails), the same in all round about (a 800x480 pixel's light, 1.6 of the panel's)
    def blur(a, r):                                       # (Gaussian, separable, edges repeated)
        k = np.exp(-0.5 * (np.arange(-int(3 * r + 1), int(3 * r + 1) + 1) / r) ** 2); k /= k.sum(); n = len(k) // 2
        a = np.pad(a, n, mode="edge")
        a = sum(w * a[:, i:i + a.shape[1] - 2 * n] for i, w in enumerate(k))
        return sum(w * a[i:i + a.shape[0] - 2 * n] for i, w in enumerate(k))
    dark = (lum(scaled(lo[0].astype(np.float32))) + K) / (blur(lum(hi[0]), 0.6) + K)
    shape = dark ** LIGHT_POWER
    shape = np.clip(shape / blur(shape, 1.4), 0.1, 3.5)
    lp = os.path.join(sd, "light.jpg")
    g = (shape * 64).round().clip(0, 255).astype(np.uint8)
    Image.fromarray(np.stack([g, g, g], -1)).save(lp, "JPEG", quality=92, subsampling=0, optimize=True)
    print(f"{lp}: {os.path.getsize(lp) // 1024} KB")
    out = os.path.join(sd, "detail.jpg")
    Image.fromarray(np.stack(maps, -1).round().astype(np.uint8)).save(out, "JPEG", quality=92, subsampling=0, optimize=True)
    print(f"{out}: {os.path.getsize(out) // 1024} KB")
    if sheet:
        rows = [np.concatenate([a, b, c], 1) for a, b, c in shown]
        Image.fromarray(np.concatenate(rows, 0).round().clip(0, 255).astype(np.uint8)).save(sheet)


def cards(app):
    import scene_pack
    conf = json.load(open(os.path.join(HERE, "work", app, "scene.json")))
    im = scene_pack.cards_hi(conf.get("card_style", "parchment"))
    a = im.getchannel("A")
    rgb = Image.composite(im.convert("RGB"), Image.new("RGB", im.size), a)          # (premultiplied: what's under a is 0)
    sd = scene_dir(app)
    rgb.save(os.path.join(sd, "cards.jpg"), "JPEG", quality=92, subsampling=0, optimize=True)
    a.save(os.path.join(sd, "cards_a.png"), optimize=True)
    print(f"{sd}/cards.jpg: {im.width}x{im.height}, {os.path.getsize(os.path.join(sd, 'cards.jpg')) // 1024} KB")


def main():
    a = sys.argv[1:]
    sheet, only_cards = None, "--cards" in a
    if "--sheet" in a: i = a.index("--sheet"); sheet = a[i + 1]; del a[i:i + 2]
    a = [x for x in a if x != "--cards"]
    apps = APPS if a == ["--all"] else a
    if not apps: sys.exit(__doc__)
    import sharp_stamp
    for app in apps:
        if not only_cards: detail(app, sheet)
        cards(app)
        if not only_cards: sharp_stamp.write(scene_dir(app))     # (what they're made from: make_assets.py checks it)


if __name__ == "__main__":
    main()
