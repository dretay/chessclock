"""The Python fetchers (the frame's), each page they get kept by its URL; run again, they read those. For comparing the C ones
(apps/countdown/c/fetch.c) on the same pages: tools/check_fetch.sh.

    python3 host/record.py TYPE APP OUT_DIR PAGES_DIR       (NOW: the time, seconds since 1970)"""
import hashlib
import os
import runpy
import sys
import time

sys.dont_write_bytecode = True
what, app, out, pages = sys.argv[1], sys.argv[2], *map(os.path.abspath, sys.argv[3:5])
apps = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../apps")
apps = os.path.normpath(apps)
os.makedirs(out, exist_ok=True)
os.makedirs(pages, exist_ok=True)
os.environ["APP_DATA"] = out
os.chdir(os.path.join(apps, app))
sys.path.insert(0, os.path.join(apps, "countdown"))
import fetchlib  # noqa: E402

real, pause, fetched = fetchlib.get, time.sleep, 0


def get(url, headers=None, **more):
    global fetched
    path = os.path.join(pages, hashlib.sha1(url.encode()).hexdigest())
    if not os.path.exists(path):
        if fetched:
            pause(4)                       # (as the fetchers do between pages)
        fetched += 1
        body = real(url, headers, **more)
        with open(path, "wb") as f:
            f.write(body)
    with open(path, "rb") as f:
        return f.read()


fetchlib.get = get
time.sleep = lambda secs: None
now = float(os.environ.get("NOW") or time.time())
time.time = lambda: now
sys.argv = [what, "--once"]
runpy.run_path(os.path.join(apps, "countdown", {"waits": "parks/waits.py", "weather": "weather/fetch.py", "ships": "ships/fetch.py"}[what]), run_name="__main__")
