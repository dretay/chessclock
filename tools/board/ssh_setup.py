#!/usr/bin/env -S uv run -q python
"""Set up SSH to the board (board/licheepi_nano/rootfs-overlay/etc/init.d/S50dropbear: the Pis', and the
Nano's WiFi build), once: puts this Mac's public key in the board's authorized keys (/apps/data/system/ssh,
on the apps partition: kept across base updates) and says how to use it. Not needed for an image built
with this Mac's key in it (tools/build/build.sh's default).

SSH is on only while the board is in developer mode (Settings > Device > Developer, or `app unlock`).
Until a key is added, a Pi's root's initial password ("root") logs in (the Nano's root has none: its SSH
waits for a key); once one is, keys only: no passwords.

usage: ssh_setup.py ADDRESS [--key ~/.ssh/id_ed25519.pub]   a Pi, over the WiFi, with the initial password
                                                            (the address: Settings > WiFi)
       ssh_setup.py [--key ...]                             over the serial console (USB, the header UART)

Then, for any of the tools (deploy.py, run_on_board.py, the Remote, ...):
    CLOCK_SERIAL=ssh://root@ADDRESS tools/board/deploy.py ...
"""
import argparse
import os
import re
import subprocess
import sys

import boardlib

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("address", nargs="?", help="the board's address on the WiFi (Settings > WiFi)")
ap.add_argument("--key", help="the public key to allow (default: ~/.ssh/id_ed25519.pub, else id_rsa.pub)")
a = ap.parse_args()
if boardlib.SSH:
    sys.exit("run it over the serial console (unset CLOCK_SERIAL): SSH isn't set up yet")
key = a.key or next((p for p in (os.path.expanduser("~/.ssh/id_ed25519.pub"), os.path.expanduser("~/.ssh/id_rsa.pub"))
                     if os.path.exists(p)), None)
if not key or not os.path.exists(key):
    sys.exit("no public key (make one: ssh-keygen -t ed25519), or say which: --key PATH")
line = open(key).read().strip()
if not re.match(r"^(ssh-ed25519|ssh-rsa|ecdsa-sha2-\S+) [A-Za-z0-9+/=]+( .*)?$", line) or "\n" in line:
    sys.exit("%s doesn't look like one SSH public key" % key)
kind, blob = line.split()[:2]
line = "%s %s %s" % (kind, blob, "mac")          # (the key's comment left off: it's often an email address)

D = "/apps/data/system/ssh"


def how(addr):
    # remembered: the tools (and the previewer) use it by themselves when there's no cable
    os.makedirs(os.path.dirname(boardlib.SSH_TARGET_FILE), exist_ok=True)
    with open(boardlib.SSH_TARGET_FILE, "w") as f: f.write("root@%s\n" % addr)
    print("remembered (%s): the tools use it by themselves when there's no USB or CP2102 cable" % boardlib.SSH_TARGET_FILE)
    print("then:  ssh root@%s" % addr)
    print("       tools/board/deploy.py ..., the previewer's Remote (any of the tools)")


if a.address:
    # over SSH itself, with the initial password (asked for by ssh): the key in, unless it's there
    script = ("mkdir -p %s && chmod 700 %s && touch %s/authorized_keys && chmod 600 %s/authorized_keys && "
              "read -r k && if grep -qF \"%s\" %s/authorized_keys; then echo already; else echo \"$k\" >> %s/authorized_keys "
              "&& sync && echo added; fi" % (D, D, D, D, blob, D, D))
    print("the initial password, if it asks, is root")
    r = subprocess.run(["ssh", "-o", "StrictHostKeyChecking=accept-new", "-o", "ConnectTimeout=10",
                        "root@" + a.address, script], input=line + "\n", capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit("couldn't log in: %s(is the board in developer mode, on the WiFi, at %s?)" % (r.stderr.strip() + "\n" if r.stderr.strip() else "", a.address))
    print("this Mac's key (%s) was already allowed" % key if "already" in r.stdout else
          "allowed this Mac's key (%s): from now on keys only, the password no longer works" % key)
    how(a.address)
    sys.exit(0)

port = boardlib.open_port(timeout=0.2)
boardlib.login(port)
n = [0]


def sh(cmd, secs=15):
    n[0] += 1
    port.write(("%s; echo END-%d-$((40+2))\n" % (cmd, n[0])).encode())
    out = boardlib.read_until(port, ("END-%d-42\r\n" % n[0]).encode(), secs).decode("utf-8", "replace")
    return out.split("\n", 1)[-1].rsplit("END-", 1)[0].strip()   # (without the echoed command line)


if "dropbear" not in sh("ls /etc/init.d"):
    sys.exit("this board's system has no SSH (the Pis' and the Nano's WiFi build have it: a base update brings it)")
sh("mkdir -p %s && chmod 700 %s && touch %s/authorized_keys && chmod 600 %s/authorized_keys" % (D, D, D, D))
if blob in sh("cat %s/authorized_keys" % D):
    print("this Mac's key (%s) is already allowed" % key)
else:
    sh("echo '%s' >> %s/authorized_keys && sync" % (line, D))
    print("allowed this Mac's key (%s)" % key)
locked = "yes" in sh("[ -f /apps/data/locked ] && echo yes || echo no")
addr = re.search(r"inet (\d+\.\d+\.\d+\.\d+)", sh("ip -4 addr show wlan0 2>/dev/null"))
port.close()
if locked:
    print("the board isn't in developer mode, so SSH is off: Settings > Device > Developer (or `app unlock`)")
if not addr:
    print("the board isn't on the network yet (Settings > WiFi)")
else:
    how(addr.group(1))
