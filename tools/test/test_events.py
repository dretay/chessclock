#!/usr/bin/env -S uv run -q python
"""The message bus (package/eventbus) and its handlers, on the desktop: the program itself (what's kept,
waiting, listening, handlers in order and without overlap), then the board's own scripts with stand-ins for
the programs they run: which events lead to which. Needs a C compiler. Run by tools/test/check.py, or by itself.
"""
import os, shutil, subprocess, sys, tempfile, time

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OVERLAY = os.path.join(REPO, "board", "licheepi_nano", "rootfs-overlay")
failures = []


def expect(what, good, seen=""):
    print("%s  %-60s %s" % ("ok  " if good else "FAIL", what, "" if good else seen))
    if not good: failures.append(what)


def until(fn, secs=8):
    end = time.time() + secs
    while time.time() < end:
        if fn(): return True
        time.sleep(0.02)
    return bool(fn())


def read(path):
    try: return open(path).read()
    except OSError: return ""


def script(path, text):
    with open(path, "w") as f: f.write("#!/bin/sh\n" + text)
    os.chmod(path, 0o755)


def bus(tmp, env, ev):
    h, log = env["EVENT_HANDLERS"], os.path.join(tmp, "log")
    run = lambda *a, **k: subprocess.run([ev, *a], env=env, capture_output=True, text=True, timeout=20, **k)
    expect("get: nothing yet", run("get", "wifi").returncode == 1)
    expect("bad names refused", all(run("send", n).returncode == 2 for n in ("wifi", "../x.y", "a.b.c", ".a", "a.")))
    t = time.time(); r = run("wait", "net.up", "0.3")
    expect("wait: time's up", r.returncode == 1 and 0.25 < time.time() - t < 3)
    run("send", "wifi.connected", "iface=wlan0")
    expect("get: the last event, its values too", run("get", "wifi").stdout == "wifi.connected iface=wlan0\n")
    expect("wait: so already", run("wait", "wifi.connected", "5").returncode == 0)
    expect("wait: another state isn't it", run("wait", "wifi.conn", "0.1").returncode == 1)

    listeners = os.path.join(env["EVENT_RUN"], "listeners")
    w = subprocess.Popen([ev, "wait", "net.up", "15"], env=env)
    l = subprocess.Popen([ev, "listen", "wifi", "net"], env=env, stdout=subprocess.PIPE, text=True)
    dead = subprocess.Popen([ev, "listen"], env=env, stdout=subprocess.DEVNULL)
    until(lambda: len(os.listdir(listeners)) == 3); dead.kill(); dead.wait()
    first = l.stdout.readline()
    run("send", "time.synced"); run("send", "net.down"); run("send", "net.up", "ip=1.2.3.4")
    expect("wait: told when it happens", w.wait(10) == 0)
    expect("listen: how it is, then its topics' events", [first, l.stdout.readline(), l.stdout.readline()] ==
           ["wifi.connected iface=wlan0\n", "net.down\n", "net.up ip=1.2.3.4\n"])
    l.terminate(); l.wait()
    expect("listeners cleaned up, a killed one's too", os.listdir(listeners) == [], str(os.listdir(listeners)))

    # handlers: in order, one event at a time; a send doesn't wait, nor does a daemon a handler starts hold things up
    script(os.path.join(h, "10-a"), 'echo "a $*" >> %s; sleep 0.3; [ "$1" = x.one ] && "$EV" send x.two; sleep 30 & echo $! >> %s.pids; echo "a done" >> %s\n' % (log, log, log))
    script(os.path.join(h, "20-b"), 'echo "b $*" >> %s\n' % log)
    with open(os.path.join(h, "30-notrun"), "w") as f: f.write("#!/bin/sh\necho no >> %s\n" % log)
    t = time.time(); run("send", "x.one", "k=v w"); took = time.time() - t
    until(lambda: read(log).count("b ") == 2)
    expect("send doesn't wait for handlers", took < 0.25, "%.2f s" % took)
    expect("handlers in order, one event at a time", read(log).splitlines() ==
           ["a x.one k=v w", "a done", "b x.one k=v w", "a x.two", "a done", "b x.two"], read(log))
    for p in read(log + ".pids").split(): subprocess.run(["kill", p], capture_output=True)
    for f in os.listdir(h): os.unlink(os.path.join(h, f))


def board(tmp, env, ev):
    """The overlay's scripts, /var/run and /etc moved into tmp, the programs they run stand-ins that note it."""
    h, log, var = env["EVENT_HANDLERS"], os.path.join(tmp, "did"), os.path.join(tmp, "run")
    os.makedirs(var); bin_ = os.path.join(tmp, "bin")
    def put(src, dst):
        script(dst, read(os.path.join(OVERLAY, src)).split("\n", 1)[1].replace("/var/run", var).replace("/usr/sbin/", bin_ + "/").replace("/apps/data", tmp + "/data"))
    put("etc/events.d/10-dhcp", os.path.join(h, "10-dhcp")); put("etc/events.d/20-ntp", os.path.join(h, "20-ntp"))
    put("usr/sbin/wifi-event", bin_ + "/wifi-event"); put("usr/sbin/ntp-event", bin_ + "/ntp-event")
    put("usr/share/udhcpc/default.script.d/event", tmp + "/hook")
    for p in ("udhcpc", "ntpd", "killall"): script(bin_ + "/" + p, 'echo "%s $*" >> %s\n' % (p, log))
    script(bin_ + "/pidof", "[ -f %s/ntpd ]\n" % tmp)
    script(bin_ + "/ip", 'case "$*" in route) cat %s/route 2>/dev/null ;; *) cat %s/addr 2>/dev/null ;; esac\n' % (tmp, tmp))
    def did():
        time.sleep(0); subprocess.run([ev, "send", "test.done"], env=env)
        script(os.path.join(h, "99-mark"), '[ "$1" = test.mark ] && touch %s/mark\n' % tmp)
        subprocess.run([ev, "send", "test.mark"], env=env)          # (handlers run in turn: once it's here, the rest have)
        until(lambda: os.path.exists(tmp + "/mark")); time.sleep(0.3)
        out = read(log); open(log, "w").close()
        if os.path.exists(tmp + "/mark"): os.unlink(tmp + "/mark")
        return out
    write = lambda name, text: open(os.path.join(tmp, name), "w").write(text)
    get = lambda t: subprocess.run([ev, "get", t], env=env, capture_output=True, text=True).stdout.strip()
    sh = lambda *a, **k: subprocess.run(list(a), env={**env, **k})

    sh(bin_ + "/wifi-event", "wlan0", "CONNECTED"); d = did()
    expect("WiFi connects: DHCP starts, no ntpd yet", "udhcpc -b -S -i wlan0" in d and "ntpd" not in d, d)
    sh(tmp + "/hook", "bound", interface="wlan0", ip="10.0.0.5"); d = did()
    expect("an address: ntpd starts", "ntpd -S" in d and get("net") == "net.up iface=wlan0 ip=10.0.0.5 lease=new", d + get("net"))
    sh(tmp + "/hook", "renew", interface="wlan0", ip="10.0.0.5"); write("ntpd", ""); d = did()
    expect("renewed, the time not known: ntpd afresh", "ntpd -S" in d, d)
    sh(bin_ + "/ntp-event", "step"); expect("the time heard: time.synced", get("time") == "time.synced" and os.path.exists(var + "/ntp-synced"), get("time"))
    sh(tmp + "/hook", "renew", interface="wlan0", ip="10.0.0.5"); d = did()
    expect("renewed, the time known: ntpd left alone", "ntpd" not in d, d)

    dhcp = subprocess.Popen(["/bin/sh", "-c", "trap 'echo USR1 >> %s' USR1; echo >> %s/ready; while :; do sleep 0.05; done" % (log, tmp)])
    until(lambda: read(tmp + "/ready")); write("run/udhcpc.wlan0.pid", str(dhcp.pid)); write("addr", "    inet 10.0.0.5/24\n"); write("route", "default via 10.0.0.1 dev wlan0 \n")
    sh(bin_ + "/wifi-event", "wlan0", "DISCONNECTED"); did()
    expect("WiFi lost: net.down", get("net") == "net.down iface=wlan0", get("net"))
    sh(bin_ + "/wifi-event", "wlan0", "CONNECTED"); d = did()
    expect("WiFi back: the running udhcpc asks again", "USR1" in d and "udhcpc" not in d, d)
    sh(tmp + "/hook", "renew", interface="wlan0", ip="10.0.0.5"); did()
    write("route", "default via 10.0.0.1 dev wlan0 \ndefault via 10.0.1.1 dev eth0\n")
    sh(bin_ + "/wifi-event", "wlan0", "DISCONNECTED"); did()
    expect("WiFi lost, Ethernet there: still net.up", get("net").startswith("net.up"), get("net"))
    dhcp.kill(); dhcp.wait()
    sh(bin_ + "/ntp-event", "unsync"); expect("time servers gone: time.unsynced", get("time") == "time.unsynced", get("time"))

    os.environ["EVENT_RUN"] = env["EVENT_RUN"]; os.environ["VACATION_NTP_FILE"] = var + "/none"; os.environ["VACATION_WIFI_FAKE"] = "1"
    code = "import sys; sys.path.insert(0, %r); import vacation_settings as s; print(s.ntp_status())" % os.path.join(REPO, "apps", "system")
    status = lambda: subprocess.run([sys.executable, "-c", code], capture_output=True, text=True)
    r = status(); expect("Settings: a network, no time yet", r.stdout.strip() == "Network time: asking for the time", r.stdout + r.stderr[-300:])
    sh(ev, "send", "net.down"); sh(ev, "send", "wifi.disconnected")
    r = status(); expect("Settings: no WiFi yet", r.stdout.strip() == "Network time: waiting for WiFi", r.stdout + r.stderr[-300:])


def main():
    tmp = tempfile.mkdtemp(prefix="ev", dir="/tmp")             # (short: a socket's path has at most 104 characters)
    try:
        os.makedirs(tmp + "/bin"); os.makedirs(tmp + "/handlers"); ev = tmp + "/bin/event"
        subprocess.run([os.environ.get("CC", "cc"), "-O1", "-Wall", "-Wextra", "-Werror", "-o", ev, os.path.join(REPO, "package", "eventbus", "src", "event.c")], check=True)
        env = {**os.environ, "PATH": tmp + "/bin:" + os.environ["PATH"], "EV": ev, "EVENT_RUN": tmp + "/ev", "EVENT_HANDLERS": tmp + "/handlers"}
        bus(tmp, env, ev); board(tmp, env, ev)
    finally: shutil.rmtree(tmp, ignore_errors=True)
    if failures: print("%d failed" % len(failures)); sys.exit(1)


if __name__ == "__main__": main()
