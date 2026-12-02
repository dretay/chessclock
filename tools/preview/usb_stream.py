"""Runs on the device's USB console for one software preview session.

Forwards the countdown's drawing batches (vacation_draw_stream.py's packets) to the Mac. An app that
doesn't draw through the system package's library (the chess clock: Pillow, straight to the screen)
sends none, so for one of those it sends the screen itself instead, as the hardware preview does
(fbgrab-jpeg: "FBJPEG ..." blocks, or "FBSAME"), and says which it's doing ("DRAWAPP NAME draws|screen").
"""
import json
import os
import select
import subprocess
import sys
import time

packet = "/tmp/vacation-draw-packet"
lease = "/tmp/vacation-draw-lease"
live = "/tmp/countdown-live.json"
touch = "/tmp/remote-touch"
grabbers = ["/apps/system/fbgrab-jpeg", "/apps/system/fbgrab"]
deadline = time.monotonic() + 15
incoming = b""
app, draws, check_at, grab_at, full_at = None, True, 0.0, 0.0, 0.0


def current_app():
    """The app running now, and whether it draws through the library (a countdown app: its drawing comes as
    packets) rather than straight to the screen."""
    try:
        name = open("/apps/current").read().strip()
    except OSError:
        return None, True
    try:
        meta = json.load(open("/apps/%s/app.json" % name))
    except (OSError, ValueError):
        return name, True
    return name, meta.get("runtime") == "countdown"


print("DRAWREADY", flush=True)
while time.monotonic() < deadline:
    if select.select([0], [], [], 0.008)[0]:
        chunk = os.read(0, 4096)
        if not chunk:
            break
        incoming += chunk
        while b"\n" in incoming:
            line, incoming = incoming.split(b"\n", 1)
            if line == b"quit":
                sys.exit(0)
            if line == b"ping":
                os.utime(lease, None)
                deadline = time.monotonic() + 15
            elif line.startswith(b"state "):
                with open(live + ".tmp", "wb") as f:
                    f.write(line[6:])
                os.replace(live + ".tmp", live)
            elif line.startswith((b"down ", b"move ", b"up ")):
                with open(touch, "ab") as f:
                    if f.tell() > 65536:
                        f.truncate(0)
                    f.write(line + b"\n")
    now = time.monotonic()
    if now >= check_at:
        check_at = now + 1
        name, d = current_app()
        if (name, d) != (app, draws):
            app, draws = name, d
            full_at = 0.0                                   # (the first look at another app's screen: whole)
            print("DRAWAPP %s %s" % (app, "draws" if draws else "screen"), flush=True)
    if not draws:
        if now >= grab_at:
            grab_at = now + 0.25
            if now - full_at > 15:                          # (fbgrab says FBSAME for the picture it last sent: a
                full_at = now                               #  whole one now and then, in case that was elsewhere)
                try: os.unlink("/tmp/fbgrab.last")
                except OSError: pass
            for g in grabbers:
                if os.access(g, os.X_OK):
                    r = subprocess.run(["nice", "-n", "-15", g], capture_output=True)
                    if r.returncode == 0:
                        sys.stdout.buffer.write(r.stdout)
                        sys.stdout.buffer.flush()
                        break
        continue
    try:
        with open(packet, "rb") as f:
            data = f.read()
        os.unlink(packet)
    except FileNotFoundError:
        continue
    sys.stdout.buffer.write(data)
    sys.stdout.buffer.flush()
