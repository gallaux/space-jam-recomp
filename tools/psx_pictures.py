"""The PlayStation version's picture files (docs/formats.md): .TIM, .MET/.BIN with several files in it, .HUF and .LOS."""

from __future__ import annotations

import struct
from array import array

Pictures = tuple[list[int], list[tuple[int, int, bytes]]]  # colours, 15 bits each; width, height, their numbers


def entries(data: bytes) -> dict[str, int]:
    """Where each file begins in one that holds several."""
    at, found = 4, {}
    for _ in range(struct.unpack_from("<I", data)[0]):
        end = data.index(b"\0", at)
        name = data[at:end].decode("latin-1").upper()
        at += len(name) + 4 & ~3
        found[name] = struct.unpack_from("<I", data, at)[0]
        at += 8
    return found


# ---------------------------------------------------------------- video memory, and screens made of tiles
VRAM_W, VRAM_H = 1024, 512
TILE = 16


class VideoMemory:
    def __init__(self, *tims: bytes):
        self.pixels = array("H", bytes(VRAM_W * VRAM_H * 2))
        for tim in tims:
            self._load(tim)

    def _load(self, tim: bytes) -> None:
        if tim[:4] != b"\x10\0\0\0" or tim[4] & 15 != 2:
            raise ValueError("not a 15-bit picture")
        x, y, width, height = struct.unpack_from("<4H", tim, 12)
        if x + width > VRAM_W or y + height > VRAM_H:
            raise ValueError("outside the video memory")
        for row in range(height):
            to, start = (y + row) * VRAM_W + x, 20 + row * width * 2
            self.pixels[to : to + width] = array("H", tim[start : start + width * 2])

    def tile_row(self, cel: bytes, at: int, row: int) -> array:
        """One row of the tile that is described there."""
        u, v, _, _, page = struct.unpack_from("<BBHHH", cel, at)
        start = ((page >> 4 & 1) * 256 + v + row) * VRAM_W + (page & 15) * 64 + u
        return self.pixels[start : start + TILE]


def tiled(met: bytes, map_at: int, cel_at: int, vram: VideoMemory, columns: int, rows: int) -> array:
    """A screen of tiles: their numbers at map_at (BGD), where they are in the video memory at cel_at (CEL)."""
    if met[map_at + 16 : map_at + 20] != bytes((columns, rows, TILE, TILE)):
        raise ValueError("another number of tiles")
    line = columns * TILE
    screen = array("H", bytes(line * rows * TILE * 2))
    for place in range(columns * rows):
        number = struct.unpack_from("<H", met, map_at + 20 + 2 * place)[0]
        if number == 0xFFFF:
            continue
        left, top = place % columns * TILE, place // columns * TILE
        for row in range(TILE):
            to = (top + row) * line + left
            screen[to : to + TILE] = vram.tile_row(met, cel_at + 20 + 8 * (number & 0x3FFF), row)
    return screen


class PaletteMemory:
    """A TIM of 256 colours: its tiles name a page and one of its palettes."""

    def __init__(self, tim: bytes):
        if tim[:4] != b"\x10\0\0\0" or tim[4] & 15 != 9:
            raise ValueError("not a picture of 256 colours")
        self.bytes, self.colours = bytearray(VRAM_W * VRAM_H * 2), {}
        at = 8
        size, x, y, width, height = struct.unpack_from("<I4H", tim, at)
        for row in range(height):
            self.colours[x, y + row] = struct.unpack_from(f"<{width}H", tim, at + 12 + row * width * 2)
        at += size
        _, x, y, width, height = struct.unpack_from("<I4H", tim, at)
        for row in range(height):
            to = ((y + row) * VRAM_W + x) * 2
            self.bytes[to : to + width * 2] = tim[at + 12 + row * width * 2 : at + 12 + (row + 1) * width * 2]

    def tile(self, cel: bytes, at: int) -> array:
        u, v, palette, _, page = struct.unpack_from("<BBHHH", cel, at)
        colours = self.colours[(palette & 63) * 16, palette >> 6]
        start = (((page >> 4 & 1) * 256 + v) * VRAM_W + (page & 15) * 64) * 2 + u
        rows = (self.bytes[start + row * VRAM_W * 2 :][:TILE] for row in range(TILE))
        return array("H", (colours[n] for row in rows for n in row))


# ---------------------------------------------------------------- blocks of 4 x 4 and 8 x 8
def _is_used(data: bytes, at: int, number: int) -> int:
    return data[at + number // 8] >> number % 8 & 1


def _after_bits(at: int, count: int) -> int:
    return at + (count + 31) // 32 * 4


def _put_together(columns: int, rows: int, size: int, blocks: list[bytes | None]) -> tuple[int, int, bytes]:
    line = columns * size
    pixels = bytearray(line * rows * size)
    for number, block in enumerate(blocks):
        if not block:
            continue
        start = number // columns * size * line + number % columns * size
        for row in range(size):
            pixels[start + row * line : start + row * line + size] = block[row * size : (row + 1) * size]
    return line, rows * size, bytes(pixels)


def _grid(width: int, height: int, count: int) -> tuple[int, int]:
    """The stored size is the last pixel's number, or one more."""
    for more in (3, 4):
        if (width + more) // 4 * ((height + more) // 4) == count:
            return (width + more) // 4, (height + more) // 4
    raise ValueError("size")


def plain(data: bytes) -> Pictures:
    """.HUF of kind 0: the blocks as they are, 4 x 4."""
    first, _, colours, _, count = struct.unpack_from("<5H", data, 2)
    pictures = []
    for at in struct.unpack_from(f"<{count}I", data, 24):
        width, _, height, _, _, _, n = struct.unpack_from("<4BHHI", data, at + 4)
        columns, rows = _grid(width, height, n)
        number_at = _after_bits(at + 16, n)
        blocks: list[bytes | None] = []
        for i in range(n):
            if not _is_used(data, at + 16, i):
                blocks.append(None)
                continue
            start = first + 16 * struct.unpack_from("<H", data, number_at)[0]
            number_at += 2
            blocks.append(data[start : start + 16])
        pictures.append(_put_together(columns, rows, 4, blocks))
    return list(struct.unpack_from(f"<{colours}H", data, 24 + 4 * count)), pictures


class _Runs:
    """How the blocks of 8 x 8 are packed: 4 bits each choose a run of differences, and which table comes next."""

    def __init__(self, data: bytes, table: int, runs: int, mask: int, first: int):
        self.data, self.table, self.runs, self.mask, self.first = data, table, runs, mask, first

    def block(self, at: int) -> bytes:
        pixels = bytearray()
        state, value = 0, self.first
        while len(pixels) < 64:
            for code in (self.data[at] >> 4, self.data[at] & 15):
                step = struct.unpack_from("<I", self.data, self.table + (state // 4 + code) * 4)[0]
                state, run = step & 0xFFFF, self.runs + (step >> 16)
                for i in range(self.data[run], 0, -1):
                    value = value + self.data[run + i] & self.mask
                    pixels.append(value)
            at += 1
        return bytes(pixels[:64])


def packed(data: bytes, numbers: range | None = None) -> Pictures:
    """.HUF of kind 2. numbers: only these pictures."""
    table, runs, colours_at, _, count, colours, _, mask, first = struct.unpack_from("<9h", data, 2)
    numbers = range(count) if numbers is None else numbers
    if data[0] != 2 or count <= max(numbers) or not 0 < colours <= 256:
        raise ValueError("kind")
    packer = _Runs(data, table, runs, mask, first)
    pictures = []
    for number in numbers:
        at = struct.unpack_from("<I", data, data[1] + 4 * number)[0]
        n, base = struct.unpack_from("<Ii", data, at + 12)
        columns = (data[at + 4] + 1) // 8
        where = _after_bits(at + 20, n)
        blocks: list[bytes | None] = []
        for i in range(n):
            if not _is_used(data, at + 20, i):
                blocks.append(None)
                continue
            start = struct.unpack_from("<H", data, where)[0]
            where += 2
            if start == 0xFFFF:
                start = struct.unpack_from("<I", data, where)[0]
                where += 4
            else:
                start = base + 2 * start
            blocks.append(packer.block(start))
        pictures.append(_put_together(columns, (n + columns - 1) // columns, 8, blocks))
    return list(struct.unpack_from(f"<{colours}H", data, colours_at)), pictures


class _Book:
    """The blocks of a .LOS file: 4 x 4, of 16, 32 or 64 colours."""

    def __init__(self, data: bytes, at: int, kind: int):
        self.data, self.at, self.kind = data, at, kind

    def block(self, number: int) -> bytes:
        if self.kind == 0:
            start = self.at + 8 * number
            return bytes(half for byte in self.data[start : start + 8] for half in (byte & 15, byte >> 4))
        if self.kind == 1:  # two blocks share 32 fifth bits
            start = self.at + 20 * (number // 2)
            bits = struct.unpack_from("<I", self.data, start)[0]
            bits = bits if number & 1 else bits << 4
            start += 4 + 8 * (number & 1)
            high = [bits >> row & 0x10101010 for row in range(4)]
        else:  # 32 fifth and sixth bits, 2 each
            start = self.at + 12 * number
            bits = struct.unpack_from("<I", self.data, start)[0]
            start += 4
            high = [part & 0x30303030 for part in (bits << 4, bits << 2, bits, bits >> 2)]
        low = struct.unpack_from("<2I", self.data, start)
        return struct.pack("<4I", *((low[row // 2] >> 4 * (row & 1) & 0x0F0F0F0F) | high[row] for row in range(4)))


def book(data: bytes) -> Pictures:
    """.LOS: blocks out of a book, their numbers in one of four sizes."""
    _, blocks_at, colours_at, colours, _, count, _, kind = struct.unpack_from("<8H", data)
    sizes = [mask.bit_count() for mask in struct.unpack_from("<4I", data, 40)]
    bases = struct.unpack_from("<4I", data, 56)
    the_book = _Book(data, blocks_at, kind)
    pictures = []
    for at in struct.unpack_from(f"<{count}I", data, 72):
        width, _, height, _, _, _, n = struct.unpack_from("<4BHHH", data, at + 4)
        columns, rows = (width + 4) // 4, (height + 4) // 4
        if columns * rows != n:
            pictures.append((0, 0, b""))
            continue
        bits = int.from_bytes(data[at + 14 : at + 22 + 2 * n], "little")
        blocks: list[bytes | None] = []
        for _ in range(n):
            if not bits & 1:
                bits >>= 1
                blocks.append(None)
                continue
            size = bits >> 1 & 3
            bits >>= 3
            blocks.append(the_book.block(bases[size] + (bits & (1 << sizes[size]) - 1)))
            bits >>= sizes[size]
        pictures.append(_put_together(columns, rows, 4, blocks))
    return list(struct.unpack_from(f"<{colours}H", data, colours_at)), pictures


def any_kind(data: bytes) -> Pictures:
    return {0: plain, 2: packed}.get(data[0], book)(data)
