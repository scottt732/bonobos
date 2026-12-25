"""Each way a connection fails, against a Mosquitto of its own and things that aren't one.

`run.sh` starts it with the program and a folder for its files.
"""

import contextlib
import os
import shutil
import socket
import subprocess
import sys
import threading
import time
from collections.abc import Callable
from pathlib import Path

PROGRAM, WORK = sys.argv[1], Path(sys.argv[2])
HTTP = b"HTTP/1.1 400 Bad Request\r\n\r\n"
FREE = 18969  # Nothing listens there
MOSQUITTO = shutil.which("mosquitto", path="/opt/homebrew/sbin:/usr/sbin:/usr/bin")
failed: list[str] = []


def broker(port: int, *settings: str) -> subprocess.Popen[bytes]:
    config = WORK / f"{port}.conf"
    lines = [f"listener {port} 127.0.0.1", "persistence false", *settings]
    _ = config.write_text("\n".join(lines) + "\n")
    assert MOSQUITTO
    with (WORK / f"{port}.log").open("w") as log:
        process = subprocess.Popen([MOSQUITTO, "-c", config], stdout=log, stderr=log)
    for _ in range(50):
        with socket.socket() as probe:
            if probe.connect_ex(("127.0.0.1", port)) == 0:
                return process
        time.sleep(0.1)
    raise SystemExit("Mosquitto doesn't start")


def serve(port: int, talk: Callable[[socket.socket], None]) -> None:
    server = socket.create_server(("127.0.0.1", port))

    def accept() -> None:
        while True:
            client, _ = server.accept()
            threading.Thread(target=talk, args=(client,), daemon=True).start()

    threading.Thread(target=accept, daemon=True).start()


def leads_to(port: int, target: int) -> Callable[[], None]:
    """Passes everything on. The answer shuts it for new connections only."""
    server = socket.create_server(("127.0.0.1", port))
    server.settimeout(0.05)
    shut = threading.Event()

    def pass_on(source: socket.socket, to: socket.socket) -> None:
        with contextlib.suppress(OSError):
            while data := source.recv(4096):
                to.sendall(data)
        with contextlib.suppress(OSError):
            to.shutdown(socket.SHUT_WR)

    def accept() -> None:
        while not shut.is_set():
            with contextlib.suppress(TimeoutError):
                client, _ = server.accept()
                client.setblocking(True)
                far = socket.create_connection(("127.0.0.1", target))
                for pair in ((client, far), (far, client)):
                    threading.Thread(target=pass_on, args=pair, daemon=True).start()
        server.close()

    threading.Thread(target=accept, daemon=True).start()
    return shut.set


def stays_silent(client: socket.socket) -> None:
    with contextlib.suppress(ConnectionResetError):
        while client.recv(1000):
            pass


def answers_as_website(client: socket.socket) -> None:
    _ = client.recv(1000)
    client.sendall(HTTP)
    stays_silent(client)


def hangs_up(client: socket.socket) -> None:
    _ = client.recv(1000)
    client.close()


def refuses_topics(client: socket.socket) -> None:
    """Lets everyone in, and answers each SUBSCRIBE with a no."""
    _ = client.recv(1000)
    client.sendall(bytes([0x20, 2, 0, 0]))
    while head := client.recv(1):
        length, shift = 0, 0
        while True:
            byte = client.recv(1)[0]
            length |= (byte & 127) << shift
            shift += 7
            if byte < 128:
                break
        body = b""
        while len(body) < length:
            body += client.recv(length - len(body))
        if head[0] == 0x82:
            client.sendall(bytes([0x90, 3, body[0], body[1], 0x80]))


def check(
    name: str,
    uri: str,
    want: list[str],
    seconds: float = 3,
    tries: int | None = None,
    meanwhile: Callable[[], None] | None = None,
    moves: int | None = None,
    **settings: str,
) -> None:
    """want: what it says after "out", in this order. tries: refused sign-ins.

    moves: how often it goes to another network, which may be too short for an "out".
    """
    env = {"URI": uri, "SECONDS": str(seconds), **settings}
    if meanwhile:
        threading.Thread(target=meanwhile, daemon=True).start()
    ran = subprocess.run(
        [PROGRAM], env=env, capture_output=True, text=True, timeout=seconds + 20
    )
    _ = (WORK / f"{name.replace(' ', '-')}.log").write_text(ran.stdout + ran.stderr)
    lines = ran.stdout.splitlines()
    got = [line.removeprefix("STATE ") for line in lines if line.startswith("STATE ")]
    if got[:1] == ["out"]:
        del got[0]
    refused = sum("xlinx: login.refused" in line for line in lines)
    if moves is not None:
        moved = sum("moving to another network" in line for line in lines)
        entered = sum("xlinx: connected" in line for line in lines)
        got = sorted({state for state in got if state != "out"})
        got += [] if (moved, entered) == (moves, moves + 1) else [f"moved {moved}"]
    if got == want and tries in (None, refused):
        print(f"ok: {name}", flush=True)
    else:
        failed.append(name)
        print(f"FAILED: {name}: {got}, refused {refused} times", flush=True)


def main() -> None:
    logins = WORK / "logins"
    logins.touch(mode=0o600)
    tool = shutil.which("mosquitto_passwd", path="/opt/homebrew/bin:/usr/bin")
    assert tool
    _ = subprocess.run([tool, "-b", logins, "knob", "right"], check=True)
    certificate, key = WORK / "certificate.pem", WORK / "key.pem"
    make = "openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj /CN=test"
    _ = subprocess.run(
        [*make.split(), "-addext", "subjectAltName=IP:127.0.0.1"]
        + ["-keyout", str(key), "-out", str(certificate)],
        check=True,
        stderr=subprocess.DEVNULL,
    )
    anyone = "allow_anonymous true"
    brokers = [
        broker(18960, "allow_anonymous false", f"password_file {logins}"),
        broker(18961, anyone, f"certfile {certificate}", f"keyfile {key}"),
        broker(18962, anyone),
    ]
    serve(18963, stays_silent)
    serve(18964, answers_as_website)
    serve(18965, hangs_up)
    serve(18966, refuses_topics)
    here, safe = "mqtt://127.0.0.1", "mqtts://127.0.0.1"
    right = {"LOGIN": "knob", "PASSWORD": "right"}
    wrong = {"LOGIN": "knob", "PASSWORD": "wrong"}
    gone, never = WORK / "gone", WORK / "never"
    never.touch()
    cable, seen = WORK / "cable", WORK / "seen"
    cable.unlink(missing_ok=True)

    def lose_the_network() -> None:
        time.sleep(2)
        gone.touch()
        brokers[2].kill()

    def start_again() -> None:
        time.sleep(2)
        brokers[2].terminate()
        time.sleep(4)
        brokers[2] = broker(18962, anyone)

    def plug_in() -> None:
        time.sleep(2)
        cable.touch()

    shut = leads_to(18967, 18962)

    def plug_in_the_wrong_one() -> None:
        time.sleep(1.5)
        shut()
        time.sleep(0.5)
        cable.touch()

    def lend_the_cable() -> None:
        time.sleep(2)
        for _ in range(3):
            cable.touch()
            time.sleep(1.2)
            cable.unlink()
            time.sleep(0.3)

    listen = shutil.which("mosquitto_sub", path="/opt/homebrew/bin:/usr/bin")
    assert listen
    topic = "xlinx/devices/knob-test/v1/availability"

    try:
        check("it gets in", f"{here}:18960", ["in"], **right)
        check("a wrong password", f"{here}:18960", ["login.refused"], **wrong)
        check("no login", f"{here}:18960", ["login.needed"])
        refused = f"{here}:18960", ["login.refused"]
        check("the next try is late", *refused, seconds=20, tries=1, **wrong)
        check("or at a press", *refused, seconds=6, tries=2, PRESS_AT="3", **wrong)
        check("and comes by itself", *refused, seconds=33, tries=2, **wrong)
        check("a closed port", f"{here}:{FREE}", ["network.refused"])
        check("no such name", "mqtt://nobody.invalid", ["name.unknown"])
        check("no answer", f"{here}:18963", ["broker.silent"], seconds=13)
        check("a website", f"{here}:18964", ["broker.not_mqtt"])
        check("it hangs up", f"{here}:18965", ["broker.closed"])
        check("a refused topic", f"{here}:18966", ["in", "rights.read"])
        check("its own certificate", f"{safe}:18961", ["tls.unknown_issuer"])
        check("no encryption there", f"{safe}:18964", ["tls.not_spoken"])
        check("a plain broker, encrypted", f"{safe}:18962", ["tls.other"])
        check(
            "no network", f"{here}:{FREE}", ["wifi.not_joined"], NO_NETWORK=str(never)
        )
        with seen.open("w") as out:
            listener = subprocess.Popen(
                [listen, "-p", "18962", "-t", topic], stdout=out
            )
            check(
                "a cable goes in",
                f"{here}:18962",
                ["in"],
                seconds=9,
                meanwhile=plug_in,
                moves=1,
                CABLE=str(cable),
            )
            listener.terminate()
            _ = listener.wait()
        # The last one is the end of the program, which says no goodbye
        said = seen.read_text().split()
        if said[:2] != ["online", "online"] or "offline" in said[:-1]:
            failed.append("nobody sees it go")
            print(f"FAILED: nobody sees it go: {said}", flush=True)
        cable.unlink()
        check(
            "a cable that is lent",
            f"{here}:18962",
            ["in"],
            seconds=9,
            meanwhile=lend_the_cable,
            moves=0,
            CABLE=str(cable),
        )
        check(
            "a cable that doesn't lead to the broker",
            f"{here}:18967",
            ["in"],
            seconds=9,
            meanwhile=plug_in_the_wrong_one,
            moves=0,
            CABLE=str(cable),
        )
        tried = WORK / "a-cable-that-doesn't-lead-to-the-broker.log"
        if tried.read_text().count("isn't reached over the other network") != 1:
            failed.append("it tried the cable")
            print("FAILED: it tried the cable", flush=True)
        cable.unlink()
        check(
            "the broker starts again",
            f"{here}:18962",
            ["in", "lost.closed", "network.refused", "in"],
            seconds=12,
            meanwhile=start_again,
        )
        check(
            "the network goes",
            f"{here}:18962",
            ["in", "wifi.not_joined"],
            seconds=6,
            meanwhile=lose_the_network,
            NO_NETWORK=str(gone),
        )
    finally:
        for process in brokers:
            process.kill()
    if failed:
        raise SystemExit(f"{len(failed)} failed; see {WORK}")


if __name__ == "__main__":
    os.chdir(WORK)
    main()
