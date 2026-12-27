"""Online play against hostile packets: attack.py. Needs build/ with the game, as regression.py.

A host is sent garbage and impossible players, then a real match must still come together. A joining machine gets
garbage and an impossible match from its host, then a good one with garbage in it. Neither may crash."""

from __future__ import annotations

import random
import socket
import struct
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from regression import BUILD, program

HELLO, WELCOME, REFUSE, START, CONTROLS, BYE = range(1, 7)
SECONDS = 8  # of garbage
FRAMES = "1500"
FOLDERS = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)
random.seed(1996)


def packet(kind: int, body: bytes) -> bytes:
    return b"SJNP" + bytes([kind]) + body


def garbage() -> bytes:
    kind = random.choice([random.randrange(256), CONTROLS, CONTROLS, HELLO, WELCOME, START])
    if kind in (REFUSE, START, BYE):
        kind = 0  # those mean something, whatever follows
    return packet(kind, random.randbytes(random.choice([0, 1, 5, 40, 300, 1400])))


def text(s: bytes) -> bytes:
    return struct.pack("<H", len(s)) + s


def run(port: int, *options: str) -> subprocess.Popen[str]:
    folder = tempfile.mkdtemp(dir=FOLDERS.name)
    command = [str(program()), str(BUILD / "data"), folder, folder, FRAMES, "0", "--port", str(port), *options]
    return subprocess.Popen(command, stderr=subprocess.PIPE, stdout=subprocess.DEVNULL, text=True, errors="replace")


def ended(name: str, process: subprocess.Popen[str]) -> str:
    try:
        said = process.communicate(timeout=45)[1]
    except subprocess.TimeoutExpired:
        process.kill()
        sys.exit(f"{name}: does not end\n{process.communicate()[1][-600:]}")
    if process.returncode:
        sys.exit(f"{name}: exit code {process.returncode}\n{said[-600:]}")
    return said


def attack_host(port: int) -> None:
    host = run(port, "--host", "2")
    time.sleep(1)
    liars = [socket.socket(socket.AF_INET, socket.SOCK_DGRAM) for _ in range(6)]
    version = b"\xff\xff"
    until = time.monotonic() + SECONDS
    while time.monotonic() < until:
        for liar in liars:
            liar.sendto(garbage(), ("127.0.0.1", port))
            liar.sendto(packet(HELLO, version + random.randbytes(4) + b"\0" + text(b"NOBODY")), ("127.0.0.1", port))
        time.sleep(0.002)
    friend = run(port, "--join", "127.0.0.1")
    said = ended("host", host)
    ended("friend", friend)
    if "match of 2 players" not in said or "state at frame 1440" not in said:
        sys.exit(f"host: no match after the attack\n{said[-600:]}")
    print("ok      a host under attack")


def attack_guest(port: int) -> None:
    host = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    host.bind(("127.0.0.1", port))
    host.settimeout(20)
    guest = run(port, "--join", "127.0.0.1")
    hello, address = host.recvfrom(4096)
    if hello[:5] != packet(HELLO, b""):
        sys.exit("guest: no hello")
    crowd = packet(START, bytes([4, 1, 1, 2, 2, 2, 2]) + text(b"") + bytes(4))
    large = packet(START, bytes([2, 1, 1, 1, 1]) + text(bytes(9000)) + bytes(4))
    until = time.monotonic() + SECONDS / 2
    while time.monotonic() < until:
        for bad in (garbage(), crowd, large):
            host.sendto(bad, address)
        time.sleep(0.002)
    for _ in range(20):
        host.sendto(packet(START, bytes([2, 1, 1, 1, 1]) + text(b"") + bytes(4)), address)
        time.sleep(0.02)
    until = time.monotonic() + SECONDS
    while time.monotonic() < until and guest.poll() is None:
        host.sendto(garbage(), address)
        count = random.randrange(256)
        block = bytes([1, 0]) + struct.pack("<I", random.choice([0, 0, 3, 90, 2**32 - 1])) + bytes([count])
        rest = random.randbytes(2 * count + 34)
        host.sendto(packet(CONTROLS, struct.pack("<I", random.randrange(200)) + block + rest), address)
        time.sleep(0.002)
    host.close()
    said = ended("guest", guest)
    if "match of 2 players" not in said or "match of 8" in said:
        sys.exit(f"guest: not the good match\n{said[-600:]}")
    print("ok      a guest under attack")


if __name__ == "__main__":
    with ThreadPoolExecutor() as both:
        for done in [both.submit(attack_host, 8901), both.submit(attack_guest, 8902)]:
            done.result()
