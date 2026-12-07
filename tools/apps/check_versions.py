#!/usr/bin/env -S uv run -q python
"""Compare the desktop checkout, Git upstream, GitHub release catalog, and USB clock."""
import argparse
import json
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import time

import published

ROOT = Path(published.REPO)
sys.path.insert(0, str(ROOT / "tools/board"))


def git(*args):
    result = subprocess.run(["git", *args], cwd=ROOT, text=True, capture_output=True, timeout=30)
    if result.returncode:
        raise ValueError(result.stderr.strip() or "Git command failed")
    return result.stdout.strip()


def check_source(paths):
    branch = git("symbolic-ref", "--short", "HEAD")
    remote = git("config", "--get", f"branch.{branch}.remote")
    ref = git("config", "--get", f"branch.{branch}.merge")
    listing = git("ls-remote", "--exit-code", remote, ref)
    commit = listing.split()[0]
    if subprocess.run(["git", "cat-file", "-e", commit], cwd=ROOT, capture_output=True).returncode:
        git("fetch", "--no-tags", "--no-write-fetch-head", remote, ref)
    tracked = git("diff", "--name-only", commit, "--", *paths)
    untracked = git("ls-files", "--others", "--exclude-standard", "--", *paths)
    files = sorted(set(tracked.splitlines() + untracked.splitlines()))
    print(f"Git source against {remote}/{ref.removeprefix('refs/heads/')} at {commit[:10]}")
    for file in files:
        print("  ", file)
    print(f"  {len(files)} file(s) differ from the remote checkout")
    return bool(files)


def clock_versions():
    import boardlib
    import deploy
    port = boardlib.PORT
    if shutil.which("lsof"):
        busy = subprocess.run(["lsof", "-t", port], capture_output=True, text=True)
        if busy.stdout.strip():
            raise ValueError(f"{port} is in use. Switch the preview to Local or release the serial console.")
    # Read each active installation by directory name. Hidden .old-* backups carry the same app ID.
    query = (
        'import json,sys; from pathlib import Path; sys.path.insert(0,"/apps/system"); import catalog; '
        'apps = (p.parent.name for p in Path("/apps").glob("*/app.json") if not p.parent.name.startswith(".")); '
        'versions = {name: catalog.installed_version("/apps", name) for name in apps}; '
        'base = Path("/etc/base-version"); '
        'versions["base"] = base.read_text().strip() if base.exists() else None; '
        'board = Path("/etc/board"); '
        'versions["board"] = (board.read_text().strip() if board.exists() else "") or "licheepi-nano"; '
        'print(json.dumps(versions))'
    )
    cmd = "python3 -S -c " + shlex.quote(query)
    with boardlib.open_port() as serial:
        for _ in range(2):
            boardlib.login(serial)
            # Let the USB console finish handing off the prompt before sending the query.
            time.sleep(0.3)
            status, body = deploy.on_board(serial, cmd, 30)
            if status is not None:
                break
    if status is None:
        raise ValueError(f"clock version query timed out on {port} after two attempts")
    if status != 0:
        detail = body.splitlines()[-1] if body else "no error output"
        raise ValueError(f"clock version query failed on {port} (exit {status}): {detail}")
    return json.loads(body)


def offer_publish(apps):
    """Let the user approve one batch and keep the terminal available for signing."""
    if not apps or not sys.stdin.isatty():
        return True
    print("\nLocal app versions available to publish:")
    for name, version in apps.items():
        print(f"  {name} {version}")
    try:
        answer = input("Publish these versions from this checkout to GitHub? [y/N] ")
    except EOFError:
        return True
    if answer.strip().lower() not in ("y", "yes"):
        return True

    cmd = [sys.executable, str(ROOT / "tools/apps/publish.py"), *apps]
    try:
        result = subprocess.run(cmd, cwd=ROOT, check=False)
    except OSError as exc:
        print(f"Could not start publish.py: {exc}", file=sys.stderr)
        return False
    if result.returncode:
        print(f"publish.py exited with status {result.returncode}.", file=sys.stderr)
        return False
    return True


def main():
    desktop = {p.parent.name: json.loads(p.read_text())["version"]
               for p in sorted((ROOT / "apps").glob("*/app.json"))}
    desktop["base"] = (ROOT / "board/licheepi_nano/VERSION").read_text().strip()
    parser = argparse.ArgumentParser(
        description=__doc__,
        epilog="In a terminal, offer to publish selected app versions missing from or newer than the release catalog.",
    )
    parser.add_argument("packages", nargs="*", help="package IDs or base (default: all)")
    parser.add_argument("--fix", action="store_true",
                        help="bump changed apps to the next release version when needed, without publishing")
    args = parser.parse_args()
    names = args.packages or sorted(desktop)
    for name in names:
        if name not in desktop:
            parser.error(f"unknown package {name}")
    paths = ["board/licheepi_nano/VERSION" if n == "base" else f"apps/{n}" for n in args.packages]
    unknown = different = False
    try:
        different = check_source(paths)
    except (ValueError, OSError, subprocess.SubprocessError) as exc:
        print("Git source unverified:", exc)
        unknown = True

    cat = published.catalog()
    if not isinstance(cat.get("apps"), list):
        print("GitHub release catalog unavailable")
        unknown = True
    try:
        clock = clock_versions()
    except (OSError, ValueError, ImportError, SystemExit) as exc:
        print("Clock unverified:", exc)
        clock = None
        unknown = True

    print(f"\n{'Package':16} {'Desktop':12} {'Release':12} {'Clock':12} Result")
    apps_to_publish = {}
    for name in names:
        here = desktop[name]
        installed = "unknown" if clock is None else clock.get(name) or "missing"
        release = "unknown"
        notes = []
        if isinstance(cat.get("apps"), list):
            if name == "base":
                # (each board's base is under "bases"; the Nano's also as "base", from before "bases")
                board = (clock or {}).get("board") or "licheepi-nano"
                entry = (cat.get("bases") or {}).get(board) or (cat.get("base") if board == "licheepi-nano" else None)
                release = (entry or {}).get("version", "missing")
            else:
                info = published.status(name, cat)
                release = info["published"] or "missing"
                if info["changed"]:
                    notes.append(f"{len(info['changed'])} package file(s) differ from release")
                    different = True
                if args.fix and info["blocked"] and not info["unknown"]:
                    next_version = info["next"]
                    try:
                        published.set_version(name, next_version)
                    except (ValueError, OSError) as exc:
                        notes.append(f"version bump failed ({exc})")
                        unknown = True
                    else:
                        notes.append(f"bumped {here} to {next_version}")
                        here = desktop[name] = next_version
                        info["ready"] = True
                if info["unknown"]:
                    notes.append("release files unverified")
                    unknown = True
                if info["ready"]:
                    notes.append("ready to publish")
                    apps_to_publish[name] = here
        for label, version in (("release", release), ("clock", installed)):
            if version == "unknown":
                notes.append(label + " unverified")
            elif version != here:
                notes.append(label + " differs")
                different = True
        print(f"{name:16} {here:12} {release:12} {installed:12} {', '.join(notes) or 'versions match'}")
    if not args.fix and not offer_publish(apps_to_publish):
        return 2
    return 2 if unknown else int(different)


if __name__ == "__main__":
    sys.exit(main())
