#!/usr/bin/env python3
"""Pictures of Pinball Workshop on a desktop, without the board: compiles fx/pinballfx.c for this machine,
runs pinball.py on simulated time (APP_SIM: no waiting), and saves the screen at the times asked.

    python3 apps/pinball/tools/snap.py OUT_DIR 3 20.5 61 ...     # seconds into the run
    APP_THEME="Night Circus" (one theme)  APP_SEED=3  APP_NOW=EPOCH (the date: seasonal themes)
"""
import os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
REPO = os.path.normpath(os.path.join(APP, "..", ".."))
out = sys.argv[1]; times = [float(t) for t in sys.argv[2:]]
os.makedirs(out, exist_ok=True)
lib = os.path.join(out, "libpinballfx.dylib")
src = os.path.join(APP, "fx", "pinballfx.c")
sources = [os.path.join(folder, f) for folder in (os.path.dirname(src), os.path.join(REPO, "apps", "marbles", "fx"))
           for f in os.listdir(folder) if f.endswith((".c", ".h"))]
if not os.path.exists(lib) or os.path.getmtime(lib) < max(os.path.getmtime(p) for p in sources):
    subprocess.run(["cc", "-O2", "-Wall", "-shared", "-fPIC", "-o", lib, src], check=True)
fonts = os.environ.get("APP_FONTS") or os.path.join(REPO, "build", "preview", "fonts")
data = os.path.join(out, "data"); os.makedirs(data, exist_ok=True)

from PIL import Image
for t in times:
    fb = os.path.join(out, "fb.raw")
    if os.path.exists(fb): os.remove(fb)
    env = dict(os.environ, PINBALL_FB=fb, PINBALL_LIB=lib, APP_FONTS=fonts, APP_SIM=str(t), APP_DATA=data)
    subprocess.run([sys.executable, os.path.join(APP, "pinball.py")], env=env, check=True)
    img = Image.frombuffer("RGB", (800, 480), open(fb, "rb").read(), "raw", "BGRX", 0, 1)
    p = os.path.join(out, "t%06.1f.png" % t); img.save(p); print(p)
