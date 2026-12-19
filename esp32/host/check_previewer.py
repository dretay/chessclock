"""The previewer's Remote (tools/preview/remote.py) with an ESP32-P4 frame: a stand-in for the frame here, answering as main/web.h
says. python host/check_previewer.py"""
import io
import json
import os
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from PIL import Image

log, state = [], {"app": "cruise", "n": 1, "color": (200, 30, 60), "down_until": 0}


class Frame(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def answer(self, code, body=b"", **headers):
        if time.time() < state["down_until"]:              # (restarting: no answer)
            self.close_connection = True
            return
        self.send_response(code)
        for k, v in headers.items():
            self.send_header(k.replace("_", "-"), v)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        path, _, q = self.path.partition("?")
        if path == "/status":
            return self.answer(200, json.dumps({"app": state["app"], "version": "0.1.0", "board": "esp32p4"}).encode())
        if q == str(state["n"]):
            return self.answer(204)
        b = io.BytesIO()
        Image.new("RGB", (800, 480), state["color"]).save(b, "JPEG", quality=85)
        self.answer(200, b.getvalue(), Content_Type="image/jpeg", Picture=str(state["n"]))

    def do_POST(self):
        body = self.rfile.read(int(self.headers["Content-Length"])).decode()
        kinds = {"/live": "application/x-remote-live", "/cgi-bin/touch": "application/x-remote-touch", "/app": "application/x-remote-app"}
        assert self.headers["Content-Type"] == kinds[self.path], self.path
        log.append((self.path, body))
        if self.path == "/app":
            if body not in ("cruise", "castle"):
                return self.answer(404)
            self.answer(200)
            state.update(app=body, n=1, color=(20, 90, 220), down_until=time.time() + 3)
            return
        self.answer(200)


server = ThreadingHTTPServer(("127.0.0.1", 0), Frame)
threading.Thread(target=server.serve_forever, daemon=True).start()
os.environ["CLOCK_SERIAL"] = "http://127.0.0.1:%d" % server.server_port
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../tools/preview"))
import remote  # noqa: E402

frames = []
r = remote.Remote(None, None)
r.on_frame = frames.append


def wait(what, ok, secs=12):
    end = time.time() + secs
    while not ok():
        if time.time() > end:
            sys.exit("previewer: FAILED: %s (%s; %s)" % (what, r.note, log[-4:]))
        time.sleep(0.02)
    print("previewer: %s: ok" % what)


def shows(color):
    return frames and all(abs(a - b) < 8 for a, b in zip(frames[-1][:3], color[::-1]))


r.set_mirror("hardware")
wait("the screen", lambda: shows((200, 30, 60)))
n = len(frames)
time.sleep(0.5)
assert len(frames) <= n + 1, "the same picture again and again"
state.update(n=2, color=(10, 200, 10))
wait("a change on it", lambda: shows((10, 200, 10)))
r.touch("down 400 240")
r.touch("up 400 240")
wait("a press", lambda: "".join(b for p, b in log if p == "/cgi-bin/touch") == "down 400 240\nup 400 240\n")
r.set(hour=21.5, stay=True)
r.fire("fireworks")
wait("the live controls", lambda: any(p == "/live" and json.loads(b).get("hour") == 21.5 and json.loads(b).get("fireworks", 0) > 1e12 and "still" not in json.loads(b) for p, b in log))
r.switch_app("pinball")
wait("an app it hasn't", lambda: "isn't in" in r.note)
r.switch_app("castle")
wait("another app, while it restarts", lambda: state["app"] == "castle" and shows((20, 90, 220)), 20)
wait("  the live controls again after", lambda: json.loads([b for p, b in log if p == "/live"][-1]).get("hour") == 21.5)
r.set_mirror("software")
wait("the software mode shows its screen too", lambda: shows((20, 90, 220)) and r.mirror == "software")
r.release()
wait("given back", lambda: json.loads([b for p, b in log if p == "/live"][-1]).get("hour", 1) is None)
