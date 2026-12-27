"""Extract the Saturn version: saturn.py DISC.cue OUTDIR

OUTDIR/data    its files
OUTDIR/music   its audio tracks
OUTDIR/pic     PADS (the controllers) and SPRITES (small pictures), unpacked. How they are packed: docs/formats.md
"""

from __future__ import annotations

import re
import struct
import sys
from pathlib import Path

from disc import RAW_SECTOR, Image, Track, WrongDisc, group, picture, read_cue, rgb, write_wav

PRODUCT = b"T-8125H"
SPRITES_INC = Path(__file__).resolve().parent.parent / "runtime/picture/sprites.inc"
BROKEN = (OSError, IndexError, struct.error)  # what a file that is not as expected leads to


# ---------------------------------------------------------------- the disc
def open_disc(cue: Path) -> tuple[Image, list[Track]]:
    tracks = read_cue(cue)
    if len({t.path for t in tracks}) > 1:
        raise WrongDisc("CUE sheets with several BIN files are not supported yet")
    if not tracks[0].mode.startswith("MODE1/2352"):
        raise WrongDisc("unsupported CUE sheet")
    image = Image(tracks[0].path, RAW_SECTOR, 16)
    if PRODUCT not in image.read(0, 256):
        raise WrongDisc(f"not the Saturn version of the game (product {PRODUCT.decode()})")
    return image, tracks


def extract_files(image: Image, end: int, out: Path) -> int:
    out.mkdir(parents=True, exist_ok=True)
    count = 0
    for entry in image.files():
        if "/" in entry.path or entry.sector >= end:  # some point at the audio tracks
            continue
        (out / entry.path).write_bytes(image.read(entry.sector, entry.size))
        count += 1
    return count


def audio_starts(image: Image, tracks: list[Track]) -> list[int]:
    """Common dumps of this disc mark every audio track after the first 150 sectors (2 s) late: the marks count the first
    track's pregap, which is not in the file. They are shifted back when the sound agrees: silence just before the new
    place, none at the old."""
    late = 150
    starts = [t.start for t in tracks]

    def is_quiet(sector: int) -> bool:
        samples = memoryview(image.read_raw(sector, 3)).cast("h")
        return max(map(abs, samples), default=0) < 4

    if len(starts) > 2 and all(is_quiet(s - late - 3) for s in starts[1:]) and not any(is_quiet(s - 3) for s in starts[2:4]):
        return starts[:1] + [s - late for s in starts[1:]]
    return starts


def extract_music(image: Image, tracks: list[Track], out: Path) -> int:
    out.mkdir(parents=True, exist_ok=True)
    audio = [t for t in tracks if t.mode == "AUDIO"]
    starts = audio_starts(image, audio)
    for track, start, end in zip(audio, starts, [*starts[1:], image.sectors]):
        write_wav(out / f"track{track.number:02d}.wav", image.read_raw(start, end - start))
    return len(audio)


# ---------------------------------------------------------------- packed pictures
class Bits:
    """Lowest bit first, out of big-endian words of `word` bytes."""

    def __init__(self, data: bytes, word: int, at: int = 0):
        data += bytes(-len(data) % word)
        self.data = b"".join(data[i : i + word][::-1] for i in range(0, len(data), word)) + bytes(8)
        self.at = at

    def take(self, n: int) -> int:
        value = int.from_bytes(self.data[self.at >> 3 : (self.at >> 3) + 4], "little") >> (self.at & 7)
        self.at += n
        return value & (1 << n) - 1


class PictureFile:
    """Pictures (SIMG) and their colours (SPAL). Packed ones are strips of 4 x 3 blocks out of a shared book of blocks."""

    DEPTHS = {2: 5, 3: 6, 4: 7, 5: 8}

    def __init__(self, data: bytes):
        self.data = data
        self.books: dict[int, bytes] = {}

    def u16(self, at: int) -> int:
        return struct.unpack_from(">H", self.data, at)[0]

    def u32(self, at: int) -> int:
        return struct.unpack_from(">I", self.data, at)[0]

    def find(self, mark: bytes) -> list[int]:
        return [m.start() for m in re.finditer(mark, self.data)]

    def palette(self, at: int) -> list[int]:
        """Number 0 is see-through, and not stored."""
        count = min(self.u16(at + 4), 255)
        return [0, *struct.unpack_from(f">{count}H", self.data, at + 8)]

    def picture(self, at: int) -> tuple[int, int, bytes]:
        width, height, flags, size = struct.unpack_from(">4H", self.data, at + 4)
        depth = self.DEPTHS.get(flags & 7)
        if depth:
            return self._strips(self.u32(at + 12), self.u32(at + 16), depth)
        width = width + 7 & ~7
        pixels = self.data[at + 12 : at + 12 + size]
        if flags >> 11 & 7 < 2:  # 4 bits each
            pixels = bytes(half for byte in pixels for half in (byte >> 4, byte & 15))
        if len(pixels) < width * height:
            return 0, 0, b""
        return width, height, pixels[: width * height]

    def _book(self, at: int, depth: int) -> bytes:
        if at not in self.books:
            count = self.u16(at + 20) * 12
            size = (count * depth + 15) // 16 * 2
            bits = Bits(self.data[at + 24 : at + 24 + size], 2)
            self.books[at] = bytes(bits.take(depth) for _ in range(count))
        return self.books[at]

    def _strips(self, entry: int, book_at: int, depth: int) -> tuple[int, int, bytes]:
        book = self._book(book_at, depth)
        width, height = self.data[entry] + 7 & ~7, self.data[entry + 1]
        short, middle, long = self.data[book_at + 15 : book_at + 18]  # bits of a block's number
        start = book_at + 24 + (self.u32(entry + 4) & 0xFFFFFF)
        bits = Bits(self.data[start & ~3 : (start & ~3) + 8192], 4, 8 * (start & 3))
        line = width + 8  # blocks may reach over the edges
        pixels = bytearray(line * (height + 8))

        def next_block() -> int:
            if bits.take(1):
                return bits.take(short)
            if bits.take(1):
                return bits.take(middle) + (1 << short)
            return bits.take(long) + (1 << short) + (1 << middle)

        goes_down = bits.take(1)
        strips = bits.take(6) + 1
        skip_bits = bits.take(3) + 1
        count_bits = bits.take(2) + 4
        for strip in range(strips):
            skip = bits.take(skip_bits)
            for step in range(bits.take(count_bits)):
                block = 12 * next_block()
                y, x = (skip + 3 * step, 4 * strip) if goes_down else (3 * strip, skip + 4 * step)
                if x + 4 > line:
                    continue
                for row in range(min(3, height + 8 - y)):
                    at = (y + row) * line + x
                    pixels[at : at + 4] = book[block + 4 * row : block + 4 * row + 4]
        return width, height, b"".join(bytes(pixels[y * line : y * line + width]) for y in range(height))


# ---------------------------------------------------------------- what is made of them
def pads(data: bytes) -> bytes:
    """The controllers, AAAAAADK: pictures 1P to 4P. Kept as width, height, then red, green, blue, alpha; alpha 254 is the flat
    colour of the tag, which becomes the player's."""
    f = PictureFile(data)
    palette = f.palette(f.find(b"SPAL")[0])
    result = b""
    for at in f.find(b"SIMG")[:4]:
        width, height, pixels = f.picture(at)
        edge = {pixels[width * y + x] for y in range(4, height - 4) for x in (1, 2)}
        flat = max(edge, key=lambda c: pixels.count(c) if c else -1)
        colours = [bytes(4)] + [rgb(c) + (b"\xfe" if i == flat else b"\xff") for i, c in enumerate(palette) if i]
        result += picture(width, height, b"".join(colours[p] for p in pixels))
    return result


def small_pictures(data: Path) -> bytes:
    """All sets of the menus and mini-games that sprites.inc names."""
    result = b""
    for name in sorted(set(re.findall(r'"([A-Z]{2})"', SPRITES_INC.read_text(encoding="utf-8")))):
        f = PictureFile((data / f"AAAAAA{name}").read_bytes())
        at_palettes = [a for a in f.find(b"SPAL") if 0 < f.u16(a + 4) <= 256 and a + 8 + 2 * f.u16(a + 4) <= len(f.data)]
        palettes = [b"".join(map(rgb, f.palette(a))) for a in at_palettes]
        most = max((f.u16(a + 4) for a in at_palettes), default=0)
        known = bytes(c if c <= most else 0 for c in range(256))  # where the palette has no such colour the DOS pixel stays
        pictures = [picture(w, h, p.translate(known)) for w, h, p in map(f.picture, f.find(b"SIMG"))]
        result += group(name.encode(), palettes, pictures)
    return result


def extract(cue: Path, out: Path) -> None:
    image, tracks = open_disc(cue)
    data, pic = out / "data", out / "pic"
    count = extract_files(image, tracks[1].start if len(tracks) > 1 else image.sectors, data)
    songs = extract_music(image, tracks, out / "music")
    pic.mkdir(parents=True, exist_ok=True)
    for name, make in (("PADS", lambda: pads((data / "AAAAAADK").read_bytes())), ("SPRITES", lambda: small_pictures(data))):
        try:
            (pic / name).write_bytes(make())
        except BROKEN as e:
            print("not found:", name, e)
    print(f"Saturn: {count} files, {songs} audio tracks")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    try:
        extract(Path(sys.argv[1]), Path(sys.argv[2]))
    except WrongDisc as e:
        sys.exit(str(e))
