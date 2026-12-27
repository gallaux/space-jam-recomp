"""Costumes from Looney Tunes B-Ball (SNES, USA): snes.py ROM.sfc OUTDIR -> OUTDIR/COSTUMES

How they are kept in the ROM: docs/formats.md
"""

from __future__ import annotations

import hashlib
import struct
import sys
from pathlib import Path

from disc import WrongDisc, picture, rgb

SHA1 = "83affabb0d0c3d01bdb0969359df4570e457fb4e"
PLAYERS = 7
COLOURS = 0x87F827  # packed: 128 bytes for each player, the first 32 are theirs
ANIMATIONS = 0xB8000
TILE_BLOCKS = 0x8BCD
MOVES = range(-36, 88)
FEET = 20  # lines from the lowest of a pose, where its shadow can touch them
STANDING = 81  # the face for the corner of the screen is its first pose

Grid = list[list[int]]  # rows of colour numbers, 0 = nothing


class Rom:
    def __init__(self, path: Path):
        data = path.read_bytes()
        if len(data) % 1024 == 512:  # a copier's header
            data = data[512:]
        if hashlib.sha1(data).hexdigest() != SHA1:
            raise WrongDisc("not the USA version of Looney Tunes B-Ball")
        self.data = data
        self.tiles: dict[int, Grid] = {0: [[0] * 8] * 8}

    def word(self, at: int) -> int:
        return self.data[at] | self.data[at + 1] << 8

    @staticmethod
    def place(address: int) -> int:
        return (address >> 16 & 0x7F) * 0x8000 + (address & 0x7FFF)

    def unpack(self, address: int) -> bytes:
        """It is written from the last byte to the first."""
        at = self.place(address)
        size = self.word(at)
        at += 3
        out = bytearray()
        while len(out) < size:
            code = self.data[at]
            if code & 128:  # from further back
                back = (code << 8 | self.data[at + 1]) & 0x7FF
                for _ in range((code >> 3 & 15) + 3):
                    out.append(out[-back - 1])
                at += 2
            elif code & 64:  # as they are
                count = (code & 63) + 1
                out += self.data[at + 1 : at + 1 + count][::-1]
                at += 1 + count
            elif code & 32:  # one from near
                out.append(out[-(code & 31) - 1])
                at += 1
            elif code & 31:  # one, many times
                out += bytes((self.data[at + 1],)) * ((code & 31) + 2)
                at += 2
            else:
                raise WrongDisc("unexpected end")
        return bytes(out[::-1])

    def tile(self, number: int) -> Grid:
        """8 x 8, of 4 bits."""
        if number not in self.tiles:
            self.tiles[number] = _pixels(self._tile_bytes(number))
        return self.tiles[number]

    def _tile_bytes(self, number: int) -> bytes:
        block = TILE_BLOCKS + 4 * (number >> 8)
        at = self.place(self.word(block) | self.data[block + 2] << 16)
        size = self.data[block + 3]
        if size & 128:
            return self.data[at + (number & 255) * 32 :][:32]
        at += (number & 255) * size  # which of the 32 bytes are not 0, then those
        filled = iter(self.data[at + 4 : at + 36])
        return bytes(next(filled) if self.data[at + i // 8] >> (7 - i % 8) & 1 else 0 for i in range(32))

    def poses_of_move(self, player: int, move: int) -> list[int]:
        at = ANIMATIONS + self.word(ANIMATIONS + player * 0xF8 + 2 * move) - 0x8000
        poses: list[int] = []
        while self.data[at] != 0xFF and len(poses) < 64:
            poses.append((self.data[at] & 0x3F | 0x80) << 16 | self.word(at + 1))
            at += 3
        return poses

    def pose(self, address: int) -> Grid | None:
        """Out of pieces of 16 x 16, then of 8 x 8; the first one lies on top."""
        at = self.place(address)
        count, large = self.data[at], self.data[at + 1]
        at += 3
        if not 0 < count <= 60 or large > count:
            return None
        pieces = []
        for number in range(count):
            down, across = self.data[at], self.data[at + 1]
            at += 2
            if number >= large and across & 127 == 0x3F:  # where the ball is
                break
            if number < large:
                quarters = [self.tile(self.word(at + 2 * i)) for i in range(4)]
                at += 8
                piece = _beside(quarters[0], quarters[1]) + _beside(quarters[2], quarters[3])
            else:
                piece = self.tile(self.word(at))
                at += 2
            if across & 128:
                piece = [row[::-1] for row in piece]
            if down & 128:
                piece = piece[::-1]
            pieces.append(((across & 63) - (across & 64), (down & 127) - 99, piece))
        return _put_together(pieces)


def _pixels(data: bytes) -> Grid:
    planes = (0, 1, 16, 17)
    return [
        [sum((data[2 * y + plane] >> (7 - x) & 1) << bit for bit, plane in enumerate(planes)) for x in range(8)]
        for y in range(8)
    ]


def _beside(left: Grid, right: Grid) -> Grid:
    return [a + b for a, b in zip(left, right)]


def _put_together(pieces: list[tuple[int, int, Grid]]) -> Grid | None:
    if not pieces:
        return None
    left, top = min(x for x, _, _ in pieces), min(y for _, y, _ in pieces)
    right, bottom = max(x + len(p[0]) for x, _, p in pieces), max(y + len(p) for _, y, p in pieces)
    whole = [[0] * (right - left) for _ in range(bottom - top)]
    for x, y, piece in reversed(pieces):
        for j, row in enumerate(piece, y - top):
            for i, colour in enumerate(row, x - left):
                if colour:
                    whole[j][i] = colour
    return whole if any(map(any, whole)) else None


def without_shadow(pose: Grid, black: int) -> Grid:
    """It is dots, like the black squares of a chessboard: they touch nothing, or at the feet hang on to the figure
    by one side."""
    height, width = len(pose), len(pose[0])

    def is_on(x: int, y: int) -> bool:
        return 0 <= x < width and 0 <= y < height and pose[y][x] != 0

    def touching(x: int, y: int) -> int:
        return is_on(x - 1, y) + is_on(x + 1, y) + is_on(x, y - 1) + is_on(x, y + 1)

    feet = max(y for y, row in enumerate(pose) if any(row)) - FEET

    def is_shadow(x: int, y: int) -> bool:
        return not touching(x, y) or (y > feet and pose[y][x] == black and touching(x, y) == 1)

    return [[0 if is_shadow(x, y) else c for x, c in enumerate(row)] for y, row in enumerate(pose)]


def stored(pose: Grid) -> bytes:
    return picture(len(pose[0]), len(pose), b"".join(map(bytes, pose)))


def costume(rom: Rom, player: int, colours: bytes) -> bytes:
    """16 colours, how many poses, those, and the face."""
    palette = b"".join(rgb(c) for (c,) in struct.iter_unpack("<H", colours))
    black = min(range(1, 16), key=lambda c: sum(palette[3 * c : 3 * c + 3]))
    poses: dict[int, bytes] = {}
    for move in MOVES:
        for address in rom.poses_of_move(player + 1, move):
            if address in poses:
                continue
            try:
                pose = rom.pose(address)
            except IndexError:  # not a pose
                pose = None
            if pose:
                poses[address] = stored(without_shadow(pose, black))
    face = rom.pose(rom.poses_of_move(player + 1, STANDING)[0])
    if not face:
        raise WrongDisc("a player without a face")
    return palette + struct.pack("<H", len(poses)) + b"".join(poses.values()) + stored(face)


def extract(path: Path, out: Path) -> None:
    rom = Rom(path)
    colours = rom.unpack(COLOURS)
    costumes = [costume(rom, player, colours[player * 128 :][:32]) for player in range(PLAYERS)]
    out.mkdir(parents=True, exist_ok=True)
    (out / "COSTUMES").write_bytes(b"BBALL3" + b"".join(costumes))


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    try:
        extract(Path(sys.argv[1]), Path(sys.argv[2]))
    except WrongDisc as e:
        sys.exit(str(e))
