#!/usr/bin/env python3
"""Pictures of the puzzle app on a desktop, without the board: compiles fx/cubefx.c for this machine,
runs cubes.py on simulated time (CUBES_SIM: no waiting), and saves the screen at the times asked.

    python3 apps/cubes/tools/snap.py OUT_DIR 3 20.5 61 ...     # seconds into the run
"""
import os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
REPO = os.path.normpath(os.path.join(APP, "..", ".."))
out = sys.argv[1]; times = [float(t) for t in sys.argv[2:]]
os.makedirs(out, exist_ok=True)
lib = os.path.join(out, "libcubefx.dylib")
src = os.path.join(APP, "fx", "cubefx.c")
if not os.path.exists(lib) or os.path.getmtime(lib) < os.path.getmtime(src):
    subprocess.run(["cc", "-O2", "-Wall", "-shared", "-fPIC", "-o", lib, src], check=True)
fonts = os.environ.get("CUBES_FONTS") or os.path.join(REPO, "build", "preview", "fonts")
from PIL import Image
for t in times:
    fb = os.path.join(out, "fb.raw")
    if os.path.exists(fb): os.remove(fb)
    env = dict(os.environ, CUBES_FB=fb, CUBES_LIB=lib, CUBES_FONTS=fonts, CUBES_SIM=str(t), CUBES_SEED=os.environ.get("CUBES_SEED", "7"),
               APP_DATA=os.path.join(out, "data"))
    subprocess.run([sys.executable, os.path.join(APP, "cubes.py")], env=env, check=True)
    raw = open(fb, "rb").read()
    img = Image.frombuffer("RGB", (800, 480), raw, "raw", "BGRX", 0, 1)
    p = os.path.join(out, "t%06.1f.png" % t); img.save(p); print(p)
