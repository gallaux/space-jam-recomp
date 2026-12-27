"""Reading disc images: CUE sheets, and the ISO 9660 file system in them. Shared by iso.py, saturn.py and psx.py."""

from __future__ import annotations

import re
import struct
import wave
from collections.abc import Iterator
from dataclasses import dataclass
from pathlib import Path

RAW_SECTOR = 2352  # as in a BIN file, with everything around the 2048 bytes of data
DATA = 2048


class WrongDisc(Exception):
    """This image is not the one that is looked for, or cannot be read."""


@dataclass(frozen=True)
class Entry:
    path: str
    sector: int
    size: int


class Image:
    """An image whose sectors are `sector` bytes, their data beginning at `offset`."""

    def __init__(self, path: Path, sector: int = DATA, offset: int = 0):
        self.file = open(path, "rb")  # noqa: SIM115
        self.sector = sector
        self.offset = offset
        self.sectors = path.stat().st_size // sector

    def read(self, first: int, size: int) -> bytes:
        return self.read_raw(first, (size + DATA - 1) // DATA, self.offset, DATA)[:size]

    def read_raw(self, first: int, count: int, offset: int = 0, size: int = RAW_SECTOR) -> bytes:
        parts = []
        for number in range(first, first + count):
            self.file.seek(number * self.sector + offset)
            parts.append(self.file.read(size))
        return b"".join(parts)

    def volume(self) -> bytes:
        return self.read(16, DATA)

    def files(self) -> Iterator[Entry]:
        """Every file, whatever its folder."""
        sector, size = _extent(self.volume(), 156)
        yield from self._folder(sector, size, "")

    def _folder(self, sector: int, size: int, path: str) -> Iterator[Entry]:
        records = self.read(sector, size)
        at = 0
        while at < size:
            length = records[at]
            if not length:  # the next one is in the next sector
                at = (at // DATA + 1) * DATA
                continue
            name = records[at + 33 : at + 33 + records[at + 32]]
            if name not in (b"\0", b"\1"):  # the folder itself, and the one around it
                entry = Entry(path + _safe_name(name), *_extent(records, at))
                if records[at + 25] & 2:
                    yield from self._folder(entry.sector, entry.size, entry.path + "/")
                else:
                    yield entry
            at += length


def _extent(record: bytes, at: int) -> tuple[int, int]:
    return struct.unpack_from("<I", record, at + 2)[0], struct.unpack_from("<I", record, at + 10)[0]


def _safe_name(raw: bytes) -> str:
    name = raw.decode("ascii").split(";")[0].rstrip(".")
    if not name or name.startswith(".") or any(c in name for c in "/\\:"):
        raise WrongDisc(f"bad file name {name!r}")
    return name


@dataclass(frozen=True)
class Track:
    number: int
    mode: str  # AUDIO, MODE1/2352...
    path: Path
    start: int  # sector in that file


def read_cue(cue: Path) -> list[Track]:
    here = {p.name.lower(): p for p in cue.parent.iterdir()}  # their case may differ from the sheet's
    tracks = []
    path, number, mode = None, 0, ""
    for line in cue.read_text(encoding="latin-1").splitlines():
        words = line.split()
        if not words:
            continue
        if words[0] == "FILE":
            quoted = re.search(r'"(.*)"', line)
            name = quoted[1] if quoted else words[1]
            path = here.get(re.split(r"[/\\]", name)[-1].lower())
            if not path:
                raise WrongDisc(f"{name} is missing")
        elif words[0] == "TRACK":
            number, mode = int(words[1]), words[2]
        elif words[0] == "INDEX" and int(words[1]) == 1 and path:
            minutes, seconds, frames = map(int, words[2].split(":"))
            tracks.append(Track(number, mode, path, (minutes * 60 + seconds) * 75 + frames))
    if not tracks:
        raise WrongDisc("a CUE sheet without tracks")
    return tracks


def write_wav(path: Path, pcm: bytes) -> None:
    with wave.open(str(path), "wb") as f:
        f.setnchannels(2)
        f.setsampwidth(2)
        f.setframerate(44100)
        f.writeframes(pcm)


# ---------------------------------------------------------------- pictures
def rgb(colour: int) -> bytes:
    """Of a 15-bit colour, red lowest."""
    return bytes((colour >> shift & 31) * 255 // 31 for shift in (0, 5, 10))


def picture(width: int, height: int, pixels: bytes) -> bytes:
    return struct.pack("<HH", width, height) + bytes(pixels)


def group(tag: bytes, palettes: list[bytes], pictures: list[bytes]) -> bytes:
    """Small pictures as runtime/picture/sprites.c reads them; a palette has up to 256 colours."""
    filled = b"".join(p + bytes(768 - len(p)) for p in palettes)
    return tag + struct.pack("<HH", len(palettes), len(pictures)) + filled + b"".join(pictures)
