"""Shared helpers for talking to the board over its serial console.

The board's own USB serial port (its micro-USB port plugged into the Mac: Linux's USB serial
gadget, 0525:a4a7) is used when it's there: about 7x faster than UART0 at its fastest. Otherwise the CP2102 adapter on UART0. CLOCK_SERIAL picks a port by name instead (e.g.
/dev/ttyUSB0 on Linux), or ssh://root@ADDRESS: the board's shell over SSH, on its WiFi, while it's in
developer mode (tools/board/ssh_setup.py sets it up; docs/pi-zero-w.md). Without CLOCK_SERIAL, the USB
port, else the CP2102 if it's plugged in, else SSH to the board ssh_setup.py last set up (SSH_TARGET_FILE)."""
import fcntl
import os
import select
import subprocess
import termios
import time

import serial

UART = "/dev/cu.usbserial-0001"
GADGET = (0x0525, 0xA4A7)                 # Linux's USB serial gadget (g_serial, CDC ACM)


def board_usb_port():
    """The board's USB serial port, if it's plugged in (the /dev/cu. name, on macOS)."""
    try:
        from serial.tools import list_ports
    except ImportError:
        return None
    ports = sorted((p.device for p in list_ports.comports() if (p.vid, p.pid) == GADGET),
                   key=lambda d: "/cu." not in d)
    return ports[0] if ports else None


class SshPort:
    """The board's shell over SSH (CLOCK_SERIAL=ssh://root@ADDRESS), as much like a serial port as the tools
    need (read, write, in_waiting, reset_input_buffer, close): ssh -tt, so the board's end is a terminal as
    its consoles are (an echo, a prompt, stty for raw sends). No escape character (bytes sent are data), key
    logins only (BatchMode), and a board's key taken the first time (it's made on the board, the first time
    SSH starts there)."""

    def __init__(self, target, timeout=0.05):
        self.timeout = timeout
        self.proc = subprocess.Popen(["ssh", "-tt", "-e", "none", "-o", "BatchMode=yes", "-o", "StrictHostKeyChecking=accept-new",
                                      "-o", "ServerAliveInterval=10", "-o", "ServerAliveCountMax=6", "-o", "ConnectTimeout=20", "-o", "ConnectionAttempts=3", target],
                                     stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, bufsize=0)
        self.out, self.inp = self.proc.stdout.fileno(), self.proc.stdin.fileno()

    def read(self, n=1):
        if not select.select([self.out], [], [], self.timeout)[0]: return b""
        data = os.read(self.out, n)
        if not data and self.proc.poll() is not None:
            raise serial.SerialException("ssh to the board ended (status %s): is it in developer mode, and on the network?" % self.proc.returncode)
        return data

    def write(self, data):
        view = memoryview(data)
        while view:
            n = os.write(self.inp, view); view = view[n:]
        return len(data)

    @property
    def in_waiting(self):
        buf = bytearray(4)
        fcntl.ioctl(self.out, termios.FIONREAD, buf)
        return int.from_bytes(buf, "little")

    def reset_input_buffer(self):
        while select.select([self.out], [], [], 0)[0] and os.read(self.out, 65536): pass

    def flush(self):
        pass

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    def close(self):
        try: self.proc.stdin.close()
        except OSError: pass
        try: self.proc.wait(timeout=3)
        except subprocess.TimeoutExpired: self.proc.kill()


# the board ssh_setup.py last set up ("root@ADDRESS"): used when there's no cable
SSH_TARGET_FILE = os.path.expanduser("~/.config/licheepi-nano/board-ssh")


def saved_ssh():
    """ssh://root@ADDRESS for the board ssh_setup.py set up, or None."""
    try: t = open(SSH_TARGET_FILE).read().strip()
    except OSError: return None
    return "ssh://" + t if t else None


def find_port():
    """Where the board is now: CLOCK_SERIAL, else its USB port, the CP2102, SSH (saved_ssh), in that order;
    the CP2102's name when there's nothing (so the error names a port)."""
    return (os.environ.get("CLOCK_SERIAL") or board_usb_port() or (UART if os.path.exists(UART) else None)
            or saved_ssh() or UART)


USB_PORT = board_usb_port()
PORT = os.environ.get("CLOCK_SERIAL") or USB_PORT or (UART if os.path.exists(UART) else None) or saved_ssh() or UART
SSH = PORT.startswith("ssh://")
USB = PORT == USB_PORT or SSH                         # (fast: no baud rate, nothing to set; SSH holds the sender back itself)
BAUD = int(os.environ.get("CLOCK_BAUD", "115200"))   # UART0's own is 115200 (see fast_serial.py); USB ignores it


def open_port(timeout=0.05):
    if SSH:
        # (a lossy WiFi link: a connection that dies while it's being set up is tried again, up to 3 times)
        for attempt in range(3):
            port = SshPort(PORT[len("ssh://"):], timeout)
            try:
                port.write(b"\n")
                if b"# " in read_until(port, b"# ", 25): return port
            except serial.SerialException:
                pass
            port.close()
            if attempt < 2: print("(ssh to the board: no answer, trying again)", flush=True)
        raise serial.SerialException("ssh to %s: no shell after 3 tries: is it in developer mode, and on the network?" % PORT[len("ssh://"):])
    return serial.Serial(PORT, BAUD, timeout=timeout)


def read_until(port, marker, secs):
    """Read until marker (bytes) turns up or secs pass; returns what was read."""
    out = b""
    end = time.time() + secs
    while time.time() < end and marker not in out:
        out += port.read(65536)
    return out


def login(port):
    """Get to a root shell prompt, logging in (root/root) if needed."""
    port.write(b"\n")
    out = read_until(port, b"# ", 3)
    if b"# " in out:
        return
    if b"login:" not in out:
        port.write(b"\n")
        out = read_until(port, b"login:", 5)
    port.write(b"root\n")
    read_until(port, b"Password:", 5)
    port.write(b"root\n")
    if b"# " not in read_until(port, b"# ", 10):
        raise SystemExit("could not log in on %s" % PORT)
