#!/usr/bin/env python3
"""Pictures of Aquarium on a desktop, without the board: compiles fx/aquafx.c for this machine, runs
aquarium.py on simulated time (APP_SIM: no waiting), and saves the screen at the times asked.

    python3 apps/aquarium/tools/snap.py OUT_DIR 3 20.5 61 ...     # seconds into the run
    python3 apps/aquarium/tools/snap.py --c OUT_DIR 3 ...          # the C app (apps/aquarium/c/)
    APP_NOW=EPOCH (the time of day: night dims the tank)  APP_SEED=3  VACATION_TOUCH_SCRIPT=FILE (taps)
"""
import os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.dirname(HERE)
REPO = os.path.normpath(os.path.join(APP, "..", ".."))
args = sys.argv[1:]
native = args[:1] == ["--c"]
if native: args = args[1:]
out = args[0]; times = [float(t) for t in args[1:]]
os.makedirs(out, exist_ok=True)
if native:
    prog = subprocess.run([os.path.join(APP, "c", "build.sh")], check=True, capture_output=True, text=True).stdout.split()[-1]
lib = os.path.join(out, "libaquafx.dylib")
src = os.path.join(APP, "fx", "aquafx.c")
if not os.path.exists(lib) or any(os.path.getmtime(lib) < p.stat().st_mtime for p in os.scandir(os.path.dirname(src)) if p.name.endswith(".c")):
    subprocess.run(["cc", "-O2", "-Wall", "-shared", "-fPIC", "-o", lib, src], check=True)
fonts = os.environ.get("APP_FONTS") or os.path.join(REPO, "build", "preview", "fonts")
data = os.path.join(out, "data"); os.makedirs(data, exist_ok=True)

from PIL import Image
for t in times:
    fb = os.path.join(out, "fb.raw")
    if os.path.exists(fb): os.remove(fb)
    env = dict(os.environ, AQUA_FB=fb, AQUA_LIB=lib, APP_FONTS=fonts, APP_SIM=str(t), APP_DATA=data)
    subprocess.run([prog] if native else [sys.executable, os.path.join(APP, "aquarium.py")], env=env, check=True)
    img = Image.frombuffer("RGB", (800, 480), open(fb, "rb").read(), "raw", "BGRX", 0, 1)
    p = os.path.join(out, "t%06.1f.png" % t); img.save(p); print(p)
