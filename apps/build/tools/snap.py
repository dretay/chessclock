#!/usr/bin/env python3
"""Pictures of Construction site on a desktop, without the board: compiles fx/ for this machine, runs build.py on
simulated time (APP_SIM: no waiting), and saves the screen at the times asked.

    python3 apps/build/tools/snap.py OUT_DIR 3 20.5 61 ...     # seconds into the run
    APP_NOW=EPOCH (when it is: day or night)  APP_SEED=3 (the same each time)  BUILD_AT=0.5 (that far through the building, instead of APP_NOW)
"""
import os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
REPO = os.path.normpath(os.path.join(APP, "..", ".."))
out = sys.argv[1]; times = [float(t) for t in sys.argv[2:]]
os.makedirs(out, exist_ok=True)
lib = os.path.join(out, "libbuildfx.dylib")
src = os.path.join(APP, "fx", "buildfx.c")
if not os.path.exists(lib) or any(os.path.getmtime(lib) < os.path.getmtime(os.path.join(APP, "fx", f)) for f in os.listdir(os.path.join(APP, "fx")) if f.endswith((".c", ".h"))):
    subprocess.run(["cc", "-O2", "-Wall", "-shared", "-fPIC", "-o", lib, src], check=True)
fonts = os.environ.get("APP_FONTS") or os.path.join(REPO, "build", "preview", "fonts")
data = os.environ.get("SNAP_DATA") or os.path.join(out, "data"); os.makedirs(data, exist_ok=True)

from PIL import Image
for t in times:
    fb = os.path.join(out, "fb.raw")
    if os.path.exists(fb): os.remove(fb)
    env = dict(os.environ, BUILD_FB=fb, BUILD_LIB=lib, APP_FONTS=fonts, APP_SIM=str(t), APP_DATA=data)
    subprocess.run([sys.executable, os.path.join(APP, "build.py")], env=env, check=True)
    img = Image.frombuffer("RGB", (800, 480), open(fb, "rb").read(), "raw", "BGRX", 0, 1)
    p = os.path.join(out, "t%06.1f.png" % t); img.save(p); print(p)
