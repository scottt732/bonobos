#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.11"
# dependencies = ["esptool==5.7.0"]
# ///
"""Puts the built firmware where devices look for updates (docs/updates.md). Nothing here uploads by itself.

    tools/release.py pages --notes "What is new"      make the files, in build/release/<board>
    tools/release.py serve                            offer them on this computer's network, to try an update
    tools/release.py commit <clone of the repository> put them on its branch `firmware`, next to those of other boards

After `commit`, push the branch: it says how. A release has one commit without history, as each is several MB.
"""

import argparse
import functools
import hashlib
import http.server
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "sdk"))
import store

BUILD = ROOT / "firmware" / "build"
OUT = BUILD / "release"
KEY = ROOT / "firmware" / "update_signing_key.pem"
HEADER = "bonobos firmware 1\n"
FOLDERS = ("fonts", "licenses", "wakewords")
BRANCH = "firmware"
DESCRIPTION = 32                    # Where ESP-IDF's description of the app starts in the image; the board follows it
VERSION = slice(DESCRIPTION + 16, DESCRIPTION + 48)
BOARD = slice(DESCRIPTION + 256, DESCRIPTION + 256 + 64)
BOARD_MAGIC = b"BSOB"
MAX_NOTES = 500


class ReleaseError(Exception):
    pass


def text(data):
    return data.split(b"\0")[0].decode()


def about(firmware):
    """(board, version) as the image itself says"""
    board = firmware[BOARD]
    if board[:4] != BOARD_MAGIC:
        raise ReleaseError("This firmware doesn't say which board it is for. Build it again.")
    return text(board[4:]), text(firmware[VERSION])


def check(firmware, version, key_code):
    if not re.fullmatch(r"v?\d+\.\d+\.\d+(-\d+-g[0-9a-f]+)?", version):
        raise ReleaseError(f"{version} can't be compared with other versions. Commit everything and build again, "
                           "and give the repository a tag such as v1.0.0 if it has none.")
    if hashlib.sha256(firmware[-store.BLOCK:][store.PUBLIC_KEY]).hexdigest() != key_code:
        raise ReleaseError("The firmware is signed with another key than the one given.")
    home = str(Path.home()).encode()
    if home in firmware:
        raise ReleaseError("The firmware has the path of your home folder in it. Don't publish it.")


def listing(folder, board, version, notes):
    lines = store.listing(folder).removeprefix(store.HEADER)
    size = sum(path.stat().st_size for path in folder.rglob("*") if path.is_file())
    said = "".join(f"note {line.strip()}\n" for line in notes.splitlines() if line.strip())
    return f"{HEADER}board {board}\nversion {version}\nsize {size}\n{said}{lines}"


def version_in(folder):
    return (folder / "signature").read_bytes().split(b"\n")[2].decode().removeprefix("version ")


def pages(args):
    firmware = (BUILD / "bonobos.bin").read_bytes()
    board, version = about(firmware)
    key_code = store.key_code(args.key)
    check(firmware, version, key_code)
    if len(args.notes) > MAX_NOTES:
        raise ReleaseError(f"The notes have to fit a small screen: at most {MAX_NOTES} characters.")
    folder = OUT / board
    shutil.rmtree(OUT, ignore_errors=True)
    folder.mkdir(parents=True)
    (folder / "bonobos.bin").write_bytes(firmware)
    for name in FOLDERS:
        shutil.copytree(BUILD / "apps_files" / name, folder / "files" / name, ignore=shutil.ignore_patterns(".*"))
    with tempfile.TemporaryDirectory() as temp:
        unsigned = Path(temp) / "list"
        unsigned.write_text(listing(folder, board, version, args.notes))
        store.run(sys.executable, "-m", "espsecure", "sign-data", "--version", "2", "--keyfile", args.key,
                  "--output", folder / "signature", unsigned)
    size = sum(path.stat().st_size for path in folder.rglob("*") if path.is_file())
    print(f"Made {folder}: {version}, {size / 1e6:.1f} MB")


def serve(args):
    class Handler(http.server.SimpleHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

    print(f"Build the firmware to be updated with CONFIG_BONOBOS_UPDATES=\"http://<this computer>:{args.port}\"", flush=True)
    http.server.ThreadingHTTPServer(("", args.port), functools.partial(Handler, directory=OUT)).serve_forever()


def git(clone, *command, **options):
    result = subprocess.run(["git", "-C", str(clone), *command], capture_output=True, text=True, check=False, **options)
    if result.returncode != 0:
        raise ReleaseError(result.stderr.strip() or f"git {command[0]} failed")
    return result.stdout.strip()


def commit(args):
    made = [path.parent for path in OUT.glob("*/signature")]
    if not made:
        raise ReleaseError("There is nothing to publish. Run `pages` first.")
    clone = args.clone.resolve()
    git(clone, "fetch", "--quiet", "origin")
    there = subprocess.run(["git", "-C", str(clone), "rev-parse", "--verify", "--quiet", f"refs/remotes/origin/{BRANCH}"],
                           capture_output=True, text=True, check=False).stdout.strip()
    with tempfile.TemporaryDirectory() as temp:
        # A work tree and index of its own, so that nothing in the clone changes but the branch
        env = {**os.environ, "GIT_INDEX_FILE": str(Path(temp) / "index"), "GIT_WORK_TREE": str(OUT),
               "GIT_DIR": git(clone, "rev-parse", "--absolute-git-dir")}
        if there:
            git(clone, "read-tree", there, env=env)
        for folder in made:
            git(clone, "rm", "-r", "--cached", "--quiet", "--ignore-unmatch", folder.name, env=env)
            git(clone, "add", "--force", "--", str(folder), env=env)
        tree = git(clone, "write-tree", env=env)
    versions = ", ".join(f"{folder.name} {version_in(folder)}" for folder in made)
    new = git(clone, "commit-tree", tree, "-m", f"Firmware for {versions}")
    git(clone, "update-ref", f"refs/heads/{BRANCH}", new)
    print(f"Committed {versions} on {BRANCH}. To publish it:\n    git -C {clone} push --force origin {BRANCH}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    command = commands.add_parser("pages")
    command.add_argument("--notes", required=True, help="what is new, for people")
    command.add_argument("--key", type=Path, default=KEY)
    command.set_defaults(run=pages)
    command = commands.add_parser("serve")
    command.add_argument("--port", type=int, default=8033)
    command.set_defaults(run=serve)
    command = commands.add_parser("commit")
    command.add_argument("clone", type=Path)
    command.set_defaults(run=commit)
    args = parser.parse_args()
    args.run(args)


if __name__ == "__main__":
    try:
        main()
    except (ReleaseError, store.StoreError, subprocess.CalledProcessError) as error:
        sys.exit(str(error))
