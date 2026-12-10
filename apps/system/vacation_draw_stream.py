"""Send the countdown's drawing calls to the desktop in bounded, ordered batches."""
import base64
import ctypes
import json
import os
import threading
import time
import zlib

LEASE = "/tmp/vacation-draw-lease"
PACKET = "/tmp/vacation-draw-packet"
LEASE_SECS = 20
MAX_PENDING = 256 * 1024
PRESENT = {"vfx_frame", "vfx_ui_flush", "vfx_fade"}
# i: int, p: asset directory, s: asset name, a/u: signed/unsigned int array.
COMMANDS = {
    "vfx_open": "pp", "vfx_close": "", "vfx_effects": "i", "vfx_dolphins": "iii",
    "vfx_fireflies": "iai", "vfx_mist": "iiiiii", "vfx_foam": "iaii", "vfx_water": "ii",
    "vfx_lights_on": "i", "vfx_twinkle_program": "aii", "vfx_scene": "iiiiiiiiiiiiiii",
    "vfx_cards_scale": "i", "vfx_cards_scale3": "i", "vfx_ambient": "iiiia",
    "vfx_smoke": "iaiiii", "vfx_smoke_behind": "ia", "vfx_lights_rate": "i",
    "vfx_dither": "i", "vfx_fade": "i", "vfx_demo": "i", "vfx_windows_hold": "i",
    "vfx_twinkle_pin": "i", "vfx_light": "iiiiii", "vfx_fireworks": "i",
    "vfx_fireworks_palette": "iiiui", "vfx_fireworks_gap": "iii",
    "vfx_days": "iii", "vfx_clock": "iiii", "vfx_banner": "i", "vfx_hold": "i",
    "vfx_frame": "i", "vfx_redraw": "", "vfx_rotate": "i",
    "vfx_ui_open": "pp", "vfx_ui_open_blank": "p", "vfx_ui_open_bg": "pps",
    "vfx_ui_bg_fill": "iiiii", "vfx_ui_bg_tile": "psiiii", "vfx_ui_bg_band": "iiiii",
    "vfx_ui_bake": "", "vfx_ui_bg": "iiiii", "vfx_ui_round": "iiiiiiiii",
    "vfx_ui_text": "iiiii", "vfx_ui_line": "iiiiiii", "vfx_ui_ring": "iiiiii",
    "vfx_ui_flush": "", "vfx_ui_close": "",
}
OPENS = {"vfx_open", "vfx_ui_open", "vfx_ui_open_blank", "vfx_ui_open_bg"}


def leased():
    try:
        return time.time() - os.stat(LEASE).st_mtime < LEASE_SECS
    except OSError:
        return False


class Recorder:
    def __init__(self, library):
        self.library = library
        self.session = "%x-%x" % (os.getpid(), time.monotonic_ns())
        self.sequence = 0
        self.pending = bytearray()
        self.enabled = True
        self.ready = 0
        self.failure = None
        self.cv = threading.Condition()
        threading.Thread(target=self.send, daemon=True).start()

    def __getattr__(self, name):
        fn = getattr(self.library, name)
        if name not in COMMANDS:
            return fn

        def call(*args):
            result = fn(*args)
            if self.enabled and (name not in OPENS or result == 0):
                with self.cv:
                    try:
                        self.record(name, args)
                    except (TypeError, ValueError):
                        self.failure = b"unsupported"
                        self.stop()
            return result

        setattr(self, name, call)
        return call

    def record(self, name, args):
        if name == "vfx_open":
            args = (b"", args[1])               # the receiver supplies its own framebuffer
        values = [os.fsdecode(arg) if kind in "ps" else list(arg) if kind in "au" else int(arg)
                  for kind, arg in zip(COMMANDS[name], args)]
        self.pending.extend(json.dumps([name, values], separators=(",", ":")).encode() + b"\n")
        if len(self.pending) > MAX_PENDING:
            self.failure = b"overflow"
            self.stop()
        elif name in PRESENT:
            self.ready = len(self.pending)
            self.cv.notify()

    def send(self):
        """Retry completed frames even when the UI is idle after a single redraw."""
        check_at = 0
        while True:
            with self.cv:
                self.cv.wait_for(lambda: self.ready or not self.enabled, timeout=1)
                now = time.monotonic()
                if now >= check_at:
                    check_at = now + 1
                    if not leased():
                        self.stop()
                if not self.enabled:
                    break
                if not self.ready:
                    continue
                if os.path.exists(PACKET):
                    self.cv.wait(timeout=0.01)
                    continue
                size = self.ready
                batch = self.pending[:size]
            # Keep the prefix in pending until publication succeeds. New draws append after it.
            payload = base64.b64encode(zlib.compress(batch, 1))
            published = self.publish(payload)
            with self.cv:
                if published and self.enabled:
                    del self.pending[:size]
                    self.ready -= size
                elif self.enabled:
                    self.cv.wait(timeout=0.01)
        if self.failure:
            self.publish(self.failure)

    def publish(self, payload):
        try:
            with open(PACKET + ".tmp", "wb") as f:
                f.write(b"DRAW1 %s %d\n" % (self.session.encode(), self.sequence))
                f.write(payload + b"\nDRAWEND\n")
            os.replace(PACKET + ".tmp", PACKET)
        except OSError:
            return False
        self.sequence += 1
        return True

    def stop(self):
        self.pending.clear()
        self.ready = 0
        self.enabled = False
        self.cv.notify()
