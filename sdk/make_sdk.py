#!/usr/bin/env python3
"""Collects what apps need from a build of the firmware, so that they can be built without it. Run by sdk.cmake."""

import argparse
import json
import re
import shlex
import shutil
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
FILES = ("bonobos.h", "ui.hpp", "home.hpp", "player.hpp", "runtime.cpp", "store.py", "private/lvgl_private.h")
TOOL = "riscv32-esp-elf"
LICENSES = {"LICENCE.txt": "LVGL.txt"}


def main():
    parser = argparse.ArgumentParser()
    for name in ("build", "out", "exports", "tools"):
        parser.add_argument("--" + name, type=Path, required=True)
    args = parser.parse_args()
    shutil.rmtree(args.out, ignore_errors=True)
    include = args.out / "include"
    include.mkdir(parents=True)

    commands = json.loads((args.build / "compile_commands.json").read_text())
    entry = next(item for item in commands if item["file"].endswith("/sdk/probe.cpp"))
    command = [part for part in shlex.split(entry["command"]) if part != "-c"]
    at = command.index("-o")
    del command[at:at + 2]
    where = Path(entry["directory"])
    listed = subprocess.run([*command, "-M"], cwd=where, check=True, capture_output=True, text=True).stdout
    headers = [(where / path).resolve() for path in listed.replace("\\\n", " ").split()[1:]]
    tool = Path(command[0]).resolve().parent.parent
    headers = [path for path in headers if not path.is_relative_to(tool) and not path.is_relative_to(HERE)]

    # Headers keep their place below the outermost folder they are looked up in. The order of folders counts.
    folders = [(where / part[2:]).resolve() for part in command if part.startswith("-I")]
    folders += [(where / command[i + 1]).resolve() for i, part in enumerate(command) if part == "-isystem"]
    forced = [(where / command[i + 1]).resolve() for i, part in enumerate(command) if part == "-include"]
    placed, search = {}, []
    for folder in folders:
        if folder != HERE and any(path.is_relative_to(folder) for path in headers):
            outer = min((other for other in folders if folder.is_relative_to(other)), key=lambda other: len(other.parts))
            if outer not in placed:
                placed[outer] = f"{len(placed)}-{outer.name}"
            name = (Path(placed[outer]) / folder.relative_to(outer)).as_posix()
            if name not in search:
                search.append(name)
    for path in headers:
        outer = next((folder for folder in placed if path.is_relative_to(folder)), None)
        target = include / placed[outer] / path.relative_to(outer) if outer else include / "forced" / path.name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(path, target)

    options = []
    for part in shlex.split((args.build / "toolchain" / "cxxflags").read_text()):
        if part.startswith("-specs="):
            shutil.copyfile(part.removeprefix("-specs="), args.out / "c.specs")
            part = "-specs={sdk}/c.specs"
        options.append(part)
    options += [part for part in command if part.startswith("-D")]
    for path in forced:
        options += ["-include", next(f"{{sdk}}/{found.relative_to(args.out)}" for found in include.rglob(path.name))]
    options += [f"-I{{sdk}}/include/{name}" for name in search]

    tools = json.loads(args.tools.read_text())["tools"]
    release = next(item for item in tools if item["name"] == TOOL)["versions"]
    release = next(item for item in release if item["name"] in tool.parts or item["name"] in str(tool))
    downloads = {name: {"url": item["url"], "sha256": item["sha256"]} for name, item in release.items()
                 if name in ("linux-amd64", "linux-arm64", "macos", "macos-arm64")}
    api = int(re.search(r"#define BOS_API (\d+)", (HERE / "bonobos.h").read_text())[1])
    (args.out / "sdk.json").write_text(json.dumps({
        "api": api, "options": options, "compiler": {"version": release["name"], "downloads": downloads},
    }, indent=2) + "\n")

    for name in FILES:
        shutil.copyfile(HERE / name, args.out / Path(name).name)
    shutil.copytree(HERE / "arxenal", args.out / "arxenal", ignore=shutil.ignore_patterns("CMakeLists.txt", ".*"))
    shutil.copyfile(HERE.parent / "tools" / "bonobos.py", args.out / "bonobos.py")
    shutil.copyfile(args.exports, args.out / "exports.txt")
    shutil.copyfile(HERE.parent / "LICENSE", args.out / "LICENSE")
    lvgl = next(path.parent for path in headers if path.name == "lvgl.h")
    (args.out / "licenses").mkdir(exist_ok=True)
    for name, to in LICENSES.items():
        shutil.copyfile(lvgl / name, args.out / "licenses" / to)
    # Its header is all that apps get of it, and has its license at the top
    if not any(path.name == "cJSON.h" for path in headers):
        raise SystemExit("cJSON.h isn't among the headers for apps")


if __name__ == "__main__":
    main()
