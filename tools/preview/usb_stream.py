"""Runs on the device's USB console for one software preview session."""
import os
import select
import sys
import time

packet = "/tmp/vacation-draw-packet"
lease = "/tmp/vacation-draw-lease"
live = "/tmp/countdown-live.json"
touch = "/tmp/remote-touch"
deadline = time.monotonic() + 15
incoming = b""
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
    try:
        with open(packet, "rb") as f:
            data = f.read()
        os.unlink(packet)
    except FileNotFoundError:
        continue
    sys.stdout.buffer.write(data)
    sys.stdout.buffer.flush()
