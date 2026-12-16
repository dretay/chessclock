#!/usr/bin/env python3
"""Pictures of Origami on a desktop, without the board: compiles fx/origamifx.c for this machine, runs
origami.py on simulated time (APP_SIM: no waiting), and saves the screen at the times asked.

    python3 apps/origami/tools/snap.py OUT_DIR 3 20.5 61 ...     # seconds into the run
    ORIGAMI_MODEL=dog ... (one model; else all, in turn)
"""
import os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
REPO = os.path.normpath(os.path.join(APP, "..", ".."))
out = sys.argv[1]; times = [float(t) for t in sys.argv[2:]]
os.makedirs(out, exist_ok=True)
lib = os.path.join(out, "liborigamifx.dylib")
src = os.path.join(APP, "fx", "origamifx.c")
if not os.path.exists(lib) or os.path.getmtime(lib) < max(os.path.getmtime(src), os.path.getmtime(src[:-1] + "h")):
    subprocess.run(["cc", "-O2", "-Wall", "-shared", "-fPIC", "-o", lib, src], check=True)
fonts = os.environ.get("APP_FONTS") or os.path.join(REPO, "build", "preview", "fonts")
data = os.path.join(out, "data"); os.makedirs(data, exist_ok=True)
with open(os.path.join(data, "origami.conf"), "w") as f: f.write("MODELS=%s\n" % os.environ.get("ORIGAMI_MODEL", "all"))
from PIL import Image
for t in times:
    fb = os.path.join(out, "fb.raw")
    if os.path.exists(fb): os.remove(fb)
    env = dict(os.environ, ORIGAMI_FB=fb, ORIGAMI_LIB=lib, APP_FONTS=fonts, APP_SIM=str(t), APP_DATA=data)
    subprocess.run([sys.executable, os.path.join(APP, "origami.py")], env=env, check=True)
    img = Image.frombuffer("RGB", (800, 480), open(fb, "rb").read(), "raw", "BGRX", 0, 1)
    p = os.path.join(out, "t%06.1f.png" % t); img.save(p); print(p)
