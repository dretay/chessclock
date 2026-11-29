"""Fireworks palettes and MagicBand+ broadcasts through Linux Bluetooth management."""
import ctypes
import fcntl
import signal
import socket
import struct
import sys
import time


MGMT_HEADER = struct.Struct("<HHH")
AF_BLUETOOTH = 31
BTPROTO_HCI = 1
HCI_DEV_NONE = 0xFFFF
HCI_CHANNEL_CONTROL = 3
CONTROLLER = 0  # the ESP-Hosted controller, hci0
SET_POWERED = 0x0005
READ_ADVERTISING_FEATURES = 0x003D
REMOVE_ADVERTISING = 0x003F
SET_ADVERTISING_PARAMETERS = 0x0054
SET_ADVERTISING_DATA = 0x0055
ADV_TIMEOUT_AND_INTERVAL = (1 << 13) | (1 << 14)
ADV_INTERVAL_MIN = 0x20  # 20 ms in 0.625 ms slots
ADV_INTERVAL_MAX = 0x40  # 40 ms, as in esp32_magicband
BURSTS = 3
BURST_SECONDS = 3
GAP_SECONDS = 0.25
# One continuous advertising window per show slot. Leave a gap before the
# second slot and expire its advertisement at the end of the show.
SHOW_BROADCAST_SECONDS = {"opening": 34, "finale": 20}
PREVIEW_SECONDS = 2
# Timing byte decoded by the reference listener as 3 seconds, with no fade.
PREVIEW_TIMING = 0x02

# Each color pairs a MagicBand+ palette code with its on-screen RGB.
GOLD = (0x0F, 0xFFD278)
WHITE = (0x1B, 0xFFFFF0)
BLUE = (0x02, 0x8CC8FF)
LAVENDER = (0x06, 0xDCC2FF)
RED = (0x15, 0xFF4659)
GREEN = (0x19, 0xA0FF84)
PURPLE = (0x01, 0xDC96FF)
RAINBOW = (GOLD, RED, GREEN, BLUE, PURPLE)
CUES = {
    "opening": ((GOLD, WHITE), 2),
    "blue": ((BLUE, LAVENDER), 0),
    "red": ((RED, GOLD), 4),
    "finale": (RAINBOW, 7),
    "rainbow": (RAINBOW, 3),
}
# Shoopity ESP32 broadcaster's circle and red/blue crossfade commands.
ANIMATION_DATA = {
    "green-comet": bytes.fromhex("8301E90B0B0F0F5C5D48A5D14532B0"),
    "crossfade": bytes.fromhex("8301E100E911006F0F554258F44882D1460208D06500B0"),
}
SHOW_EFFECTS = {
    "opening": "Gold & white",
    "blue": "Blue & lavender",
    "red": "Red & gold",
    "rainbow": "Rainbow",
    "finale": "Rainbow finale",
    "green-comet": "Green Comet Chase",
    "crossfade": "Red/Blue Crossfade",
    "off": "Off",
}
SHOW_EFFECT_SETTINGS = {
    "FIREWORKS_BAND_OPENING": "opening",
    "FIREWORKS_BAND_FINALE": "finale",
}


def show_effects(conf):
    effects = []
    for key, default in SHOW_EFFECT_SETTINGS.items():
        effect = conf.get(key, default)
        if effect == "rainbow-cycle":
            effect = "crossfade"
        effects.append(effect if effect in SHOW_EFFECTS else default)
    return effects


def advertisement(cue, *, preview=False):
    """Wrap a MagicBand+ command in a legacy BLE advertisement."""
    manufacturer = ANIMATION_DATA.get(cue)
    if manufacturer is None:
        colors, vibration = CUES[cue]
        timing = 0x00 if len(colors) == 2 else 0x2E
        palette = bytes(0xA0 | colors[i % len(colors)][0] for i in range(5))
        manufacturer = b"\x83\x01\xe9\x09\x00" + bytes([timing, 0x0F]) + palette + bytes([0xB0 | vibration])
    if preview:
        timing_index = manufacturer.index(0xE9, 2) + 3
        manufacturer = manufacturer[:timing_index] + bytes([PREVIEW_TIMING]) + manufacturer[timing_index + 1:]
    return b"\x02\x01\x06" + bytes([len(manufacturer) + 1, 0xFF]) + manufacturer


def command(sock, opcode, parameters=b""):
    sock.sendall(MGMT_HEADER.pack(opcode, CONTROLLER, len(parameters)) + parameters)
    deadline = time.monotonic() + 5
    while True:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise TimeoutError("Bluetooth management command timed out")
        sock.settimeout(remaining)
        reply = sock.recv(4096)
        event, index, length = MGMT_HEADER.unpack_from(reply)
        if index == CONTROLLER and event in (1, 2) and length >= 3:
            response_opcode, status = struct.unpack_from("<HB", reply, MGMT_HEADER.size)
            if response_opcode == opcode:
                if status:
                    raise OSError(f"Bluetooth management command {opcode:#06x} returned {status:#04x}")
                return reply[MGMT_HEADER.size + 3:]


def broadcast(cue="rainbow", show_slot=None):
    preview = show_slot == "preview"
    data = advertisement(cue, preview=preview)
    # Let the kernel expire the instance if the preview process dies abruptly.
    duration = PREVIEW_SECONDS + 1 if preview else SHOW_BROADCAST_SECONDS.get(show_slot or cue)
    bursts = 1 if duration is not None else BURSTS
    duration = duration if duration is not None else BURST_SECONDS
    # Use Linux's constants directly so this also works when Python was
    # built without BlueZ headers.
    with socket.socket(AF_BLUETOOTH, socket.SOCK_RAW, BTPROTO_HCI) as sock:
        # Python's HCI bind exposes the device index only. Bind the Linux
        # sockaddr_hci directly to select HCI_CHANNEL_CONTROL (3).
        address = struct.pack("=HHH", AF_BLUETOOTH, HCI_DEV_NONE, HCI_CHANNEL_CONTROL)
        libc = ctypes.CDLL(None, use_errno=True)
        if libc.bind(sock.fileno(), address, len(address)) < 0:
            errno = ctypes.get_errno()
            raise OSError(errno, "binding Bluetooth management socket")
        command(sock, SET_POWERED, b"\x01")
        for burst in range(bursts):
            features = command(sock, READ_ADVERTISING_FEATURES)
            max_instances = features[6]
            occupied = features[8:]
            instance = next((i for i in range(1, max_instances + 1) if i not in occupied), None)
            if instance is None:
                raise OSError("Bluetooth has no free advertising instance")
            # These management commands can specify the interval while keeping
            # the on-air PDU legacy, as required by the original broadcaster.
            parameters = struct.pack("<BIHHIIb", instance, ADV_TIMEOUT_AND_INTERVAL,
                                     0, duration, ADV_INTERVAL_MIN, ADV_INTERVAL_MAX, 0)
            command(sock, SET_ADVERTISING_PARAMETERS, parameters)
            registered = False
            try:
                command(sock, SET_ADVERTISING_DATA, bytes([instance, len(data), 0]) + data)
                registered = True
                if preview:
                    print(f"MagicBand+: previewing {cue}", flush=True)
                    time.sleep(PREVIEW_SECONDS)
            finally:
                if preview or not registered:
                    command(sock, REMOVE_ADVERTISING, bytes([instance]))
            if preview:
                return
            if burst == 0:
                print(f"MagicBand+: started {cue} advertising", flush=True)
            if burst + 1 < bursts:
                time.sleep(duration + GAP_SECONDS)
        print(f"MagicBand+: registered {bursts} {cue} advertising window(s) of {duration}s")


def stop_preview(signum, frame):
    raise SystemExit(0)


if __name__ == "__main__":
    try:
        if len(sys.argv) == 3 and sys.argv[2] == "preview":
            signal.signal(signal.SIGTERM, stop_preview)
            # A rapid tap waits for the previous preview's advertisement to be removed.
            with open("/tmp/magicband-preview.lock", "a") as lock:
                fcntl.flock(lock, fcntl.LOCK_EX)
                broadcast(*sys.argv[1:])
        else:
            broadcast(*sys.argv[1:])
    except (OSError, IndexError, KeyError, struct.error) as error:
        print(f"MagicBand+: {error}", file=sys.stderr)
        sys.exit(1)
