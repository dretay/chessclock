#!/usr/bin/env -S uv run -q python
"""The app catalog (apps/system/catalog.py, Get apps in the picker) on the desktop, without GitHub: a
catalog of the countdown runtime and the castle, signed with a throwaway key and served from a local
web server; the board's code loads and checks it with modinstall, sees the castle as "Install",
installs it (its runtime first), then sees it "Installed"; a catalog changed after signing is refused.
Needs a C compiler, zlib and OpenSSL 3. Run by tools/test/check.py, or by itself.
"""
import functools, http.server, json, os, shutil, subprocess, sys, tempfile, threading

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "apps")); sys.path.insert(0, os.path.join(REPO, "apps", "system"))
import pack, layout
SRC = os.path.join(REPO, "package", "modinstall", "src")
failures = []


def expect(what, ok, detail=""):
    print("%s  %-46s %s" % ("ok  " if ok else "FAIL", what, detail))
    if not ok: failures.append(what)


def main():
    tmp = tempfile.mkdtemp(prefix="catalog-test-")
    try:
        mi = os.path.join(tmp, "modinstall")
        r = subprocess.run(["cc", "-Os", "-o", mi, "modinstall.c", "monocypher/monocypher.c", "monocypher/monocypher-ed25519.c", "-lz"],
                           cwd=SRC, capture_output=True, text=True)
        if r.returncode: print("FAIL  compiling modinstall:", r.stderr[-300:]); return 1
        key = os.path.join(tmp, "k.pem")
        subprocess.run([pack.OPENSSL, "genpkey", "-algorithm", "ed25519", "-out", key], check=True, capture_output=True)
        open(os.path.join(tmp, "trusted.keys"), "w").write(pack.public_key(key).hex() + " test\n")
        wrapper = os.path.join(tmp, "mi.sh")                     # (the board's modinstall, with the test's keys)
        open(wrapper, "w").write('#!/bin/sh\nexec "%s" --keys "%s" "$@"\n' % (mi, os.path.join(tmp, "trusted.keys")))
        os.chmod(wrapper, 0o755)
        os.environ["MODINSTALL"] = wrapper
        import catalog

        www = os.path.join(tmp, "www"); os.makedirs(www)
        class Quiet(http.server.SimpleHTTPRequestHandler):
            def log_message(self, *a): pass
        server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=www))
        threading.Thread(target=server.serve_forever, daemon=True).start()
        base = "http://127.0.0.1:%d/" % server.server_address[1]

        entries = []
        for n in ("system", "countdown", "castle"):
            tar = pack.pack(n, board=False)
            meta = layout.manifest(n)
            if n in ("system", "countdown"): meta["provides_api"] = int(open(os.path.join(REPO, "apps", n, "API")).read())
            dst = os.path.join(www, os.path.basename(tar)); shutil.copy(tar, dst); pack.sign(dst, meta, key)
            e = {"id": n, "name": meta["name"], "version": meta["version"], "api": meta.get("api", 1),
                 "url": base + os.path.basename(dst), "sig": base + os.path.basename(dst) + ".sig"}
            if meta.get("runtime"): e["runtime"] = meta["runtime"]
            if meta.get("kind"): e["kind"] = meta["kind"]
            entries.append(e)
        cpath = os.path.join(www, "catalog.json")
        json.dump({"apps": entries}, open(cpath, "w"), indent=1)
        pack.sign(cpath, {"id": "catalog", "name": "App catalog", "version": "2026.11.24", "api": 0}, key)

        root = os.path.join(tmp, "apps"); os.makedirs(os.path.join(root, "data"))
        work = os.path.join(root, "data", "packages")
        cat = catalog.load(base + "catalog.json", work)
        expect("loads the signed catalog", len(cat.get("apps", [])) == 3, "%d apps" % len(cat.get("apps", [])))
        castle = next(e for e in cat["apps"] if e["id"] == "castle")
        expect("the castle: Install", catalog.status(castle, root) == "Install", catalog.status(castle, root))
        seen = []
        out = catalog.install(castle, cat, root, work, progress=lambda f: seen.append(f), say=lambda s: seen.append(s))
        expect("installs it, the runtimes first", os.path.isdir(os.path.join(root, "system")) and os.path.isdir(os.path.join(root, "countdown")) and os.path.isdir(os.path.join(root, "castle")), out)
        expect("  with progress", any(isinstance(s, float) for s in seen) and "Installing Magic Kingdom" in seen)
        expect("  and cleans up the downloads", not [f for f in os.listdir(work) if f.endswith(".tar.gz")])
        expect("the castle: Installed", catalog.status(castle, root) == "Installed", catalog.status(castle, root))
        r = subprocess.run([wrapper, "--verify-installed", os.path.join(root, "castle")], capture_output=True, text=True)
        expect("  and it's signed (--verify-installed)", r.returncode == 0, r.stdout.strip())

        # ---- a base system update in the same catalog (publish.py --base beside apps): the board's slots are
        # a stand-in bootslot whose install runs the real modinstall --base onto a file for slot B
        images = os.path.join(tmp, "images"); os.makedirs(images)
        image = bytes((i * 31 + i // 512) & 0xff for i in range(2 << 20))
        open(os.path.join(images, "rootfs.ext4"), "wb").write(image)
        open(os.path.join(images, "base-version"), "w").write("2025.02.20.3\n")
        vfile = os.path.join(tmp, "base-version"); open(vfile, "w").write("2025.02.20.2\n")
        slot_b, state = os.path.join(tmp, "slot-b.img"), os.path.join(tmp, "slots")
        open(slot_b, "wb").write(b"\0" * (4 << 20)); open(state, "w").write("running: a\nworks: a\n")
        fake = os.path.join(tmp, "bootslot")
        open(fake, "w").write('#!/bin/sh\ncase "$1" in\n'
                              ' status) cat "%s" ;;\n'
                              ' install) "%s" --version-file "%s" --base --target "%s" "$2" || exit 1; echo "trying: b" >> "%s"; echo "slot b is tried at the next start" ;;\n'
                              ' clear-failed) grep -v failed "%s" > "%s.t"; mv "%s.t" "%s" ;;\nesac\n'
                              % (state, wrapper, vfile, slot_b, state, state, state, state, state))
        os.chmod(fake, 0o755)
        catalog.BOOTSLOT, catalog.BASE_VERSION = fake, vfile
        pkg, sig = pack.pack_base(images, key, out_dir=www)
        data = json.load(open(cpath))
        data["base"] = {"version": "2025.02.20.3", "board": pack.BOARD, "size": os.path.getsize(pkg),
                        "url": base + os.path.basename(pkg), "sig": base + os.path.basename(sig)}
        json.dump(data, open(cpath, "w"), indent=1)
        pack.sign(cpath, {"id": "catalog", "name": "App catalog", "version": "2026.11.25", "api": 0}, key)
        cat = catalog.load(base + "catalog.json", work)
        b = catalog.base_entry(cat)
        expect("base: the catalog has apps and a base update", b is not None and len(cat["apps"]) == 3, b and b["version"])
        expect("base: Update (newer than the running one)", catalog.base_status(b) == "Update", catalog.base_status(b))
        expect("base: none on a card without slots", catalog.base_status(b, {}) is None)
        expect("base: another board's is ignored", catalog.base_entry(dict(cat, base=dict(b, board="orangepi"))) is None)
        pi = dict(b, board="pi0w", version="2025.02.20.9")
        expect("base: each board's from \"bases\"", catalog.base_entry(dict(cat, bases={"pi0w": pi, "licheepi-nano": b})) == b)
        nano, catalog.BOARD = catalog.BOARD, "pi0w"
        try:
            expect("  the Pi's on a Pi", catalog.base_entry(dict(cat, bases={"pi0w": pi, "licheepi-nano": b})) == pi)
            expect("  and not the Nano's \"base\"", catalog.base_entry(cat) is None)
            expect("apps: a Pi isn't offered the Nano's compiled ones", not catalog.for_this_board({"id": "system"})
                   and catalog.for_this_board({"id": "castle"}) and catalog.for_this_board({"id": "system", "board": "pi0w"}))
            expect("  nor Cube school's (compiled), nor one publish.py marked", not catalog.for_this_board({"id": "cubes"})
                   and not catalog.for_this_board({"id": "newapp", "board": "licheepi-nano"}))
        finally:
            catalog.BOARD = nano
        # ---- an app with compiled code in it, published for each board (publish.py): each board takes its own
        import publish
        nano_sys = dict(next(e for e in cat["apps"] if e["id"] == "system"), board="licheepi-nano")
        pi_sys = dict(nano_sys, board="pi0w", url="http://127.0.0.1:9/system-pi0w.tar.gz")
        apps = publish.merge(publish.merge([dict(nano_sys, board=None)] + [e for e in cat["apps"] if e["id"] != "system"], nano_sys), pi_sys)
        mine = lambda: [e.get("board") for e in apps if e["id"] == "system" and catalog.for_this_board(e)]
        expect("publish: one entry for each board", sorted(e.get("board") for e in apps if e["id"] == "system") == ["licheepi-nano", "pi0w"])
        expect("publish: republished, still one each", len([e for e in publish.merge(apps, dict(pi_sys, version="9")) if e["id"] == "system"]) == 2)
        expect("publish: no compiled code any more: one for all", [e.get("board") for e in publish.merge(apps, dict(nano_sys, board=None)) if e["id"] == "system"] == [None])
        expect("publish: release tags", publish.release_tag("system", "1.8.2") == "system-1.8.2"
               and publish.release_tag("system", "1.8.2", "licheepi-nano") == "system-1.8.2" and publish.release_tag("system", "1.8.2", "pi0w") == "system-pi0w-1.8.2")
        expect("apps: the Nano takes the Nano's", mine() == ["licheepi-nano"])
        nano, catalog.BOARD = catalog.BOARD, "pi0w"
        try:
            expect("apps: the Pi takes the Pi's", mine() == ["pi0w"])
            dep_root = os.path.join(tmp, "pi-apps"); os.makedirs(dep_root)
            picked = ""                     # (the runtime's download is tried first: its url says whose it took)
            try: catalog.install({"id": "castle", "name": "Magic Kingdom", "runtime": "system", "api": 99, "url": "x", "sig": "x"}, {"apps": apps}, dep_root, work)
            except catalog.CatalogError as err: picked = str(err)
            expect("  and its runtime from its own (a castle needing it)", "system-pi0w" in picked, picked[:70])
        finally:
            catalog.BOARD = nano
        expect("apps: the Nano is offered them all", catalog.for_this_board({"id": "system"}) and catalog.for_this_board({"id": "castle"}))
        seen = []
        out = catalog.install_base(b, work, progress=lambda f: seen.append(f), say=lambda s: seen.append(s))
        expect("base: installs it into the other slot", open(slot_b, "rb").read(len(image)) == image, out)
        expect("  with progress", any(isinstance(s, float) for s in seen) and "Installing the base system" in seen)
        expect("  and cleans up the download", not [f for f in os.listdir(work) if f.endswith(".img.gz")])
        expect("base: then Restart", catalog.base_status(b) == "Restart", catalog.base_status(b))
        open(state, "w").write("running: b\nworks: b\n"); open(vfile, "w").write("2025.02.20.3\n")
        expect("base: Installed, once running it", catalog.base_status(b) == "Installed", catalog.base_status(b))
        expect("  and the apps still Installed beside it", catalog.status(castle, root) == "Installed")
        open(state, "w").write("running: a\nworks: a\n"); open(vfile, "w").write("2025.02.20.3\n")
        try: catalog.install_base(b, work); expect("base: refuses the same version again", False)
        except catalog.CatalogError as err: expect("base: refuses the same version again", "isn't newer" in str(err), str(err)[:60])

        # ---- automatic updates (autoupdate.py): the app's start/stop and reboot are stand-ins that note what they did
        import autoupdate
        data_dir = os.path.join(root, "data")
        did = os.path.join(tmp, "did")
        for name in ("appctl", "reboot"):
            open(os.path.join(tmp, name), "w").write('#!/bin/sh\necho "%s $*" >> "%s"\n' % (name, did))
            os.chmod(os.path.join(tmp, name), 0o755)
        pidfile = os.path.join(tmp, "app.pid"); open(pidfile, "w").write("%d\n" % os.getpid())
        autoupdate.APP_CTL, autoupdate.REBOOT, autoupdate.APP_PID = os.path.join(tmp, "appctl"), os.path.join(tmp, "reboot"), pidfile
        open(os.path.join(data_dir, "device.conf"), "w").write("DAY_BRIGHTNESS=80\nCATALOG_URL=%scatalog.json\n" % base)
        trying = os.path.join(data_dir, "system", "autoupdate.trying")

        def did_list():
            try: return open(did).read().split("\n")[:-1]
            finally: open(did, "w").close()

        def older(app_id):
            """The installed app looks older than the catalog's (its .signature's version line)."""
            sig = os.path.join(root, app_id, ".signature")
            text = "".join("version 0.0.1\n" if l.startswith("version ") else l for l in open(sig))
            open(sig, "w").write(text)

        expect("auto: on by default", autoupdate.enabled(data_dir))
        autoupdate.set_enabled(data_dir, False)
        expect("auto: Auto-update off", not autoupdate.enabled(data_dir) and "DAY_BRIGHTNESS=80" in open(os.path.join(data_dir, "device.conf")).read())
        autoupdate.set_enabled(data_dir, True)
        open(did, "w").close()
        code = autoupdate.run(data_dir, root)
        expect("auto: up to date: nothing stopped", code == 0 and did_list() == [], autoupdate.summary(data_dir))
        older("castle")
        expect("auto: an app with an update is updatable", [a["id"] for a in catalog.updatable(cat, root)] == ["castle"])
        code = autoupdate.run(data_dir, root)
        expect("auto: updates it, the app stopped meanwhile", code == 0 and did_list() == ["appctl stop", "appctl start"]
               and catalog.status(castle, root) == "Installed", autoupdate.summary(data_dir))
        expect("  and says so on Get apps", "updated Magic Kingdom" in autoupdate.summary(data_dir), autoupdate.summary(data_dir))
        older("castle"); os.remove(pidfile)
        code = autoupdate.run(data_dir, root)
        expect("auto: not while the app's stopped (Settings)", code == 1 and did_list() == [] and catalog.status(castle, root) == "Update",
               autoupdate.summary(data_dir))
        open(pidfile, "w").write("%d\n" % os.getpid())

        # a base update too: apps first, then the base into slot B, then a restart (not the app started again)
        open(vfile, "w").write("2025.02.20.2\n"); open(state, "w").write("running: a\nworks: a\n")
        code = autoupdate.run(data_dir, root)
        expect("auto: apps and the base system, then a restart", code == 0 and did_list() == ["appctl stop", "reboot "]
               and catalog.status(castle, root) == "Installed" and catalog.base_status(b) == "Restart", autoupdate.summary(data_dir))
        expect("  and notes the base being tried", open(trying).read().strip() == "2025.02.20.3")
        # U-Boot went back after 3 starts: that version isn't tried again automatically
        open(state, "w").write("running: a\nworks: a\nfailed: b\n")
        code = autoupdate.run(data_dir, root)
        expect("auto: a base that didn't start is skipped after", did_list() == [] and autoupdate.load_state(data_dir).get("skip_base") == "2025.02.20.3"
               and not os.path.exists(trying), autoupdate.summary(data_dir))
        expect("  and Get apps says so", "didn't start" in autoupdate.summary(data_dir), autoupdate.summary(data_dir))
        # and one that started: noted, once
        open(trying, "w").write("2025.02.20.3\n"); open(state, "w").write("running: b\nworks: b\n"); open(vfile, "w").write("2025.02.20.3\n")
        autoupdate.run(data_dir, root)
        expect("auto: a base that started: installed", did_list() == [] and "base 2025.02.20.3 installed" in autoupdate.summary(data_dir)
               and not os.path.exists(trying), autoupdate.summary(data_dir))
        # one installed from Get apps but not restarted into: restarted into at night
        open(state, "w").write("running: a\nworks: a\ntrying: b\n")
        autoupdate.run(data_dir, root)
        expect("auto: a base waiting for a restart gets one", did_list() == ["appctl stop", "reboot "], autoupdate.summary(data_dir))
        expect("auto: --reach finds the catalog", autoupdate.reach(data_dir) == 0)
        open(state, "w").write("running: a\nworks: a\n")

        data = json.load(open(cpath)); data["apps"][0]["url"] = "http://elsewhere.example/evil.tar.gz"
        json.dump(data, open(cpath, "w"), indent=1)
        try: catalog.load(base + "catalog.json", work); expect("refuses a changed catalog", False)
        except catalog.CatalogError as err: expect("refuses a changed catalog", True, str(err)[:60])
        server.shutdown()
        return 1 if failures else 0
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
