#!/usr/bin/env -S uv run -q python
"""Publish apps to the catalog the boards install from (Settings > Apps > Get apps): GitHub Releases.

    tools/apps/publish.py [--key KEY] [--repo OWNER/NAME] [--passphrase-stdin] [--base [--images DIR]] [--install [--reboot]] [NAME ...]
    e.g. tools/apps/publish.py system countdown castle cruise chess
         tools/apps/publish.py --base castle          (a base system update, and an app, together)
         tools/apps/publish.py --install system       (published, then installed on the frame over USB too)

For each app: pack and sign it (tools/apps/pack.py: OpenSSL asks for the key's passphrase once; KEY
default ~/.config/licheepi-nano/module-signing.pem), and make a release ID-VERSION with its tarball and
.sig (a version that's already published is refused: bump app.json's version). Then the catalog: the
release "catalog" holds catalog.json, one entry per app (its latest version: id, name, version, api,
runtime, size, url, sig), and catalog.json.sig, the catalog signed the way an app is (so the board checks
it with modinstall too). REPO default: this repository's GitHub remote (origin).

An app with compiled code in it (its package has an ELF file: the system package, Cube school) is built
for each board (BUILDS: the Nano, and the Pi Zero W and the Pi 3 with their compilers from their build
trees, which tools/build/build.sh --board pi0w and --board rpi3 make once), and published once for each:
releases ID-VERSION (the Nano's), ID-pi0w-VERSION and ID-rpi3-VERSION, and a catalog entry each, with
"board"; each board takes only its own.

--base: the base system too (tools/apps/pack.py --base, from DIR, default build/images-wifi): a release
base-VERSION with its .img.gz and .sig (VERSION: board/licheepi_nano/VERSION when it was built; already
published is refused), and the catalog's "base" entry (version, board, size, url, sig): Settings > Apps >
Get apps on a board shows it as Base system, Update.

--install: then the same on the frame plugged into this Mac's USB, signed (tools/board/deploy.py --signed;
with --base, deploy.py --base, and --reboot restarts it into the new base), the passphrase asked once for
both: no Get apps on the frame.

Needs the GitHub CLI, once: brew install gh; gh auth login.
"""
import json, os, re, shutil, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
import layout, pack

DEFAULT_KEY = os.path.expanduser("~/.config/licheepi-nano/module-signing.pem")
CATALOG_TAG = "catalog"


def gh(*args, check=True, capture=True):
    r = subprocess.run(["gh", *args], capture_output=capture, text=True)
    if check and r.returncode: sys.exit("gh %s failed: %s" % (" ".join(args[:3]), (r.stderr or "").strip()[-400:]))
    return r


def github_repo():
    url = subprocess.run(["git", "-C", REPO, "remote", "get-url", "origin"], capture_output=True, text=True).stdout.strip()
    m = re.search(r"github\.com[:/]([^/]+/[^/]+?)(\.git)?$", url)
    if not m: sys.exit("no GitHub remote (origin): --repo OWNER/NAME")
    return m.group(1)


# the other boards an app with compiled code in it is built for too (tools/apps/layout.py's BOARD: each one's
# compiler, from its build tree: tools/build/build.sh --board pi0w / rpi3, once), and what they're called
BUILDS = ("pi0w", "rpi3")
BOARD_NAMES = {"pi0w": "Pi Zero W", "rpi3": "Pi 3", "licheepi-nano": "Nano"}


def release_tag(name, version, board=None):
    """ID-VERSION (the Nano's, and an app without compiled code: every board's), ID-BOARD-VERSION (another board's)."""
    return "%s-%s" % (name, version) if board in (None, pack.BOARD) else "%s-%s-%s" % (name, board, version)


def merge(apps, entry):
    """The catalog's apps with entry in: in place of the same app's for the same board (an unmarked one is the
    Nano's, from before the marks), or of all of the app's when entry has no board (no compiled code now: one
    for every board)."""
    b = entry.get("board")
    keep = [e for e in apps if e.get("id") != entry["id"] or (b and (e.get("board") or pack.BOARD) != b)]
    return keep + [entry]


def compiled(tar):
    """Whether a packed app has compiled code in it (an ELF file: a library or program built for the board)."""
    import tarfile
    with tarfile.open(tar) as t:
        for m in t:
            if m.isfile() and t.extractfile(m).read(4) == b"\x7fELF": return True
    return False


def main():
    a = sys.argv[1:]
    def option(flag):
        if flag not in a: return None
        i = a.index(flag); v = a[i + 1]; del a[i:i + 2]; return v
    key = option("--key") or DEFAULT_KEY
    repo = option("--repo") or github_repo()
    images = option("--images") or os.path.join(REPO, "build", "images-wifi")
    with_base = "--base" in a
    if with_base: a.remove("--base")
    pass_stdin = "--passphrase-stdin" in a                  # (the Scene Builder's Publish: one line on stdin, not a prompt)
    if pass_stdin: a.remove("--passphrase-stdin")
    install, reboot = "--install" in a, "--reboot" in a     # (then onto the USB frame too)
    if "--allow-ssh-key" in a: a.remove("--allow-ssh-key")
    for f in ("--install", "--reboot"):
        if f in a: a.remove(f)
    names = [x for x in a if not x.startswith("-")]
    if not (names or with_base) or len(names) != len(a): sys.exit(__doc__)
    base_version = None
    if with_base:
        vfile = os.path.join(images, "base-version")
        if not os.path.isfile(vfile): sys.exit("no base-version in %s: a build's output folder (tools/build/build.sh --wifi)?" % images)
        base_version = open(vfile).read().strip()
        if os.path.exists(os.path.join(images, "ssh-authorized-keys")) and "--allow-ssh-key" not in sys.argv:
            sys.exit("%s was built with an SSH key in it (tools/build/build.sh --ssh-key): published, it would let that key "
                     "into every board that installs it. Build it with --no-ssh-key, or --allow-ssh-key if that's meant" % images)
    if not shutil.which("gh"): sys.exit("needs the GitHub CLI: brew install gh; gh auth login")
    if gh("auth", "status", check=False).returncode: sys.exit("log the GitHub CLI in first: gh auth login")
    if not os.path.exists(key): sys.exit("no signing key at %s (tools/apps/keygen.sh)" % key)
    if pass_stdin: pack._passphrases[key] = sys.stdin.readline().rstrip("\n")
    for n in names:
        if not os.path.isfile(os.path.join(REPO, "apps", n, "app.json")): sys.exit("no app %s in apps/" % n)
        m = layout.manifest(n)
        for b in (None,) + BUILDS:
            if gh("release", "view", release_tag(n, m["version"], b), "-R", repo, check=False).returncode == 0:
                sys.exit("%s %s is already published: bump its version in apps/%s/app.json" % (n, m["version"], n))
    base_board = pack.board_of(images) if with_base else None
    if names and os.environ.get("BOARD", pack.BOARD) != pack.BOARD:
        sys.exit("the catalog's apps are the Nano's (its compiler): publish them without BOARD=%s" % os.environ["BOARD"])
    base_published = with_base and gh("release", "view", pack.base_name(images, base_version), "-R", repo, check=False).returncode == 0

    tmp = tempfile.mkdtemp(prefix="publish-")
    # the catalog as it is (if there is one yet)
    catalog = {"apps": []}
    if gh("release", "download", CATALOG_TAG, "-R", repo, "-p", "catalog.json", "-D", tmp, check=False).returncode == 0:
        try: catalog = json.load(open(os.path.join(tmp, "catalog.json")))
        except ValueError: pass

    # every package first (an app with compiled code in it: once for each board, BUILDS), then the releases: a
    # board's build that fails (the Pi's build tree missing) publishes nothing
    packed = []
    for n in names:
        tar = pack.pack(n, key)
        if not compiled(tar):
            packed.append((n, None, tar)); continue
        packed.append((n, pack.BOARD, tar))                  # (built with the Nano's compiler: other boards can't load it)
        for b in BUILDS:
            was = os.environ.get("BOARD")
            os.environ["BOARD"] = b
            try: packed.append((n, b, pack.pack(n, key)))
            finally:
                if was is None: del os.environ["BOARD"]
                else: os.environ["BOARD"] = was
    for n, b, tar in packed:
        meta = layout.manifest(n)
        tag = release_tag(n, meta["version"], b)
        name = "%s %s%s" % (meta.get("name", n), meta["version"], " for the %s" % BOARD_NAMES[b] if b and b != pack.BOARD else "")
        gh("release", "create", tag, tar, tar + ".sig", "-R", repo, "--title", name,
           "--notes", "%s, signed (tools/apps/publish.py). Install it from the board: Settings > Apps > Get apps." % name)
        dl = "https://github.com/%s/releases/download/%s/" % (repo, tag)
        entry = {"id": n, "name": meta.get("name", n), "version": meta["version"], "api": meta.get("api", 1),
                 "size": os.path.getsize(tar), "url": dl + os.path.basename(tar), "sig": dl + os.path.basename(tar) + ".sig"}
        if meta.get("runtime"): entry["runtime"] = meta["runtime"]
        if meta.get("kind"): entry["kind"] = meta["kind"]
        if b: entry["board"] = b
        catalog["apps"] = merge(catalog.get("apps", []), entry)
        print("published %s" % tag)

    if with_base:
        tag = pack.base_name(images, base_version)
        url = "https://github.com/%s/releases/download/%s/" % (repo, tag)
        name = "%s.img.gz" % tag
        # (each board's base: "bases" by board; the Nano's also as "base", where boards from before "bases" look)
        bases = catalog.setdefault("bases", {})
        if catalog.get("base") and pack.BOARD not in bases: bases[pack.BOARD] = catalog["base"]
        if base_published:                                # (already a release: the catalog points at it again)
            if (bases.get(base_board) or {}).get("version") == base_version:
                sys.exit("base %s is already published, and in the catalog: bump board/licheepi_nano/VERSION and rebuild" % base_version)
            assets = json.loads(gh("release", "view", tag, "-R", repo, "--json", "assets").stdout)["assets"]
            size = next((x["size"] for x in assets if x["name"] == name), None)
            if size is None or not any(x["name"] == name + ".sig" for x in assets): sys.exit("release %s has no %s and .sig" % (tag, name))
            print("base %s: already a release, back in the catalog" % base_version)
        else:
            pkg, sig = pack.pack_base(images, key)
            gh("release", "create", tag, pkg, sig, "-R", repo, "--title", "Base system %s" % base_version,
               "--notes", "The base system %s for the %s, signed (tools/apps/publish.py --base). Install it from the board: "
               "Settings > Apps > Get apps > Base system." % (base_version, base_board))
            size = os.path.getsize(pkg)
            print("published %s" % tag)
        bases[base_board] = {"version": base_version, "board": base_board, "size": size, "url": url + name, "sig": url + name + ".sig"}
        if base_board == pack.BOARD: catalog["base"] = bases[base_board]

    catalog["apps"].sort(key=lambda e: e["id"])
    catalog["updated"] = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
    path = os.path.join(tmp, "catalog.json")
    with open(path, "w") as f: json.dump(catalog, f, indent=1)
    pack.sign(path, {"id": "catalog", "name": "App catalog", "version": time.strftime("%Y.%m.%d.%H%M%S", time.gmtime()), "api": 0}, key)
    if gh("release", "view", CATALOG_TAG, "-R", repo, check=False).returncode:
        gh("release", "create", CATALOG_TAG, "-R", repo, "--title", "App catalog",
           "--notes", "The catalog boards install apps from (catalog.json, signed: catalog.json.sig). Updated by tools/apps/publish.py.")
    gh("release", "upload", CATALOG_TAG, path, path + ".sig", "-R", repo, "--clobber")
    print("catalog: %d apps%s -> https://github.com/%s/releases/tag/%s" % (
        len(catalog["apps"]), "".join(", base %s (%s)" % (b["version"], k) for k, b in sorted((catalog.get("bases") or {}).items())), repo, CATALOG_TAG))
    shutil.rmtree(tmp, ignore_errors=True)
    if install:                                             # (the passphrase is pack's already: not asked again)
        sys.path.insert(0, os.path.join(REPO, "tools", "board")); import deploy
        if names:
            print("installing on the frame over USB: %s" % ", ".join(names))
            deploy.main(["--signed", "--key", key] + names)
        if with_base:
            print("installing base %s on the frame over USB" % base_version)
            deploy.main(["--base", "--key", key, images] + (["--reboot"] if reboot else []))


if __name__ == "__main__":
    main()
