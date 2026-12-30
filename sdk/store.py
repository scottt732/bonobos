#!/usr/bin/env -S uv run --script
# /// script
# requires-python = ">=3.11"
# dependencies = ["esptool==5.7.0"]
# ///
"""Builds, signs and publishes BonobOS apps, without the firmware.

    store.py key              make this store's signing key
    store.py check            look for mistakes in the files around the code
    store.py test             run apps/*/test/run.sh
    store.py build [app...]   build and sign into dist/apps
    store.py install [app...] build, and send to a device that trusts this store
    store.py pair <address>   let a device accept apps from this computer over Wi-Fi
    store.py add              show this store in Market on a device, which asks first
    store.py pages            also make what devices download, in dist/store
"""

import argparse
import hashlib
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

SDK = Path(__file__).resolve().parent
KEY = "app_signing_key.pem"
FOLDERS = ("assets", "fonts", "licenses")
HEADER = "bonobos app 1\n"
BLOCK = 4096                        # The signed list is filled up to this, and a block with the key follows
PUBLIC_KEY = slice(36, 812)         # In that block
COMMON = ["-fPIC", "-Os", "-g", "-Wall", "-Wextra", "-Werror", "-fvisibility=hidden", "-ffunction-sections",
          "-fdata-sections", "-fno-jump-tables", "-Wno-missing-field-initializers", "-Wno-unused-parameter"]
CPP = ["-std=gnu++23", "-fno-exceptions", "-fno-rtti", "-fno-threadsafe-statics", "-fuse-cxa-atexit",
       "-fvisibility-inlines-hidden"]
IMAGE_SIDE = 112
USES_KIT = re.compile(r'^\s*#\s*include\s*"arxenal/', re.MULTILINE)


class StoreError(Exception):
    pass


def run(*command):
    result = subprocess.run([str(part) for part in command], capture_output=True, text=True)
    if result.returncode != 0:
        raise StoreError(result.stderr or result.stdout or f"{command[0]} failed")
    return result.stdout


def compiler(about):
    """The C++ compiler of the version that the firmware was built with, downloaded if it isn't there"""
    version, name = about["version"], "riscv32-esp-elf-g++"
    cache = Path(os.environ.get("BONOBOS_CACHE") or Path.home() / ".cache" / "bonobos")
    for folder in (Path.home() / ".espressif/tools/riscv32-esp-elf", Path("/opt/esp/tools/riscv32-esp-elf"), cache):
        found = folder / version / "riscv32-esp-elf" / "bin" / name
        if found.is_file():
            return found
    machine = "arm64" if platform.machine() in ("arm64", "aarch64") else "amd64"
    system = {"Darwin": "macos-arm64" if machine == "arm64" else "macos", "Linux": f"linux-{machine}"}.get(platform.system())
    download = about["downloads"].get(system)
    if not download:
        raise StoreError("There is no compiler for this computer. Use macOS or Linux.")
    print(f"Downloading the compiler, about 400 MB, to {cache}", flush=True)
    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=cache) as temp:
        archive, digest = Path(temp) / "compiler.tar.xz", hashlib.sha256()
        with urllib.request.urlopen(download["url"], timeout=60) as response, archive.open("wb") as file:
            while piece := response.read(1 << 20):
                digest.update(piece)
                file.write(piece)
        if digest.hexdigest() != download["sha256"]:
            raise StoreError("The compiler did not arrive in one piece")
        run("tar", "-xJf", archive, "-C", temp)
        (cache / version).mkdir(exist_ok=True)
        (Path(temp) / "riscv32-esp-elf").rename(cache / version / "riscv32-esp-elf")
    return cache / version / "riscv32-esp-elf" / "bin" / name


def describe(source, api):
    about = json.loads((source / "app.json").read_text())
    problem = None
    if about.get("id") != source.name or not re.fullmatch(r"[a-z0-9-]{1,32}", source.name):
        problem = "the id must be the folder's name: lowercase letters, digits and hyphens"
    elif not about.get("name") or not about.get("description"):
        problem = "name and description are missing"
    elif not re.fullmatch(r"\d+\.\d+\.\d+", about.get("version", "")):
        problem = "the version must look like 1.2.3"
    elif not isinstance(about.get("api"), int) or not 1 <= about["api"] <= api:
        problem = f"api must be a number up to {api}, which this SDK has"
    icon = (source / "icon.png").read_bytes()
    if icon[:8] != b"\x89PNG\r\n\x1a\n" or [int.from_bytes(icon[i:i + 4], "big") for i in (16, 20)] != [IMAGE_SIDE] * 2:
        problem = problem or f"icon.png must be {IMAGE_SIDE} x {IMAGE_SIDE} pixels"
    if problem:
        raise StoreError(f"{source.name}/app.json: {problem}")
    return about


def build(source, out, tool, sdk, key):
    about = describe(source, sdk["api"])
    objects, package = out / "objects", out / "package"
    shutil.rmtree(out, ignore_errors=True)
    objects.mkdir(parents=True)
    package.mkdir()
    options = [option.replace("{sdk}", str(SDK)) for option in sdk["options"]]
    includes = [f"-I{SDK}", f"-I{source / 'src'}"]
    code = sorted(path for path in (source / "src").rglob("*") if path.suffix in (".c", ".cpp"))

    def compile_one(path):
        to = objects / (path.relative_to(source).as_posix().replace("/", "_") + ".o" if path.is_relative_to(source) else f"sdk_{path.name}.o")
        is_c = path.suffix == ".c"
        run(str(tool).removesuffix("g++") + ("gcc" if is_c else "g++"), *options, *COMMON, *([] if is_c else CPP), *includes,
            f"-ffile-prefix-map={source.parent.parent}=.", f"-ffile-prefix-map={SDK}=sdk", "-c", path, "-o", to)
        return to

    # Only what the app uses of the kit stays in it: see --gc-sections. As a library, because what a file makes at the start would stay
    kit = sorted((SDK / "arxenal" / "src").glob("*.cpp")) if any(USES_KIT.search(path.read_text()) for path in (source / "src").rglob("*")
                                                             if path.suffix in (".cpp", ".hpp", ".h")) else []
    with ThreadPoolExecutor() as pool:
        compiled, parts = (list(pool.map(compile_one, paths)) for paths in ([*code, SDK / "runtime.cpp"], kit))
    for name in ("app.json", "icon.png"):
        shutil.copyfile(source / name, package / name)
    for name in FOLDERS:
        if (source / name).is_dir():
            shutil.copytree(source / name, package / name, ignore=shutil.ignore_patterns(".*"))

    tools = str(tool).removesuffix("g++")
    if parts:
        run(tools + "ar", "rcs", objects / "kit.a", *parts)
        compiled.append(objects / "kit.a")
    target = [option for option in options if option.startswith(("-march", "-mabi"))]
    full = out / "app.full.so"              # With names and lines, to look up a crash
    run(tool, *target, "-shared", "-nostdlib", "-nostartfiles", "-Wl,--gc-sections", "-Wl,-e,bos_start", "-Wl,-Bsymbolic",
        *compiled, "-o", full)
    offered = set((SDK / "exports.txt").read_text().split())
    missing = sorted({line.split()[-1] for line in run(tools + "nm", "-D", "-u", full).splitlines()} - offered)
    if missing:
        names = subprocess.run([tools + "c++filt"], input="\n".join(missing), capture_output=True, text=True).stdout
        raise StoreError(f"{source.name} uses what BonobOS doesn't offer to apps:\n{names}")
    run(tools + "strip", "--strip-unneeded", "--remove-section=.comment", "--remove-section=.dynamic",
        "--remove-section=.riscv.attributes", full, "-o", package / "app.so")
    sign(package, key)
    print(f"Built {about['id']} {about['version']}, {sum(map(size, package.rglob('*'))) // 1024} KB", flush=True)


def size(path):
    return path.stat().st_size if path.is_file() else 0


def listing(package):
    paths = sorted(path for path in package.rglob("*") if path.is_file() and path != package / "signature")
    return HEADER + "".join(
        f"{hashlib.sha256(path.read_bytes()).hexdigest()} {path.relative_to(package).as_posix()}\n" for path in paths)


def sign(package, key):
    with tempfile.TemporaryDirectory() as temp:
        unsigned = Path(temp) / "list"
        unsigned.write_text(listing(package))
        run(sys.executable, "-m", "espsecure", "sign-data", "--version", "2", "--keyfile", key,
            "--output", package / "signature", unsigned)


def signer(package):
    """What devices call the key that signed this"""
    return hashlib.sha256((package / "signature").read_bytes()[-BLOCK:][PUBLIC_KEY]).hexdigest()


def code_of(digest):
    return " ".join(digest[i:i + 4].upper() for i in range(0, 16, 4))


def make_key(path):
    run(sys.executable, "-m", "espsecure", "generate-signing-key", "--version", "2", "--scheme", "rsa3072", path)
    path.chmod(0o600)


def key_code(key):
    with tempfile.TemporaryDirectory() as temp:
        package = Path(temp)
        (package / "x").write_text("x")
        sign(package, key)
        return signer(package)


def pages(root, out, built):
    """The files devices ask for: index.json, and each package as it is"""
    about = json.loads((root / "store.json").read_text())
    shutil.rmtree(out, ignore_errors=True)
    entries, keys = [], set()
    for package in built:
        app = json.loads((package / "app.json").read_text())
        shutil.copytree(package, out / "apps" / app["id"])
        keys.add(signer(package))
        entries.append({**{name: app[name] for name in ("id", "name", "version", "api", "description")},
                        "size": sum(map(size, package.rglob("*"))), "digest": hashlib.sha256(listing(package).encode()).hexdigest()})
    if len(keys) != 1:
        raise StoreError("There is nothing to publish" if not keys else "The apps are signed with different keys")
    (out / "index.json").write_text(json.dumps({"format": 1, "name": about["name"], "key": keys.pop(), "apps": entries}, indent=1) + "\n")
    print(f"Made {out / 'index.json'} with {len(entries)} apps")


def check(root, sources, api):
    """What would only go wrong later, when publishing"""
    problems = []
    if not json.loads((root / "store.json").read_text()).get("name"):
        problems.append("store.json: name is missing")
    for source in sources:
        try:
            describe(source, api)
        except StoreError as error:
            problems.append(str(error))
    config, manifest = (root / "release-please-config.json"), (root / ".release-please-manifest.json")
    if config.is_file():
        packages, versions = json.loads(config.read_text())["packages"], json.loads(manifest.read_text())
        wanted = {f"apps/{source.name}" for source in sources}
        for path in sorted(wanted ^ set(packages)):
            problems.append(f"{config.name}: {path} {'is missing' if path in wanted else 'does not exist'}")
        for source in sources:
            version = json.loads((source / "app.json").read_text()).get("version")
            if versions.get(f"apps/{source.name}") != version:
                problems.append(f"{manifest.name}: apps/{source.name} should be {version}, as in its app.json")
    tracked = subprocess.run(["git", "-C", str(root), "ls-files", "*.pem"], capture_output=True, text=True).stdout.split()
    problems += [f"{path} is in Git. Anyone who can read it can sign apps. Make a new key." for path in tracked]
    if problems:
        raise StoreError("\n".join(problems))
    print(f"{len(sources)} apps look right")


def repository(root):
    """owner/name if the store is on GitHub, or empty"""
    url = subprocess.run(["git", "-C", str(root), "remote", "get-url", "origin"], capture_output=True, text=True).stdout.strip()
    found = re.fullmatch(r"(?:https://github\.com/|git@github\.com:)([\w.-]+/[\w.-]+?)(?:\.git)?", url)
    return found[1] if found else ""


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--root", type=Path, default=Path.cwd(), help="the store's folder")
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("key")
    commands.add_parser("test")
    commands.add_parser("check")
    command = commands.add_parser("add")
    command.add_argument("--key", type=Path, help=f"{KEY} if not given")
    command.add_argument("--address", help="the device's address, for Wi-Fi")
    commands.add_parser("pair").add_argument("address")
    for name in ("build", "install", "pages"):
        command = commands.add_parser(name)
        command.add_argument("apps", nargs="*")
        command.add_argument("--key", type=Path, help=f"{KEY} if not given")
        command.add_argument("--test-key", action="store_true", help="sign with a throwaway key, only to see if it builds")
        command.add_argument("--out", type=Path, help="dist/apps if not given")
        command.add_argument("--compiler", type=Path)
        if name == "install":
            command.add_argument("--address", help="the device's address, for Wi-Fi")
    args = parser.parse_args()
    root = args.root.resolve()
    sources = sorted(path.parent for path in root.glob("apps/*/app.json"))

    if args.command == "key":
        key = root / KEY
        if key.exists():
            print(f"{key} already exists")
        else:
            make_key(key)
            print(f"Made {key}. Keep a copy somewhere safe: without it, devices refuse updates of your apps.")
        print(f"Devices show this code for it: {code_of(key_code(key))}")
        return
    if args.command == "test":
        failed = [path.parent.parent.name for path in sorted(root.glob("apps/*/test/run.sh"))
                  if subprocess.run(["sh", path], env={**os.environ, "BONOBOS_SDK": str(SDK)}).returncode != 0]
        if failed:
            raise StoreError("Failed: " + ", ".join(failed))
        return

    sdk = json.loads((SDK / "sdk.json").read_text())
    if args.command == "check":
        check(root, sources, sdk["api"])
        return
    if args.command == "add":
        if not repository(root):
            raise StoreError("This store is not on GitHub yet")
        command = [sys.executable, SDK / "bonobos.py", *(["--address", args.address] if args.address else []), "store",
                   repository(root), "--store", json.loads((root / "store.json").read_text())["name"],
                   "--key", key_code(args.key or root / KEY)]
        sys.exit(subprocess.run([str(part) for part in command]).returncode)
    if args.command == "pair":
        sys.exit(subprocess.run([sys.executable, str(SDK / "bonobos.py"), "pair", args.address]).returncode)

    unknown = set(args.apps) - {source.name for source in sources}
    if unknown:
        raise StoreError("There is no app " + ", ".join(sorted(unknown)))
    tool = args.compiler or compiler(sdk["compiler"])
    out = (args.out or root / "dist" / "apps").resolve()
    with tempfile.TemporaryDirectory() as temp:
        key = args.key or root / KEY
        if args.test_key:
            key = Path(temp) / KEY
            make_key(key)
        if not key.is_file():
            raise StoreError(f"{key} is missing. `key` makes one, and --test-key builds without.")
        chosen = [source for source in sources if not args.apps or source.name in args.apps]
        for source in chosen:
            build(source, out / source.name, tool, sdk, key.resolve())
    built = [out / source.name / "package" for source in chosen]
    if args.command == "pages":
        pages(root, root / "dist" / "store", built)
    elif args.command == "install":
        command = [sys.executable, SDK / "bonobos.py", *(["--address", args.address] if args.address else []), "app",
                   "--store", json.loads((root / "store.json").read_text())["name"], "--repository", repository(root), *built]
        sys.exit(subprocess.run([str(part) for part in command]).returncode)


if __name__ == "__main__":
    try:
        main()
    except StoreError as error:
        sys.exit(str(error))
