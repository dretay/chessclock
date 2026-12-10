"""Automatic updates: once a night (started by `autoupdate loop`, the shell script beside this), the
catalog's updates for the installed apps and runtimes, and the base system's, installed without a tap.

  python3 autoupdate.py           check and update now (the loop runs it at night)
  python3 autoupdate.py --reach   0 if the catalog downloads and checks out (`autoupdate confirm`: a base
                                  update the night put in is kept only once it can still reach the catalog)

What it does, when the catalog has something newer:
- the app is stopped first (S99app stop: the 32 MB board has no room for an install beside it), the apps
  updated (catalog.update_apps), then the base system put in the other slot (catalog.install_base)
- then the board restarts (into the new base system; a base installed by hand and not restarted yet too),
  or, with no base system, the app starts again (on its new version)
- a base system update it installs is written to TRYING: at the next start `autoupdate confirm` (from
  S99app) keeps it only once it has reached the catalog, else restarts, and after three starts U-Boot goes
  back to the slot that worked. That version is then remembered (SKIP_BASE in STATE) and not tried again
  automatically (Get apps can still install it); a newer one is.
Nothing happens while the app isn't running (Settings or the picker open: they stopped it) or when
AUTO_UPDATE=off in device.conf (Get apps' Auto-update button). What it did: STATE ("result"), shown on
Get apps; its log: /apps/data/system/autoupdate.log.
"""
import json, os, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.environ.get("AUTOUPDATE_APPS", "/apps")
DATA = os.path.join(ROOT, "data")
APP_CTL = os.environ.get("AUTOUPDATE_APP_CTL", "/etc/init.d/S99app")
APP_PID = os.environ.get("AUTOUPDATE_APP_PID", "/var/run/app.pid")
REBOOT = os.environ.get("AUTOUPDATE_REBOOT", "reboot")


def _paths(data):
    d = os.path.join(data, "system")
    return os.path.join(d, "autoupdate.json"), os.path.join(d, "autoupdate.trying")


def read_conf(path):
    conf = {}
    try:
        for line in open(path):
            line = line.strip()
            if line and not line.startswith("#") and "=" in line:
                k, v = line.split("=", 1); conf[k.strip()] = v.strip()
    except OSError: pass
    return conf


def enabled(data=DATA):
    return read_conf(os.path.join(data, "device.conf")).get("AUTO_UPDATE", "on").lower() not in ("off", "0", "no")


def set_enabled(data, on):
    """AUTO_UPDATE in device.conf (the rest kept; safe against a power cut mid-write)."""
    path = os.path.join(data, "device.conf")
    try: lines = open(path).read().splitlines()
    except OSError: lines = []
    lines = [l for l in lines if l.split("=", 1)[0].strip() != "AUTO_UPDATE"] + ["AUTO_UPDATE=%s" % ("on" if on else "off")]
    with open(path + ".tmp", "w") as f: f.write("\n".join(lines) + "\n"); f.flush(); os.fsync(f.fileno())
    os.replace(path + ".tmp", path)


def load_state(data=DATA):
    try: return json.load(open(_paths(data)[0]))
    except (OSError, ValueError): return {}


def save_state(data, state):
    path = _paths(data)[0]
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path + ".tmp", "w") as f: json.dump(state, f, indent=1); f.flush(); os.fsync(f.fileno())
    os.replace(path + ".tmp", path)


def summary(data=DATA):
    """The last check, for Get apps: "Dec 6: updated Castle", or ""."""
    st = load_state(data)
    if not st.get("result"): return ""
    try: t = time.localtime(st["at"]); when = "%s %d" % (time.strftime("%b", t), t.tm_mday)
    except (KeyError, TypeError, ValueError, OverflowError): when = "Last check"
    return "%s: %s" % (when, st["result"])


def log(*a):
    print(time.strftime("%Y-%m-%d %H:%M:%S"), *a, flush=True)


def catalog_url(data):
    import catalog
    return read_conf(os.path.join(data, "device.conf")).get("CATALOG_URL") or catalog.DEFAULT_URL


def reach(data=DATA):
    import catalog
    try: catalog.load(catalog_url(data), os.path.join(data, "packages")); return 0
    except catalog.CatalogError as e: log("can't reach the catalog:", e); return 1


def app_running():
    try: pid = int(open(APP_PID).read().strip())
    except (OSError, ValueError): return False
    try: os.kill(pid, 0); return True
    except ProcessLookupError: return False
    except PermissionError: return True


def after_restart(state, data, slots):
    """A base system the last run installed (TRYING): kept (it's running and confirmed), or it didn't work
    (U-Boot went back: "failed"): then that version is skipped from now on. Returns a note, or None."""
    trying_path = _paths(data)[1]
    try: tried = open(trying_path).read().strip()
    except OSError: return None
    import catalog
    if not slots.get("running"): return None
    if slots.get("trying") == slots["running"]: return None          # (still being tried: confirm decides)
    if catalog.running_base() == tried:
        note = "base %s installed" % tried
    else:                                           # (U-Boot went back to the slot that worked)
        state["skip_base"] = tried
        note = "base %s didn't start: back on %s" % (tried, catalog.running_base() or "the one before")
    try: os.remove(trying_path)
    except OSError: pass
    return note


def run(data=DATA, root=ROOT):
    """One check: returns 0 (up to date, or updated), 1 (couldn't)."""
    import catalog
    state = load_state(data)
    slots = catalog.slots()
    notes = [n for n in [after_restart(state, data, slots)] if n]
    state["at"] = time.time()

    def finish(result, code):
        state["result"] = "; ".join(notes + [result]) if result else "; ".join(notes)
        save_state(data, state); log(state["result"])
        return code

    work = os.path.join(data, "packages")
    try: cat = catalog.load(catalog_url(data), work)
    except catalog.CatalogError as e: return finish("couldn't check: %s" % e, 1)
    apps = catalog.updatable(cat, root)
    base = catalog.base_entry(cat)
    bstat = catalog.base_status(base, slots) if base else None
    new_base = bstat == "Update" and base["version"] != state.get("skip_base")
    pending = bstat == "Restart"                    # (installed from Get apps, not restarted into yet)
    if bstat == "Update" and not new_base: log("base %s skipped: it didn't work last time" % base["version"])
    if not (apps or new_base or pending): return finish("up to date" if not notes else "", 0)
    if not app_running(): return finish("not now: the app was stopped (Settings open?)", 1)

    log("updating:", ", ".join([a.get("name", a["id"]) for a in apps] + (["base %s" % base["version"]] if new_base else [])
                               + (["a restart into the base system installed earlier"] if pending else [])))
    subprocess.run([APP_CTL, "stop"], stdin=subprocess.DEVNULL)
    restart = pending
    screen = Screen(root)
    try:
        if apps:
            screen.title = "Updating apps"
            def say(text): log(text); screen.show(text)
            done, failed = catalog.update_apps(cat, root, work, apps, progress=screen.progress, say=say)
        else: done, failed = [], []
        parts = ["updated " + ", ".join(done)] if done else []
        parts += ["couldn't update %s (%s)" % (n, why) for n, why in failed]
        if new_base:
            screen.title = "Installing a system update"
            def say(text):
                log(text); screen.show("Downloading the update" if text.startswith("Downloading") else "a few minutes: please don't unplug")
            try:
                catalog.install_base(base, work, progress=screen.progress, say=say)
                open(_paths(data)[1], "w").write(base["version"] + "\n")
                parts.append("base %s installed, restarting" % base["version"]); restart = True
            except catalog.CatalogError as e: parts.append("couldn't install base %s (%s)" % (base["version"], e))
        elif pending: parts.append("restarting into the base system installed earlier")
        code = finish(", ".join(parts), 1 if failed else 0)
    finally:
        if restart:
            screen.title = "Restarting"; screen.show("back in about a minute")
            os.sync(); subprocess.run([REBOOT])
        else:
            screen.close()
            subprocess.run([APP_CTL, "start"], stdin=subprocess.DEVNULL)
    return code


class Screen:
    """What the display shows while the app's stopped for an update, so the frame doesn't look stuck: the
    app's blurred background (Get apps' look), a message (title, and what's happening: "Downloading Cube
    school 40%") and the pulsing dots of "Starting" (splashanim) beneath it. Drawn with the system's
    library once the app has let go of the display; nothing at all without one (a desktop, the tests:
    VACATION_FB names a file there) or without a countdown app's scene to draw on (then just the dots)."""

    def __init__(self, root):
        self.fx = self.t = self.anim = None
        self.title, self.sub, self.shown_at = "Updating", "", 0.0
        fb = os.environ.get("VACATION_FB", "/dev/fb0")
        if not os.path.exists(fb): return
        try:
            import ctypes, picker, sysapps, vacation_layout as L
            from vacation_text import Text
            self.L, self.note = L, picker.note
            found = sysapps.installed(root)
            try: cur = open(os.path.join(root, "current")).read().strip()
            except OSError: cur = ""
            scenes = [picker.scene_of(d) for a, _, d in sorted(found, key=lambda a: a[0] != cur)]
            scene = next((s for s in scenes if s), None)
            if scene:
                fx = ctypes.CDLL(os.environ.get("VACATION_LIB", os.path.join(HERE, "fx", "libvacfx.so")))
                ui_dir = os.environ.get("VACATION_UI_DIR", os.path.join(HERE, "ui"))
                if fx.vfx_open(fb.encode(), scene.encode()) == 0:
                    rotated = sysapps.read_conf(os.path.join(root, "data", "device.conf")).get("ROTATE", "0").strip() == "1"
                    fx.vfx_rotate(int(rotated))                    # (the screen upside down: Display > Rotate screen)
                    if fx.vfx_ui_open(ui_dir.encode(), scene.encode()) == 0: self.fx, self.t = fx, Text(fx)
                    else: fx.vfx_close()
            self.show("one moment")
            # (after the background: the dots blend over what's under them when they start)
            dots = os.path.join(HERE, "splashanim")
            if os.access(dots, os.X_OK):
                self.anim = subprocess.Popen([dots, str(L.W // 2 - 22), str(L.H // 2 + 92), "3600"], stdin=subprocess.DEVNULL,
                                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        except Exception as e:                      # (the update goes on regardless)
            log("no progress on the screen: %s" % e)

    def show(self, sub):
        self.sub = sub
        if not self.fx: return
        try:
            L, fx = self.L, self.fx
            box = (L.W // 2 - 280, L.H // 2 - 60, L.W // 2 + 280, L.H // 2 + 60)
            fx.vfx_ui_bg(box[0] - 4, box[1] - 4, box[2] + 4, box[3] + 4, 150) if self.shown_at else fx.vfx_ui_bg(0, 0, L.W, L.H, 150)
            self.note(fx, self.t, self.title, sub)
            self.shown_at = time.monotonic()
        except Exception as e: log("screen: %s" % e); self.fx = None

    def progress(self, f):
        """A download's progress: the message with its percentage (at most twice a second: the drawing isn't free)."""
        if self.fx and time.monotonic() - self.shown_at >= 0.5:
            self.show("%s  %d%%" % (self.sub.split("  ")[0], round(f * 100)))

    def close(self):
        """Before the app starts again: the dots stopped, the display let go."""
        if self.anim:
            try: self.anim.terminate(); self.anim.wait(5)
            except Exception: pass
        if self.fx:
            try: self.fx.vfx_ui_close(); self.fx.vfx_close()
            except Exception: pass
        self.fx = self.anim = None


sys.path.insert(0, HERE)            # (the system package's modules: catalog, and the drawing for Screen)

if __name__ == "__main__":
    if "--reach" in sys.argv: sys.exit(reach())
    if not enabled(): log("off (AUTO_UPDATE=off)"); sys.exit(0)
    sys.exit(run())
