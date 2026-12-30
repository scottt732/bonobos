#!/usr/bin/env python3
"""Use the device from this computer, by cable or Wi-Fi. The device's screen shows what is going on.

    tools/bonobos.py install          send what changed since the last time: files, apps and firmware
    tools/bonobos.py status           what the device runs, and what would change
    tools/bonobos.py app <folder>     send apps of a store, made by sdk/store.py build
    tools/bonobos.py wakeword <file>  add a microWakeWord model (.tflite, with its .json next to it)
    tools/bonobos.py log              what the device logged, also over Wi-Fi
    tools/bonobos.py store <repo>     let the device install apps of a store by itself
    tools/bonobos.py xlinx            set how the device reaches xlinx, from XLINX_MQTT__* (docs/xlinx.md)
    tools/bonobos.py tether           let the device use this computer's network by cable, VPN included
    tools/bonobos.py say "Testing"    show a notice for as long as this runs
    tools/bonobos.py pair 10.0.0.5    ask to be allowed over Wi-Fi (open Settings > System > Update first)
    tools/bonobos.py flash            rewrite the firmware by cable, for the first install or a repair
    tools/bonobos.py flash --files    also rewrite the app flash, keeping settings and apps

Build first, and load ESP-IDF's environment. It uses the cable when there is one, and otherwise the
address from the last `pair`. The messages are described in
docs/computer-link.md.
"""

import argparse
import atexit
import contextlib
import getpass
import glob
import hashlib
import hmac
import json
import os
import secrets
import select
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import zlib
from pathlib import Path

BUILD = Path(__file__).resolve().parent.parent / "firmware" / "build"
FIRMWARE = BUILD / "bonobos.bin"
FILES = BUILD / "apps_files"
APPS = BUILD / "apps"                       # <id>/package, see sdk/sdk.cmake
REMEMBERED = Path.home() / ".config" / "bonobos" / "computer.json"
WANTED = REMEMBERED.with_name("cable-wanted")
SYNCED = ("fonts", "licenses", "wakewords") # Folders that end up the same as in the build
KEPT = ("config.json", "stores.json", "apps", "data")      # What the device puts on the app flash itself
OFFSET, SIZE, BLOCK = 0x1100000, 15 * 1024 * 1024, 4096

PORT, BAUD = 8032, 2000000
MAGIC, HEADER = b"BOS\3", struct.Struct("<4sBBHI")
PIECE, WIFI_PIECE = 4096, 8192
PING_S = 2
SILENT_S = 90       # Saving a large app is the longest that the device says nothing


class DeviceError(Exception):
    pass


class NoAnswer(DeviceError):
    pass


class HungUp(DeviceError):
    pass


def say(text):
    print(time.strftime("%H:%M:%S"), text, flush=True)


# Connections

def want_cable():
    """The xlinx app, which may share this computer's network over the cable, lets go of it while this program runs"""
    WANTED.parent.mkdir(parents=True, exist_ok=True)
    WANTED.write_text(str(os.getpid()))
    atexit.register(WANTED.unlink, missing_ok=True)


class Cable:
    def __init__(self, port):
        import termios
        import serial
        self.name = port
        # Opening must not restart the device: both lines stay asserted, and closing leaves them so
        self.serial = serial.Serial()
        self.serial.port, self.serial.baudrate, self.serial.timeout = port, 115200, 0
        self.serial.dtr = self.serial.rts = True
        self.serial.exclusive = True        # Two programs would take each other's messages
        want_cable()
        until = time.monotonic() + (4 if os.path.exists(port) else 0)
        while not self.serial.is_open:
            try:
                self.serial.open()
            except serial.SerialException as error:
                if time.monotonic() > until:
                    raise DeviceError(f"Can't open {port}: {error}") from error
                time.sleep(0.2)
        settings = termios.tcgetattr(self.serial.fd)
        settings[2] &= ~termios.HUPCL
        termios.tcsetattr(self.serial.fd, termios.TCSANOW, settings)
        self.serial.baudrate = BAUD

    def read(self, seconds):
        select.select([self.serial.fd], [], [], seconds)
        return self.serial.read(65536)

    def write(self, data):
        self.serial.write(data)

    def close(self):
        self.serial.close()


class Network:
    def __init__(self, address):
        self.name = address
        try:
            self.socket = socket.create_connection((address, PORT), timeout=5)
        except OSError as error:
            raise NoAnswer(f"Can't reach the device at {address}: {error}") from error
        self.socket.settimeout(30)
        self.socket.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)

    def read(self, seconds):
        if not select.select([self.socket], [], [], seconds)[0]:
            return b""
        try:
            data = self.socket.recv(65536)
        except OSError as error:
            raise HungUp(f"The connection to the device was lost: {error}") from error
        if not data:
            raise HungUp("The device closed the connection")
        return data

    def write(self, data):
        try:
            self.socket.sendall(data)
        except OSError as error:
            raise HungUp(f"The connection to the device was lost: {error}") from error

    def close(self):
        self.socket.close()


def checksum(message):
    return struct.pack("<I", zlib.crc32(message))


class Device:
    def __init__(self, connection, remembered=None, keep_alive=True):
        self.connection = connection
        self.lock = threading.RLock()
        self.buffer = b""
        self.sign, self.check, self.tag_size = checksum, checksum, 4
        # Not from 1, or the device could take it for a repeated request from the last time
        self.number = secrets.randbelow(1 << 31) + 1
        self.about = self.hello(remembered)
        self.closing = threading.Event()
        if keep_alive:
            threading.Thread(target=self.keep_alive, daemon=True).start()

    def hello(self, remembered):
        nonce = secrets.token_hex(16)
        about = self.request("hello", id=remembered["id"] if remembered else "", nonce=nonce, patience=2, tries=3)
        if about.get("known"):
            key = bytes.fromhex(remembered["keys"].get(about["device"], ""))
            session = hmac.digest(key, (about["nonce"] + nonce).encode(), "sha256")

            def tagger(direction):
                count = 0

                def tag(message):
                    nonlocal count
                    message = direction + struct.pack("<I", count) + message
                    count += 1
                    return hmac.digest(session, message, "sha256")[:16]
                return tag
            self.sign, self.check, self.tag_size = tagger(b"c"), tagger(b"k"), 16
        return about

    def keep_alive(self):
        # So that the device doesn't take a quiet moment for a lost connection
        while not self.closing.wait(PING_S):
            with contextlib.suppress(Exception), self.lock:
                if not self.closing.is_set():
                    self.request("ping")

    def send(self, kind, number, payload, flags=0):
        message = HEADER.pack(MAGIC, ord(kind), flags, len(payload), number) + payload
        self.connection.write(message + self.sign(message))

    def receive(self, seconds):
        """The next message as (type, flags, number, payload), or None"""
        until = time.monotonic() + seconds
        while True:
            start = self.buffer.find(MAGIC)
            self.buffer = self.buffer[start:] if start >= 0 else self.buffer[-3:]
            if start >= 0 and len(self.buffer) >= HEADER.size:
                _, kind, flags, size, number = HEADER.unpack_from(self.buffer)
                end = HEADER.size + size
                if len(self.buffer) >= end + self.tag_size:
                    if self.check(self.buffer[:end]) == self.buffer[end:end + self.tag_size]:
                        payload = self.buffer[HEADER.size:end]
                        self.buffer = self.buffer[end + self.tag_size:]
                        if chr(kind) == "x":
                            raise DeviceError(payload.decode())
                        return chr(kind), flags, number, payload
                    self.buffer = self.buffer[1:]
                    continue
            left = until - time.monotonic()
            data = self.connection.read(max(left, 0))
            if not data and left <= 0:
                return None
            self.buffer += data

    def request(self, what, patience=5, tries=12, **more):
        """Does it once, however often it has to be asked"""
        with self.lock:
            self.number += 1
            number, payload = self.number, json.dumps({"do": what, **more}).encode()
            # Repeating is for the cable, where a message can get lost
            signed = self.tag_size > 4
            for _ in range(1 if signed else tries):
                self.send("R", number, payload)
                until = time.monotonic() + (patience * tries if signed else patience)
                while (left := until - time.monotonic()) > 0:
                    message = self.receive(left)
                    if message and message[0] == "r" and message[2] == number:
                        reply = json.loads(message[3])
                        if "error" in reply:
                            raise DeviceError(reply["error"])
                        return reply
            raise NoAnswer("The device doesn't answer")

    def ask(self, what, **more):
        """For what the person has to allow on the device first. Waits as long as they take, and lets the device know that it does."""
        with self.lock:
            self.number += 1
            number, payload = self.number, json.dumps({"do": what, **more}).encode()
            heard = time.monotonic()
            while time.monotonic() - heard < SILENT_S:
                self.send("R", number, payload)             # Again is not twice: the device knows the number
                until = time.monotonic() + PING_S
                while (left := until - time.monotonic()) > 0:
                    message = self.receive(left)
                    if message:
                        heard = time.monotonic()
                    if message and message[0] == "r" and message[2] == number:
                        reply = json.loads(message[3])
                        if "error" in reply:
                            raise DeviceError(reply["error"])
                        return reply
            raise NoAnswer("The device stopped answering")

    def transfer(self, what, data, first, last, **more):
        """Sends a file or firmware, shown as the given part of the whole in percent"""
        with self.lock:
            self.request(what, size=len(data), crc=zlib.crc32(data), **{"from": first, "to": last}, **more)
            window, sent, taken, heard, restarted = self.about["window"], 0, 0, time.monotonic(), 0
            piece = PIECE if self.tag_size == 4 else WIFI_PIECE
            while taken < len(data):
                waiting = sent == len(data) or sent - taken + piece > window
                if not waiting:
                    self.send("D", sent, data[sent:sent + piece], restarted)
                    sent, restarted = min(sent + piece, len(data)), 0
                message = self.receive(1 if waiting else 0)
                if message and message[0] == "a":
                    heard = time.monotonic()
                    _, again, taken, _ = message
                    if again:
                        sent = taken
                elif waiting and not message and self.tag_size == 4:
                    sent, restarted = taken, 1          # Lost on the way
                if time.monotonic() - heard > 30:
                    raise NoAnswer("The device stopped answering")
            self.request("commit", patience=10, tries=18)

    def show(self, title, text="", percent=-1, can_stop=False):
        self.request("show", title=title, text=text, percent=percent, can_stop=can_stop)

    def close(self, title="", text="", error=""):
        """Ends with a short "done" screen, with a problem, or silently"""
        with self.lock:
            self.closing.set()
            with contextlib.suppress(DeviceError, OSError):
                self.request("done", title=title, text=text, error=error, patience=1, tries=3)
            self.connection.close()

    def leave(self):
        """Without a word, after the device was told to restart or that its firmware will stop"""
        with self.lock:
            self.closing.set()
            self.connection.close()

    def __enter__(self):
        return self

    def __exit__(self, kind, error, _):
        if not self.closing.is_set():
            if kind is None:
                self.close()
            elif issubclass(kind, KeyboardInterrupt):
                self.close(error="Stopped on the computer.")
            else:
                self.close(error=str(error) if issubclass(kind, DeviceError) else "Something failed on the computer.")


def load():
    if REMEMBERED.is_file():
        return json.loads(REMEMBERED.read_text())
    return {"id": secrets.token_hex(6), "keys": {}}


def save(remembered):
    REMEMBERED.parent.mkdir(parents=True, exist_ok=True)
    with open(os.open(REMEMBERED, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "w") as file:
        json.dump(remembered, file)


def find_port():
    ports = glob.glob("/dev/cu.usbmodem*") + glob.glob("/dev/ttyACM*")
    return ports[0] if len(ports) == 1 else None


def connect(args):
    remembered = load()
    port = args.port or (None if args.address else find_port())
    if port:
        return Device(Cable(port))
    address = args.address or remembered.get("address")
    if not address:
        raise DeviceError("No cable found. For Wi-Fi, run `pair` with the device's address first.")
    device = Device(Network(address), remembered)
    if not device.about["known"]:
        device.close()
        raise DeviceError("This computer is not allowed yet. Run `pair` first.")
    if not key_fits(device):
        raise DeviceError("The device has another key for this computer. Run `pair` again.")
    return device


def key_fits(device):
    """Whether both have the same key. If not, the device hangs up without a word."""
    try:
        device.request("ping")
        return True
    except HungUp:
        device.leave()
        return False


# Commands

def pair(args):
    from cryptography.hazmat.primitives.asymmetric import ec
    from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat
    remembered = load()
    name = args.name or socket.gethostname().removesuffix(".local")
    device = Device(Network(args.address), remembered)
    if device.about["known"] and not key_fits(device):
        # Without telling who this is, so that the device takes a new key
        device = Device(Network(args.address))
    with device:
        if not device.about["known"]:
            private = ec.generate_private_key(ec.SECP256R1())
            ours = private.public_key().public_bytes(Encoding.X962, PublicFormat.UncompressedPoint)
            say("Tap Allow on the device")
            reply = device.ask("pair", id=remembered["id"], name=name, public=ours.hex())
            theirs = bytes.fromhex(reply["public"])
            secret = private.exchange(ec.ECDH(), ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), theirs))
            remembered["keys"][device.about["device"]] = hmac.digest(
                secret, b"bonobos computer" + ours + theirs, hashlib.sha256).hex()
    remembered["address"] = args.address
    save(remembered)
    say("Allowed")


def build_id(firmware):
    return firmware[176:208].hex()          # app_elf_sha256 in the app description


def digest(package):
    """What the device calls this version of an app: its signed list of files, without the filling"""
    return hashlib.sha256((package / "signature").read_bytes()[:-BLOCK].rstrip(b"\xff")).hexdigest()


def changes(device):
    """(files to send, files to remove, apps to send as folders, firmware to send or None)"""
    if not FIRMWARE.is_file():
        raise DeviceError("Build the firmware first")
    firmware = FIRMWARE.read_bytes()
    reply = device.request("list", patience=30, tries=2)
    there, apps_there = reply["files"], reply.get("apps", {})
    here = {}
    for folder in SYNCED:
        if folder not in reply.get("folders", ("fonts", "licenses")):
            continue                            # Firmware that doesn't know it yet. `install` again after the update.
        for path in sorted((FILES / folder).rglob("*")):
            if path.is_file() and not path.name.startswith("."):
                here[path.relative_to(FILES).as_posix()] = path.read_bytes()
    changed = {name: data for name, data in here.items() if there.get(name) != [len(data), zlib.crc32(data)]}
    # Wake words that someone added stay
    extra = sorted(name for name in set(there) - set(here) if not name.startswith("wakewords/"))
    apps = [package for package in sorted(APPS.glob("*/package")) if apps_there.get(package.parent.name) != digest(package)]
    return changed, extra, apps, None if build_id(firmware) == device.about["build"] else firmware


def version_of(firmware):
    return firmware[48:80].split(b"\0")[0].decode(errors="replace")


def wakeword(args):
    model = Path(args.model)
    about = model.with_suffix(".json")
    if model.suffix != ".tflite" or not model.is_file():
        raise DeviceError("This needs the .tflite file of a microWakeWord model.")
    if not about.is_file():
        raise DeviceError(f"{about.name} is missing. It says how sure the device has to be.")
    with connect(args) as device:
        for number, path in enumerate((about, model)):      # The model last, as it is what counts
            device.show("Adding a wake word", model.stem, number * 50)
            device.transfer("put", path.read_bytes(), number * 50, number * 50 + 50, path=f"wakewords/{path.name}")
        device.close("Done", "Pick it in Settings > Home Assistant > Voice.")
    say(f"Added {model.stem}. Pick it in Settings > Home Assistant > Voice.")


def log(args):
    """Over Wi-Fi this doesn't need the cable, and it shows what was logged before it was started"""
    with connect(args) as device:
        position = 0
        while True:
            reply = device.request("log", **{"from": position})
            print(reply["text"], end="", flush=True)
            position = reply["next"]
            if not reply["text"]:
                if not args.follow:
                    return
                time.sleep(1)


def status(args):
    with connect(args) as device:
        changed, extra, apps, firmware = changes(device)
        print(f"Device {device.about['device']} on {device.connection.name} runs {device.about['version']}")
        print(f"Firmware: {'install ' + version_of(firmware) if firmware else 'up to date'}")
        print(f"Files: {len(changed)} to send ({sum(map(len, changed.values())) // 1024} KB), {len(extra)} to remove")
        print(f"Apps: {', '.join(f'install {app.parent.name} {about_app(app)["version"]}' for app in apps) or 'up to date'}")


def about_app(package):
    return json.loads((package / "app.json").read_text())


def install(args):
    with connect(args) as device:
        say(f"Connected to {device.connection.name}")
        changed, extra, apps, firmware = changes(device)
        if args.files_only:
            firmware = None
        # Apps that need the new firmware go after it
        later = [app for app in apps if about_app(app)["api"] > device.about.get("api", 0)]
        apps = [app for app in apps if app not in later]
        if not changed and not extra and not apps and not firmware:
            say("These apps need newer firmware: " + ", ".join(app.parent.name for app in later) if later
                else "Nothing to install")
            return
        started = time.monotonic()
        parts = {app: {path.relative_to(app).as_posix(): path.read_bytes() for path in app.rglob("*") if path.is_file()}
                 for app in apps}
        total = sum(map(len, changed.values())) + sum(len(data) for files in parts.values() for data in files.values())
        total += len(firmware or b"")
        done = 0
        keep = "Keep the device switched on."
        for name in extra:
            device.show("Installing files", keep, 0)
            say(f"Removing {name}")
            device.request("remove", path=name)
        for name, data in changed.items():
            first = 100 * done // total
            device.show("Installing files", Path(name).stem, first, can_stop=True)
            done += len(data)
            say(f"Sending {name}")
            device.transfer("put", data, first, 100 * done // total, path=name)
        for app, files in parts.items():
            about = about_app(app)
            device.show("Installing apps", about["name"], 100 * done // total, can_stop=True)
            say(f"Sending app {about['id']} {about['version']}")
            for name, data in files.items():
                first = 100 * done // total
                done += len(data)
                device.transfer("put", data, first, 100 * done // total, path=f"apps/.new-{about['id']}/{name}")
            device.request("app", id=about["id"], patience=20, tries=3)
        if not firmware:
            device.close("Done", "Everything is installed.")
            say(f"Installed in {time.monotonic() - started:.0f} s")
            return
        version = version_of(firmware)
        first = 100 * done // total
        device.show("Updating", f"Installing {version}. {keep}", first, can_stop=True)
        say(f"Sending firmware {version}")
        device.transfer("firmware", firmware, first, 100)
        device.request("restart")
        device.leave()
        say(f"Installed in {time.monotonic() - started:.0f} s. The device is restarting")
    said = first_start(args)
    for _ in range(20):
        with contextlib.suppress(DeviceError, OSError), connect(args) as device:
            if device.about["build"] == build_id(firmware):
                say(f"The device runs {version}")
            else:
                say(f"The device went back to {device.about['version']}")
                if said:
                    log = Path(tempfile.gettempdir()) / f"bonobos-{version}-{time.strftime('%H%M%S')}.log"
                    log.write_bytes(said)
                    say(f"What it said until then is in {log}")
                return
            break
        time.sleep(2)
    else:
        raise DeviceError("The device did not come back after restarting")
    if later:
        install(args)


def first_start(args):
    """What the device says over the cable until it is up. If new firmware crashes, that is the only trace of it."""
    if args.address:
        time.sleep(6)
        return b""
    said, end = b"", time.monotonic() + 20
    with contextlib.suppress(DeviceError, OSError), contextlib.closing(Cable(args.port or find_port())) as cable:
        while time.monotonic() < end and b"updater: Running" not in said:
            said += cable.read(0.2)
    return said


def app(args):
    """Sends built apps, also of a store the device doesn't know yet: it asks"""
    packages = [Path(folder).resolve() for folder in args.packages]
    for package in packages:
        if not (package / "signature").is_file():
            raise DeviceError(f"{package} is not a built app")
    with connect(args) as device:
        apps_there = device.request("list", patience=30, tries=2).get("apps", {})
        packages = [package for package in packages if apps_there.get(about_app(package)["id"]) != digest(package)]
        if not packages:
            say("Nothing to install")
            return
        for at, package in enumerate(packages):
            about = about_app(package)
            if about["api"] > device.about.get("api", 0):
                raise DeviceError(f"{about['name']} needs newer firmware")
            first, last = 100 * at // len(packages), 100 * (at + 1) // len(packages)
            device.show("Installing apps", about["name"], first, can_stop=True)
            say(f"Sending app {about['id']} {about['version']}")
            files = [path for path in sorted(package.rglob("*")) if path.is_file()]
            for i, path in enumerate(files):
                name = path.relative_to(package).as_posix()
                device.transfer("put", path.read_bytes(), first + (last - first) * i // len(files),
                              first + (last - first) * (i + 1) // len(files), path=f"apps/.new-{about['id']}/{name}")
            if at == 0:
                say("If the device asks, compare the code and tap Allow")
            device.ask("app", id=about["id"], store=args.store, repository=args.repository)
        device.close("Done", "Everything is installed.")
        say("Installed")


def store(args):
    with connect(args) as device:
        device.show("Adding a store", args.store, -1)
        say("If the device asks, compare the code and tap Allow")
        device.ask("store", key=args.key, store=args.store, repository=args.repository)
        device.close("Done", f"{args.store} is in Market.")
        say("Added")


def xlinx_settings(args, environment):
    """What the device keeps, from the variables the xlinx engine reads: HOST, PORT (1883 unless set), USE_TLS for
    mqtts://, USERNAME and PASSWORD. Without the last it asks."""
    if args.off:
        return {"xlinx.uri": ""}
    host = environment.get("XLINX_MQTT__HOST", "")
    port = environment.get("XLINX_MQTT__PORT", "1883")
    # The values the engine takes as true
    tls = environment.get("XLINX_MQTT__USE_TLS", "").strip().lower() in ("1", "true", "t", "yes", "y", "on")
    uri = args.uri or (f"{'mqtts' if tls else 'mqtt'}://{host}:{port}" if host else "")
    if not uri.startswith(("mqtt://", "mqtts://")):
        raise DeviceError("Set XLINX_MQTT__HOST, or pass --uri with mqtt:// or mqtts://.")
    if "@" in uri:                          # Other programs can see a command line, and the shell keeps it
        raise DeviceError("Leave the account out of the address, and set XLINX_MQTT__USERNAME instead.")
    username = "" if args.anonymous else environment.get("XLINX_MQTT__USERNAME", "")
    if not username and not args.anonymous:
        raise DeviceError("Set XLINX_MQTT__USERNAME, or pass --anonymous for a broker without accounts.")
    password = environment.get("XLINX_MQTT__PASSWORD") if username else ""
    if password is None:
        if not sys.stdin.isatty():
            raise DeviceError("Set XLINX_MQTT__PASSWORD, or run this in a terminal to be asked.")
        password = getpass.getpass(f"Password of {username} on {uri}: ")
    return {
        "xlinx.uri": uri,
        "xlinx.username": username,
        "xlinx.password": password,
        "xlinx.prefix": args.prefix,
    }


def xlinx(args):
    values = xlinx_settings(args, os.environ)
    with connect(args) as device:
        if values.get("xlinx.password") and not isinstance(device.connection, Cable):
            raise DeviceError("Connect the cable for this: over Wi-Fi the broker's password could be read by others.")
        for key, value in values.items():
            device.request("config", key=key, value=value)
        device.request("restart")
        device.leave()
    if args.off:
        say("The link to xlinx is off. The device is restarting")
    else:
        say(f"Set to {values['xlinx.uri']} as {values['xlinx.username'] or 'nobody'}. The device is restarting")


def tether(args):
    import termios
    if args.address:
        raise DeviceError("The network is shared over the cable only")
    told = None
    while True:
        # Goes on after the cable was pulled out, the device restarted or was busy
        try:
            port = args.port or find_port()
            if not port or not os.path.exists(port):
                raise NoAnswer("No cable found")
            with Device(Cable(port), keep_alive=False) as device:
                told = None
                share_network(device, args.log, tuple(args.own_port or [8000]))
        except (DeviceError, OSError, termios.error) as error:
            if told != str(error):
                told = str(error)
                say(f"{told}. Trying again until Ctrl-C")
            time.sleep(1)


def share_network(device, with_log, own_ports):
    """Until interrupted, or NoAnswer"""
    import tether as cable
    passing = cable.Network(lambda packet: device.send("N", 0, packet),
                            may_reach=lambda address, port: cable.allowed(address, port, own_ports))
    asked, heard, log_from, waiting = 0, time.monotonic(), 0, {}
    on = False
    try:
        while True:
            now = time.monotonic()
            if now - asked >= (0.5 if with_log else PING_S):
                # Also shows that this computer is still there, and comes back after a restart of the device
                asked = now
                waiting.clear()
                for what, more in [("tether", {}), *([("log", {"from": log_from})] if with_log else [])]:
                    device.number += 1
                    waiting[device.number] = what
                    device.send("R", device.number, json.dumps({"do": what, **more}).encode())
            readers, writers = passing.waits_for()
            ready = select.select([device.connection.serial.fd, *readers], writers, [], 0.1)
            while message := device.receive(0):
                kind, _, number, payload = message
                heard = time.monotonic()
                if kind == "N":
                    passing.receive(payload)
                elif kind == "r" and (what := waiting.pop(number, None)):
                    reply = json.loads(payload)
                    if "error" in reply:
                        raise DeviceError(reply["error"])
                    if what == "log":
                        print(reply["text"], end="", flush=True)
                        log_from = reply["next"]
                    elif not on:
                        on = True
                        say("The device uses this computer's network. Its apps can reach what this computer reaches, "
                            "VPN included. Stop with Ctrl-C")
            if time.monotonic() - heard > 8:
                raise NoAnswer("The device doesn't answer")
            passing.work(*ready[:2])
    finally:
        passing.close()


def notice(args):
    with connect(args) as device:
        device.show(args.title, args.text, args.percent)
        with contextlib.suppress(KeyboardInterrupt):
            time.sleep(args.seconds)
        device.close(args.done)


def flash(args):
    port = args.port or find_port()
    if not port:
        raise DeviceError("Connect the cable, or give --port")
    # The screen keeps its last picture while the firmware is stopped, so make it a useful one
    try:
        with Device(Cable(port)) as device:
            device.request("service")
            device.leave()
    except NoAnswer:
        say("The device can't show a notice; going on without")
    esptool = [sys.executable, "-m", "esptool", "--chip", "esp32p4", "-p", port]
    with tempfile.TemporaryDirectory() as temp:
        if args.files:
            image = app_flash(esptool, Path(temp))
            subprocess.run([*esptool, "-b", "921600", "--after", "no-reset", "write-flash", hex(OFFSET), str(image)], check=True)
        subprocess.run([*esptool, "-b", "460800", "write-flash", "@flash_args"], check=True, cwd=BUILD)
    say("Installed")


def app_flash(esptool, temp):
    """An image with the built files and what the device has put there itself"""
    littlefs = [str(next(BUILD.glob("**/littlefs_py_venv")) / "bin" / "python"), "-m", "littlefs"]
    old_image, new_image, old, new = temp / "old.bin", temp / "new.bin", temp / "old", temp / "new"
    say("Reading what is on the device, which takes about 4 minutes")
    subprocess.run([*esptool, "-b", "921600", "--after", "no-reset", "read-flash", hex(OFFSET), hex(SIZE), str(old_image)], check=True)
    shutil.copytree(FILES, new)
    # An erased partition has nothing to keep. Anything else that can't be read stops here.
    if old_image.read_bytes().strip(b"\xff"):
        subprocess.run([*littlefs, "extract", str(old_image), str(old), f"--block-size={BLOCK}"], check=True)
        for name in KEPT:
            source = old / name
            if source.is_dir():
                shutil.copytree(source, new / name, dirs_exist_ok=True)
            elif source.exists():
                shutil.copy2(source, new / name)
            else:
                continue
            say(f"Keeping {name}")
    for package in APPS.glob("*/package"):
        shutil.rmtree(new / "apps" / package.parent.name, ignore_errors=True)
        shutil.copytree(package, new / "apps" / package.parent.name)
    subprocess.run([*littlefs, "create", str(new), str(new_image), f"--fs-size={SIZE}", "--name-max=64",
                    f"--block-size={BLOCK}"], check=True)
    return new_image


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--port", help="the cable's serial port")
    parser.add_argument("--address", help="use Wi-Fi, with the device at this address")
    commands = parser.add_subparsers(dest="command", required=True)
    command = commands.add_parser("install")
    command.add_argument("--files-only", action="store_true")
    command.set_defaults(run=install)
    command = commands.add_parser("app")
    command.add_argument("packages", nargs="+", help="folders made by store.py build")
    command.add_argument("--store", default="A computer's apps", help="what the device calls who signed them")
    command.add_argument("--repository", default="", help="where the device finds updates: owner/name on GitHub")
    command.set_defaults(run=app)
    command = commands.add_parser("store")
    command.add_argument("repository", help="owner/name on GitHub")
    command.add_argument("--store", required=True, help="its name")
    command.add_argument("--key", required=True, help="the digest of its key")
    command.set_defaults(run=store)
    command = commands.add_parser("xlinx")
    command.add_argument("--uri", help="the broker, such as mqtt://192.0.2.1:1883, instead of XLINX_MQTT__HOST")
    command.add_argument("--prefix", default="xlinx", help="what the topics start with")
    command.add_argument("--anonymous", action="store_true", help="the broker has no accounts")
    command.add_argument("--off", action="store_true", help="stop using xlinx")
    command.set_defaults(run=xlinx)
    commands.add_parser("status").set_defaults(run=status)
    command = commands.add_parser("wakeword")
    command.add_argument("model", help="the .tflite file")
    command.set_defaults(run=wakeword)
    command = commands.add_parser("log")
    command.add_argument("--follow", action="store_true", help="keep showing what is added")
    command.set_defaults(run=log)
    command = commands.add_parser("tether")
    command.add_argument("--log", action="store_true", help="show what the device logs meanwhile")
    command.add_argument("--own-port", type=int, action="append", metavar="PORT",
                         help="what the device may reach on this computer itself (8000, the xlinx engine, unless given)")
    command.set_defaults(run=tether)
    command = commands.add_parser("say")
    command.add_argument("title")
    command.add_argument("--text", default="")
    command.add_argument("--percent", type=int, default=-1)
    command.add_argument("--seconds", type=float, default=1e6)
    command.add_argument("--done", default="Done", help="title of the last screen")
    command.set_defaults(run=notice)
    command = commands.add_parser("pair")
    command.add_argument("address")
    command.add_argument("--name", help="what the device calls this computer")
    command.set_defaults(run=pair)
    command = commands.add_parser("flash")
    command.add_argument("--files", action="store_true")
    command.set_defaults(run=flash)
    args = parser.parse_args()
    try:
        args.run(args)
    except DeviceError as error:
        sys.exit(f"{error}")
    except KeyboardInterrupt:
        sys.exit(130)


if __name__ == "__main__":
    main()
