"""The previewer's Controls set to Device: the same live controls (time of day, fireworks, the nightly
show, birds, fireflies, the lights' pattern, stay on the scene) for the countdown running on the board, written over
its USB console into /tmp/countdown-live.json (in RAM: a reboot forgets it), which the countdown looks at a
few times a second (apps/countdown/vacation.py REMOTE_LIVE). No network, nothing listening on the board.

One-shot controls (fireworks, show, birds, fireflies) are times in ms: the countdown fires each when it's larger than
the last, so a new session never sets one off by itself. Leaving Device puts the board back as it was
(its own clock, its screens in turn, every pattern), one-shots aside.

Pushes are merged (a slider dragged sends the last place only); the port is let go after a few idle
seconds, so deploy.py and the other board tools can have it.

Hardware preview pulls framebuffer images with fbgrab and hands BGRX frames to on_frame. Software
preview pulls draw batches from the countdown and replays them on the Mac. Both use the board's console
(its USB port, the CP2102, or SSH over its WiFi: boardlib.find_port, looked for again each time it
connects) and forward touch events to /tmp/remote-touch. Touches take priority over the next capture.

The ESP32-P4 frame has no console like that: everything goes over the network (esp_board.py), the screen as JPEGs in both modes.
"""
import base64, json, os, re, subprocess, sys, threading, time, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "board"))
sys.path.insert(0, os.path.join(HERE, "..", "..", "apps", "system"))
from vacation_draw_stream import LEASE, PACKET, MAX_PENDING
import esp_board

LIVE = "/tmp/countdown-live.json"
# switching the device's app: as `app NAME` does, with the new app's splash (its picture, "Starting" and the
# pulsing dots, as at boot) put up between stopping the old one and starting it, so the screen says what's
# happening for the few seconds it takes (the countdown takes the dots down when it draws). Exit 3: not
# installed. (Here rather than only in the board's `app`: that's in the base system, which needs a reflash.)
SWITCH = ('( [ -x /apps/NAME/run ] || exit 3; UNCHANGED'
          '/etc/init.d/S99app stop >/dev/null 2>&1; AFTER_STOP'
          '( cd /apps/NAME && [ -r splash.sh ] && . ./splash.sh ) >/dev/null 2>&1; '
          'echo NAME > /apps/current.tmp && mv /apps/current.tmp /apps/current && sync; '
          '/etc/init.d/S99app start >/dev/null 2>&1 )')
IDLE_SECS = 4
POLL_SECS = {"hardware": 0.02, "software": 0.005}
REMOTE_TOUCH = "/tmp/remote-touch"
FBGRAB = "/apps/system/fbgrab"
FBGRAB_JPEG = "/apps/system/fbgrab-jpeg"          # (a JPEG, a fifth the size: when the base system has libjpeg)


class Remote:
    def __init__(self, library, framebuffer):
        self.state, self.dirty, self.note = {}, False, ""
        self.want_app = None                                                # (an app to switch the device to: `app NAME`)
        self.mirror, self.touches, self.on_frame = False, [], None          # (the window showing the device: Mirror above)
        self.streaming = False
        self.stream_buffer = bytearray()
        self.screen_app = None                 # (software preview of an app that sends no drawing: its screen instead)
        self.frame_arrivals = []
        self.library, self.framebuffer = library, framebuffer
        self.renderer, self.session, self.sequence = None, None, 0
        self.software_at = self.renew_at = 0
        self.restart = False
        self.grabber = FBGRAB_JPEG
        self.full_at = 0.0                     # (when a whole picture was last asked for, not "the same as before")
        self.cv = threading.Condition()
        self.port = None
        self.esp = None                                   # (an ESP32-P4 frame, instead of a port)
        self.via = "USB"                                  # (how it's connected, for the notes)
        threading.Thread(target=self.run, daemon=True).start()

    def set(self, **kw):
        with self.cv: self.state.update(kw); self.dirty = True; self.cv.notify()

    def switch_app(self, name):
        """The device to that app too (`app NAME`: now, and at every boot), if it's installed there."""
        if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9-]*", name): return
        with self.cv: self.want_app = name; self.dirty = True; self.cv.notify()

    def fire(self, key): self.set(**{key: int(time.time() * 1000)})

    def set_mirror(self, mode):
        """Change capture modes and stop any renderer before handing back the framebuffer."""
        with self.cv:
            if self.mirror == mode:
                return
            self.restart = mode == "software"
            self.mirror = mode
            self.state["still"] = mode == "hardware"
            self.stop_renderer()
            self.session, self.sequence = None, 0
            self.screen_app = None
            self.full_at = self.renew_at = 0
            self.software_at = time.monotonic()
            self.dirty = True
            self.cv.notify()

    def stop_renderer(self):
        if self.renderer is not None:
            self.renderer.kill()
            self.renderer.wait()
            try: self.renderer.stdin.close()
            except BrokenPipeError: pass
            self.renderer.stderr.close()
            self.renderer = None

    def touch(self, line):
        """A press from the window ("down X Y", "move X Y", "up X Y"), for the device."""
        p = line.split()
        if len(p) != 3 or p[0] not in ("down", "move", "up") or not all(v.isascii() and v.isdecimal() for v in p[1:]): return
        with self.cv:
            if p[0] == "move" and self.touches and self.touches[-1].startswith("move"): self.touches[-1] = line   # (the last place)
            else: self.touches.append(" ".join(p))
            self.cv.notify()

    def reset(self):
        """The board back to itself: its own clock, its screens in turn, every pattern; no mirror."""
        with self.cv:
            self.want_app = None
            self.touches.clear()
            self.set_mirror(False)
            self.set(hour=None, stay=False, pattern=-1)

    def run(self):
        while True:
            with self.cv:
                if not (self.dirty or self.touches):
                    self.cv.wait(POLL_SECS.get(self.mirror, IDLE_SECS))       # (mirroring: the next frame at once; a press wakes it)
                    if not (self.dirty or self.touches or self.mirror): self.close(); continue
                dirty, st, app, self.dirty, self.want_app = self.dirty, dict(self.state), self.want_app, False, None
                touches, self.touches = self.touches, []
                mode, restart, self.restart = self.mirror, self.restart, False
            if dirty: self.push(st, app, mode, restart)
            if touches: self.send_touches(touches)
            elif not dirty:
                if mode == "hardware": self.grab()
                elif mode == "software": self.grab_software()

    def connect(self):
        import boardlib, serial
        if self.port or self.esp: return True
        esp = esp_board.address(boardlib.board_usb_port() or os.path.exists(boardlib.UART))
        if esp:
            self.esp = esp_board.EspBoard(esp)
            self.via = "WiFi (%s)" % self.esp.host
            return True
        dev = boardlib.find_port()
        if dev.startswith("ssh://"):                        # (over the board's WiFi: tools/board/ssh_setup.py)
            self.port = boardlib.SshPort(dev[len("ssh://"):], timeout=0.02)
            self.via = "WiFi (%s)" % dev.split("@")[-1]
        elif os.path.exists(dev):
            self.port = serial.Serial(dev, boardlib.BAUD, timeout=0.02)
            self.via = "USB" if dev == boardlib.board_usb_port() else "serial"
        else:
            self.note = "No device: its USB port plugged into this Mac, or SSH over WiFi (tools/board/ssh_setup.py)"; return False
        boardlib.login(self.port)
        return True

    def send_touches(self, lines):
        try:
            if not self.connect(): return
            if self.esp: self.esp.touch(lines); return
            if self.streaming:
                self.port.write(("\n".join(lines) + "\n").encode())
                return
            args = " ".join("'%s'" % l for l in lines)                       # (only "down 12 34"-like lines: no ' in them)
            self.run_cmd("f=%s; [ -f $f ] && [ $(wc -c <$f) -gt 65536 ] && : >$f; printf '%%s\\n' %s >>$f" % (REMOTE_TOUCH, args))
        except (Exception, SystemExit) as e:
            self.close(); self.note = "The device: %s" % e

    def grab(self):
        """One look at the device's screen (fbgrab): to on_frame, unless it's the same as the last."""
        try:
            if not self.connect(): time.sleep(1); return
            if self.esp: self.grab_esp("hardware"); return
            # (ahead of the countdown's drawing: it takes most of the CPU, and fbgrab waited half its time for it)
            # (fbgrab answers FBSAME for the picture it last sent, perhaps to another session: the first one, and
            # one every 15 s, whole all the same)
            full = time.time() - self.full_at > 15
            if full: self.full_at = time.time()
            # (and the live controls touched, renewing "still": without it, the countdown moves again after a while)
            renew = "touch %s; " % LIVE if self.state.get("still") else ""
            status, out = self.run_out(renew + ("rm -f /tmp/fbgrab.last; " if full else "") + "nice -n -15 " + self.grabber, 15)
            if status == 127 or b"not found" in out or b"error while loading" in out:
                if self.grabber == FBGRAB_JPEG: self.grabber = FBGRAB; return   # (no libjpeg on the device yet: the bigger kind)
                self.note = "The device's system package is too old to show its screen: update it (Get apps, or Install)"; time.sleep(3); return
            if b"FBSAME" in out or status != 0: return
            if self.show_grab(out, "hardware"):
                self.note = "Hardware preview over %s · clicks and presses go to the device" % self.via
        except (Exception, SystemExit) as e:
            self.close(); self.note = "The device: %s" % e

    def grab_esp(self, mode):
        whole = time.time() - self.full_at > 15
        if whole: self.full_at = time.time()
        picture = self.esp.picture(whole)
        if picture is None: time.sleep(0.03); return
        with self.cv:
            if self.mirror != mode or not self.on_frame: return
            self.on_frame(picture)
        self.note = "The ESP32-P4's screen, over %s · clicks and presses go to the device" % self.via

    def push_esp(self, st, app):
        """The live controls, and the app; it answers again once it has restarted."""
        self.esp.live(st)
        if not app or app == self.esp.status.get("app"): return
        if not self.esp.app(app):
            self.note = "%s isn't in the ESP32-P4's firmware" % app
            return
        self.note = "Switching the device to %s…" % app
        host, self.esp = self.esp.host, None
        time.sleep(1.5)
        for left in range(20, -1, -1):
            try: self.esp = esp_board.EspBoard("http://" + host); break
            except (OSError, ValueError):
                if not left: raise
                time.sleep(1)
        self.full_at = 0
        self.esp.live(st)                                                # (it had them in memory)

    def show_grab(self, out, mode):
        """A picture of the device's screen (fbgrab's "FBGRAB/FBJPEG w h n", base64, "FBEND") to on_frame, while the
        window is mirroring in that mode. False if there wasn't a whole one."""
        i = max(out.find(b"FBGRAB "), out.find(b"FBJPEG ")); j = out.find(b"FBEND", i)
        if i < 0 or j < 0: return False
        head, body = out[i:j].split(b"\n", 1)
        kind = head.split()[0]
        w, h, n = (int(v) for v in head.split()[1:4])
        data = base64.b64decode(b"".join(body.split()))
        if len(data) != n: return False                                  # (a garbled read: the next one)
        from PIL import Image
        if kind == b"FBJPEG":
            import io; img = Image.open(io.BytesIO(data)).convert("RGB")
        else:
            img = Image.frombytes("RGB", (w, h), zlib.decompress(data), "raw", "BGR;16")
        img = img.resize((800, 480), Image.BILINEAR)
        with self.cv:
            if self.mirror != mode or not self.on_frame: return False
            self.on_frame(img.tobytes("raw", "BGRX"))
        return True

    def grab_software(self):
        """Read a batch of drawing calls and send it to the local renderer."""
        try:
            if not self.connect(): time.sleep(1); return
            if self.esp: self.grab_esp("software"); return
            now = time.monotonic()
            if not self.streaming:
                with open(os.path.join(HERE, "usb_stream.py"), "rb") as f:
                    script = base64.b64encode(f.read())
                for offset in range(0, len(script), 320):
                    redirect = ">" if offset == 0 else ">>"
                    chunk = script[offset:offset + 320].decode("ascii")
                    if self.run_cmd("printf %s '%s' %s /tmp/preview-usb.b64" % ("%s", chunk, redirect)) != 0:
                        raise OSError("USB helper transfer failed")
                self.stream_buffer.clear()
                self.port.write(b"base64 -d /tmp/preview-usb.b64 >/tmp/preview-usb.py && python3 -S /tmp/preview-usb.py; echo __DRAW\"\"EXIT\n")
                self.streaming = True
            if now >= self.renew_at:
                self.port.write(b"ping\n")
                self.renew_at = now + 2
            self.stream_buffer.extend(self.port.read(self.port.in_waiting or 1))
            with self.cv:
                if self.mirror != "software" or self.restart:
                    return
                if self.renderer and self.renderer.poll() is not None:
                    error = self.renderer.stderr.read().decode(errors="replace").strip()
                    self.stop_renderer()
                    self.note = error or "The software renderer exited. Select Local, then Remote Software to reconnect."
                # (an app that draws straight to the screen, the chess clock: pictures of it instead, as the
                # hardware preview shows; usb_stream.py says which with "DRAWAPP NAME draws|screen")
                for m in re.finditer(rb"DRAWAPP (\S+) (draws|screen)", self.stream_buffer):
                    self.screen_app = m.group(1).decode() if m.group(2) == b"screen" else None
                    if self.screen_app: self.stop_renderer(); self.session, self.sequence = None, 0
                while True:
                    i = max(self.stream_buffer.find(b"FBJPEG "), self.stream_buffer.find(b"FBGRAB "))
                    j = self.stream_buffer.find(b"FBEND", i) if i >= 0 else -1
                    if j < 0: break
                    block = bytes(self.stream_buffer[i:j + len(b"FBEND")])
                    del self.stream_buffer[i:j + len(b"FBEND")]
                    self.cv.release()
                    try: shown = self.show_grab(block, "software")
                    finally: self.cv.acquire()
                    if shown and self.screen_app:
                        self.note = "Software preview · %s draws straight to its screen: showing the screen itself" % self.screen_app
                self.stream_buffer[:] = re.sub(rb"DRAWAPP \S+ (?:draws|screen)\r?\n|FBSAME\r?\n", b"", self.stream_buffer)
                while True:
                    end = self.stream_buffer.find(b"\nDRAWEND")
                    if end < 0:
                        break
                    chunk = bytes(self.stream_buffer[:end + 1])
                    del self.stream_buffer[:end + len(b"\nDRAWEND")]
                    match = re.search(rb"(?:^|\n)DRAW1 ([0-9a-f-]+) ([0-9]+)\r?\n([^\r\n]+)\r?\n$", chunk)
                    if match:
                        self.replay_packet(*match.groups())
                if b"__DRAWEXIT" in self.stream_buffer or len(self.stream_buffer) > MAX_PENDING * 2:
                    raise ValueError("USB drawing session ended")
                if self.session is None and not self.screen_app and now - self.software_at > 12:
                    self.note = "Waiting for the device's drawing stream"
        except (Exception, SystemExit) as e:
            self.close()
            self.note = "Software preview: %s" % e

    def replay_packet(self, session, sequence, payload):
        sequence = int(sequence)
        if session != self.session:
            self.stop_renderer()
            self.frame_arrivals.clear()
            self.session, self.sequence = session, 0
            if sequence == 0:
                self.renderer = subprocess.Popen(
                    [sys.executable, os.path.join(HERE, "replay.py"), self.library, self.framebuffer],
                    stdin=subprocess.PIPE, stderr=subprocess.PIPE,
                )
        if payload == b"unsupported":
            self.stop_renderer()
            self.note = "The device sent an unsupported drawing command"
        elif payload == b"overflow" or sequence != self.sequence:
            self.stop_renderer()
            self.note = "Drawing stream fell behind. Select Local, then Remote Software to reconnect."
        elif self.renderer:
            decoder = zlib.decompressobj()
            data = decoder.decompress(base64.b64decode(payload, validate=True), MAX_PENDING + 1)
            if not decoder.eof or decoder.unused_data or len(data) > MAX_PENDING or not data.endswith(b"\n"):
                raise ValueError("invalid drawing batch")
            self.renderer.stdin.write(data)
            self.renderer.stdin.flush()
            self.sequence += 1
            now = time.monotonic()
            self.frame_arrivals.append((now, data.count(b'["vfx_frame",') + data.count(b'["vfx_ui_flush",')))
            self.frame_arrivals = [sample for sample in self.frame_arrivals if now - sample[0] <= 3]
            self.note = "Software preview"
            if len(self.frame_arrivals) >= 2:
                elapsed = now - self.frame_arrivals[0][0]
                frames = sum(count for _, count in self.frame_arrivals[1:])
                gaps = sorted(b[0] - a[0] for a, b in zip(self.frame_arrivals, self.frame_arrivals[1:]))
                self.note += " · %.1f frames/s received · %.0f ms p95 batch interval" % (
                    frames / elapsed, gaps[(95 * len(gaps) - 1) // 100] * 1000)


    def release(self, secs=4):
        """The preview quitting: the device back to itself (the scene moving again) before the port is let go."""
        self.reset()
        end = time.time() + secs
        while time.time() < end and (self.dirty or self.mirror): time.sleep(0.1)
        time.sleep(0.5)

    def end_stream(self):
        if self.streaming:
            self.port.write(b"quit\n")
            end = time.monotonic() + 4
            while b"__DRAWEXIT" not in self.stream_buffer:
                if time.monotonic() >= end:
                    raise TimeoutError("USB drawing session did not release the console")
                self.stream_buffer.extend(self.port.read(self.port.in_waiting or 1))
            self.streaming = False
            self.stream_buffer.clear()

    def close(self):
        self.streaming = False
        self.screen_app = None
        if self.port:
            try: self.port.close()
            except Exception: pass
            self.port = None
        if self.esp: self.esp.close(); self.esp = None

    def run_cmd(self, command, secs=5):
        """A shell command on the board: its exit status (None: no answer). Reads only until its end marker
        and that line's end (a slider's pushes come one after another)."""
        return self.run_out(command, secs)[0]

    def run_out(self, command, secs=5):
        """A shell command on the board: (its exit status or None, what it printed, with the echoed command)."""
        self.end_stream()
        p = self.port; p.reset_input_buffer()
        p.write(('%s; echo "__RM""DONE $?"\n' % command).encode())      # (split: the echoed command doesn't match)
        out, end = bytearray(), time.monotonic() + secs
        marker = b"__RMDONE "
        start = 0
        while time.monotonic() < end:
            # Block for the first byte, then drain what is ready without waiting to fill a large read.
            out.extend(p.read(min(p.in_waiting or 1, 65536)))
            i = out.find(marker, start)
            if i >= 0:
                if out.find(b"\n", i) >= 0:
                    try: return int(out[i + len(marker):].split()[0]), bytes(out[:i])
                    except (IndexError, ValueError): return None, bytes(out[:i])
                start = i
            else:
                start = max(0, len(out) - len(marker) + 1)
        return None, bytes(out)

    def push(self, st, app, mode, restart):
        try:
            if not self.connect():
                if restart:
                    with self.cv:
                        if self.mirror == mode:
                            self.want_app = self.want_app or app
                            self.restart = self.dirty = True
                    time.sleep(1)
                return
            if self.esp: self.push_esp(st, app); return
            js = json.dumps(st, separators=(",", ":"))
            if self.streaming and mode == "software" and not restart and not app:
                self.port.write(("state " + js + "\n").encode())
                return
            command = "printf '%%s' '%s' > %s.tmp && mv %s.tmp %s" % (js, LIVE, LIVE, LIVE)
            if mode != "software":
                command += " && rm -f %s %s %s.sending" % (LEASE, PACKET, PACKET)
            elif restart or app:
                command += " && touch %s" % LEASE
            if app:
                self.note = "Switching the device to %s…" % app
                unchanged = "" if restart else '[ "$(cat /apps/current 2>/dev/null)" = NAME ] && exit 0; '
                cleanup = "rm -f %s; " % PACKET if mode == "software" else ""
                switch = SWITCH.replace("UNCHANGED", unchanged).replace("AFTER_STOP", cleanup).replace("NAME", app)
                command += " && " + switch
            status = self.run_cmd(command, 40 if app else 5)
            if status == 3:
                self.note = "%s isn't installed on the device (Scene Builder: Install on the device)" % app
            elif status == 0:
                if mode != "software":
                    self.note = "On the device"
                elif app:
                    self.software_at = time.monotonic()
                    self.note = "Waiting for drawing commands…"
            else:
                self.note = "The device didn't take the preview controls"
        except (Exception, SystemExit) as e:
            self.close(); self.note = "The device: %s" % e
