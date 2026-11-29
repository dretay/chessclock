"""Replay one device process's drawing stream with the host's renderer and assets."""
import ctypes
import json
import os
from pathlib import Path
import sys

APPS = Path(__file__).resolve().parents[2] / "apps"
sys.path.insert(0, str(APPS / "system"))
from vacation_draw_stream import COMMANDS, OPENS


def asset_dir(value):
    relative = Path(value).relative_to("/apps")
    path = (APPS / relative).resolve()
    if not path.is_relative_to(APPS) or not path.is_dir():
        raise ValueError("missing local assets for %s" % value)
    return os.fsencode(path)


def replay(library, framebuffer):
    fx = ctypes.CDLL(library)
    opened = False
    try:
        for line in sys.stdin.buffer:
            name, values = json.loads(line)
            signature = COMMANDS[name]
            if len(values) != len(signature) or (not opened and name != "vfx_open"):
                raise ValueError("invalid drawing command %s" % name)
            if name == "vfx_open":
                args = [os.fsencode(framebuffer), asset_dir(values[1])]
            else:
                args = []
                for kind, value in zip(signature, values):
                    if kind == "p":
                        value = asset_dir(value)
                    elif kind == "s":
                        if value != os.path.basename(value) or value in ("", ".", ".."):
                            raise ValueError("invalid asset name")
                        value = os.fsencode(value)
                    elif kind in "au":
                        item = ctypes.c_int if kind == "a" else ctypes.c_uint32
                        value = (item * len(value))(*value)
                    args.append(value)
            result = getattr(fx, name)(*args)
            if name in OPENS and result != 0:
                raise ValueError("%s failed for %s" % (name, values))
            if name == "vfx_open":
                opened = True
            elif name == "vfx_close":
                opened = False
    finally:
        if opened:
            fx.vfx_close()


if __name__ == "__main__":
    try:
        replay(*sys.argv[1:])
    except (KeyError, OSError, ValueError, TypeError) as exc:
        sys.exit("Software preview: %s" % exc)
