"""The ESP32-P4 frame (esp32/) for the previewer's Controls: its screen, touches, the live controls and changing its app, over
the network (the web remote's server: esp32/main/web.h). remote.py uses it in place of the other boards' console when

    CLOCK_SERIAL=http://ADDRESS        or, without CLOCK_SERIAL and with no board on USB,
    ~/.config/licheepi-nano/esp32      has that address (esp_board.py http://ADDRESS writes it, when it answers)

Its address is on its WiFi page (Settings > Device > WiFi)."""
import http.client
import io
import json
import os
import sys
import urllib.parse

SAVED = os.path.expanduser("~/.config/licheepi-nano/esp32")


def address(others=False):
    """Where it is, or None; others: whether one of the other boards is plugged in (then only CLOCK_SERIAL counts)."""
    chosen = os.environ.get("CLOCK_SERIAL")
    if chosen:
        return chosen if chosen.startswith("http://") else None
    if others:
        return None
    try:
        return open(SAVED).read().strip() or None
    except OSError:
        return None


class EspBoard:
    def __init__(self, url):
        self.host = urllib.parse.urlsplit(url).netloc
        self.http, self.last = None, None            # (last: the number of the picture shown)
        self.status = json.loads(self.ask("GET", "/status")[1])
        if self.status.get("board") != "esp32p4":
            raise OSError("%s isn't an ESP32-P4 frame" % url)

    def ask(self, method, path, body=None, kind=None):
        """(the status, the body, the headers); a connection the board let go is made again, once."""
        for again in (True, False):
            if self.http is None:
                self.http = http.client.HTTPConnection(self.host, timeout=5)
            try:
                self.http.request(method, path, body, {"Content-Type": "application/x-remote-" + kind} if kind else {})
                r = self.http.getresponse()
                return r.status, r.read(), r.headers
            except (OSError, http.client.HTTPException):
                self.close()
                if not again:
                    raise

    def live(self, state):
        """live.json; not "still" (the mirror's, for boards whose screen is slow to send)."""
        body = json.dumps({k: v for k, v in state.items() if k != "still"}, separators=(",", ":"))
        return self.ask("POST", "/live", body.encode(), "live")[0] == 200

    def touch(self, lines):
        self.ask("POST", "/cgi-bin/touch", ("\n".join(lines) + "\n").encode(), "touch")

    def app(self, name):
        """Changes to that app (it restarts): False if it isn't in its firmware."""
        return self.ask("POST", "/app", name.encode(), "app")[0] == 200

    def picture(self, whole=False):
        """The screen as BGRX, 800x480; None: the same as the last."""
        status, body, headers = self.ask("GET", "/screen.jpg" + ("" if whole or self.last is None else "?" + self.last))
        if status == 204:
            return None
        if status != 200:
            raise OSError("no picture (HTTP %d)" % status)
        from PIL import Image
        self.last = headers.get("Picture")
        return Image.open(io.BytesIO(body)).convert("RGB").resize((800, 480)).tobytes("raw", "BGRX")

    def close(self):
        if self.http:
            self.http.close()
        self.http = None


if __name__ == "__main__":
    if len(sys.argv) != 2 or not sys.argv[1].startswith("http://"):
        sys.exit(__doc__)
    board = EspBoard(sys.argv[1])
    os.makedirs(os.path.dirname(SAVED), exist_ok=True)
    with open(SAVED, "w") as f:
        f.write(sys.argv[1].rstrip("/") + "\n")
    print("version %(version)s, showing %(app)s: the previewer's Remote uses it now" % board.status)
