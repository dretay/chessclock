#!/usr/bin/env -S uv run -q python
"""Publish the ESP32-P4's firmware to the catalog the frames update from (GitHub Releases: tools/apps/publish.py).

    esp32/tools/publish.py --out DIR [--key KEY]    everything that would be published, into DIR, signed: nothing's sent
    esp32/tools/publish.py [--key KEY] [--repo OWNER/NAME]

Both builds (tools/build.sh v3, then v1) have to be of VERSION, which has to be new. It makes a release
base-esp32p4-VERSION with each chip revision's firmware and its signed statement, and each app's pictures (build-v3/packs:
a board has only the chosen app's, and fetches another's when it's chosen) that aren't published already; then the catalog's
"bases" gets esp32p4-v3 and esp32p4-v1 (the frames take only their own board's: version, size, url, sig), and its "pictures"
each pack, by id (app, size, url), kept for good: a firmware fetches its own, by the id it was built knowing. KEY default:
~/.config/licheepi-nano/module-signing.pem.

In the firmware: the touch controller's own isn't (it's the maker's, with no licence: tools/flash.sh writes it apart)."""
import json
import os
import re
import shutil
import struct
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ESP = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ESP, "..", "tools", "apps"))
import pack  # noqa: E402
import publish  # noqa: E402

REVISIONS = ("v3", "v1")


def built_version(path):
    """The version in a firmware's description (esp_app_desc_t, after the image's and the first segment's headers)."""
    with open(path, "rb") as f:
        head = f.read(32 + 48)
    if head[0] != 0xE9 or struct.unpack_from("<I", head, 32)[0] != 0xABCD5432:
        sys.exit(f"{path} isn't a firmware")
    return head[48:80].split(b"\0")[0].decode()


def packs(build):
    """{app: id} of a build's pictures (assets_id.h)."""
    return dict(re.findall(r'\{ "([\w-]+)", "(\w{64})", \d+ \}', open(os.path.join(build, "assets_id.h")).read()))


def entries(version, catalog, out, base_url, key):
    """The packages, made in OUT: (files to send, the catalog's entries by board, its new pictures by id)."""
    files, bases, tables = [], {}, []
    for rev in REVISIONS:
        build, board = os.path.join(ESP, f"build-{rev}"), f"esp32p4-{rev}"
        firmware = os.path.join(build, "clock.bin")
        if not os.path.isfile(firmware):
            sys.exit(f"no build-{rev}: tools/build.sh {rev}")
        if built_version(firmware) != version:
            sys.exit(f"build-{rev} is version {built_version(firmware)}, not {version}: tools/build.sh {rev}")
        tables.append(packs(build))
        for app, ident in tables[-1].items():
            with open(os.path.join(build, "packs", f"{app}.bin"), "rb") as f:
                if f.read(48)[16:].hex() != ident:
                    sys.exit(f"build-{rev}'s pictures for {app} aren't the ones its firmware knows: tools/build.sh {rev}")
        name = f"base-{board}-{version}.bin"
        path = os.path.join(out, name)
        shutil.copyfile(firmware, path)
        size, sha = pack.file_hash(path)
        sig = pack.sign(path, {"id": "base", "name": "Base system", "version": version, "api": 1, "kind": "base", "board": board,
                               "image-size": size, "image-sha512": sha}, key)
        files += [path, sig]
        bases[board] = {"version": version, "board": board, "size": size, "url": base_url + name, "sig": base_url + name + ".sig"}
    if any(t != tables[0] for t in tables):
        sys.exit("the two builds have different pictures: build both again (tools/build.sh v3, tools/build.sh v1)")
    known, pictures = catalog.get("pictures") or {}, {}
    for app, ident in tables[0].items():
        if ident in known:
            continue                                         # (the same as a version before: published already)
        name = f"pictures-esp32p4-{app}-{ident[:12]}.bin"
        path = os.path.join(out, name)
        shutil.copyfile(os.path.join(ESP, "build-v3", "packs", f"{app}.bin"), path)
        files.append(path)
        pictures[ident] = {"app": app, "size": os.path.getsize(path), "url": base_url + name}
    return files, bases, pictures


def write_catalog(catalog, out, key):
    catalog["updated"] = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
    path = os.path.join(out, "catalog.json")
    with open(path, "w") as f:
        json.dump(catalog, f, indent=1)
    pack.sign(path, {"id": "catalog", "name": "App catalog", "version": time.strftime("%Y.%m.%d.%H%M%S", time.gmtime()), "api": 0}, key)
    return [path, path + ".sig"]


def main():
    a = sys.argv[1:]

    def option(flag):
        if flag not in a:
            return None
        i = a.index(flag)
        v = a[i + 1]
        del a[i:i + 2]
        return v
    key, repo, out = option("--key") or publish.DEFAULT_KEY, option("--repo"), option("--out")
    base_url = option("--url")                              # (with --out: where DIR will be served from, for tests)
    if a:
        sys.exit(__doc__)
    if not os.path.exists(key):
        sys.exit(f"no signing key at {key} (tools/apps/keygen.sh)")
    version = open(os.path.join(ESP, "VERSION")).read().strip()
    tag = f"base-esp32p4-{version}"
    if out:
        os.makedirs(out, exist_ok=True)
        catalog = {"apps": []}
        files, catalog["bases"], catalog["pictures"] = entries(version, catalog, out, base_url or f"file://{os.path.abspath(out)}/", key)
        write_catalog(catalog, out, key)
        print(f"{tag}: in {out}; nothing was published")
        return
    if not shutil.which("gh") or publish.gh("auth", "status", check=False).returncode:
        sys.exit("needs the GitHub CLI, logged in: brew install gh; gh auth login")
    repo = repo or publish.github_repo()
    if publish.gh("release", "view", tag, "-R", repo, check=False).returncode == 0:
        sys.exit(f"{version} is already published: a new one in esp32/VERSION, and build both again")
    with tempfile.TemporaryDirectory(prefix="publish-") as tmp:
        # (the catalog has the frames' apps too: if there is one, it has to be read, or they'd be lost from it)
        catalog = {"apps": []}
        if publish.gh("release", "view", publish.CATALOG_TAG, "-R", repo, check=False).returncode == 0:
            publish.gh("release", "download", publish.CATALOG_TAG, "-R", repo, "-p", "catalog.json", "-D", tmp)
            catalog = json.load(open(os.path.join(tmp, "catalog.json")))
        files, bases, pictures = entries(version, catalog, tmp, f"https://github.com/{repo}/releases/download/{tag}/", key)
        print(f"{tag}, to {repo}:", *(f"  {os.path.basename(f)}  {os.path.getsize(f):,} bytes" for f in files), sep="\n")
        if input("Publish it? Every ESP32-P4 frame with updates on installs it tonight. [y/N] ").strip().lower() != "y":
            sys.exit("nothing was published")
        publish.gh("release", "create", tag, *files, "-R", repo, "--title", f"ESP32-P4 firmware {version}",
                   "--notes", "The firmware for the ESP32-P4 board, signed (esp32/tools/publish.py). Boards install it by themselves, or from Settings > Apps > Updates.")
        catalog.setdefault("bases", {}).update(bases)
        catalog.setdefault("pictures", {}).update(pictures)
        publish.gh("release", "upload", publish.CATALOG_TAG, *write_catalog(catalog, tmp, key), "-R", repo, "--clobber")
        print(f"published {tag}, and the catalog")


if __name__ == "__main__":
    main()
