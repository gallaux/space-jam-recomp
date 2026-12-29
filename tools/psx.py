"""Extract the PlayStation version: psx.py DISC.cue OUTDIR

OUTDIR/data          its files. Videos and streamed audio (.STR, .IXA) keep whole 2336-byte sectors: which picture, sound and
                     channel a sector belongs to is in its header
OUTDIR/track02.wav   its audio track
OUTDIR/pic           pictures, unpacked: whole screens as the Saturn has them (15 bits, highest byte first), PADS, LETTERS and
                     SPRITES
"""

from __future__ import annotations

import struct
import sys
from array import array
from collections.abc import Callable
from pathlib import Path

from disc import RAW_SECTOR, Image, WrongDisc, group, picture, read_cue, rgb, write_wav
from psx_pictures import PaletteMemory, VideoMemory, any_kind, entries, packed, plain, tiled

PREGAP = 150  # sectors of silence that the audio track's file begins with
FORM_1 = 24  # where the data of a sector begins
SUBHEADER = 16
WHOLE = 2336
STREAMED = (".STR", ".IXA")
BROKEN = (OSError, KeyError, ValueError, struct.error, IndexError)  # what a file that is not as expected leads to


# ---------------------------------------------------------------- the disc
def extract_files(image: Image, out: Path) -> int:
    count = 0
    for entry in image.files():
        if entry.path.endswith("1KHZTONE.WAV"):  # the audio track, seen through the file system
            continue
        if entry.path.endswith(STREAMED):
            data = image.read_raw(entry.sector, (entry.size + 2047) // 2048, SUBHEADER, WHOLE)
        else:
            data = image.read(entry.sector, entry.size)
        target = out / entry.path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
        count += 1
    return count


def open_disc(cue: Path) -> tuple[Image, list[Path]]:
    files = list(dict.fromkeys(track.path for track in read_cue(cue)))
    image = Image(files[0], RAW_SECTOR, FORM_1)
    volume = image.volume()
    if volume[1:6] != b"CD001" or b"PLAYSTATION" not in volume[:128] or b"SPACE_JAM" not in volume[40:72]:
        raise WrongDisc("not the PlayStation version of the game")
    return image, files


# ---------------------------------------------------------------- whole screens
BACKGROUNDS = "MATT/FLUFF/BGS"
SCREENS = [  # name, file of tiles, picture of the video memory, name in the file of tiles
    *(
        (n, f"{BACKGROUNDS}/{n}.MET", f"{BACKGROUNDS}/{n}.TIM", n)
        for n in (
            "STAND",
            "STARLOSS",
            "STARWIN",
            "TOONLOSS",
            "TOONWIN",
            "PLCONT",
            "FINAL",
            "GAMESTND",
            "LCK1STAT",
            "LCK2STAT",
            "TRP1STAT",
            "TSN",
            "WELCOME",
            "TITLE0",
            "TITLE",
        )
    ),
    *(
        (f"{n}LEAD{side}", f"{BACKGROUNDS}/{n}LEAD.MET", f"{BACKGROUNDS}/{n}LEAD{side}.TIM", f"{n}LEAD{side}")
        for n in ("LK1", "LK2", "LO", "SAM", "SP")
        for side in "LR"
    ),
    *((f"MTROPHY{side}", f"{BACKGROUNDS}/TRLEAD.MET", f"{BACKGROUNDS}/MTROPHY{side}.TIM", f"MTROPHY{side}") for side in "LR"),
    ("SHOOT", "JUDD/SHOOTOUT/SHOOTOUT.MET", "JUDD/SHOOTOUT/SHOOTBG.TIM", "SHOOTBG"),
    ("SELECTBG", "MATT/FLUFF/PLAYER/METAFILE.BIN", "JUDD/FLUFF/SELECTBG.TIM", "SELECTBG"),
    ("LOADING", "TOM/LOAD.BIN", "TOM/MISC/LOAD.TIM", "LOAD"),
    ("TROPHYBG", "JUDD/TROPHY/TROPHYBG.MET", "JUDD/TROPHY/TROPHYBG.TIM", "TROPHYBG"),
]


def darkened(pixel: int, light: int) -> int:
    red, green, blue = channels(pixel)
    return pixel & 0x8000 | blue * light // 128 << 10 | green * light // 128 << 5 | red * light // 128


def light_of(met: bytes, name: str) -> int:
    """How bright the game shows it, of 128: before its name in the .DEF. Half for FINAL, all for the others."""
    at = met.find(f"{name}.bgd".lower().encode())
    return met[at - 3] if at > 3 else 128


def screen(data: Path, tiles: str, tim: str, name: str) -> bytes:
    met = (data / tiles).read_bytes()
    where = entries(met)
    pixels = tiled(met, where[f"{name}.BGD"], where[f"{name}.CEL"], VideoMemory((data / tim).read_bytes()), 20, 15)
    if (light := light_of(met, name)) < 128:
        pixels = array("H", (darkened(p, light) for p in pixels))
    pixels = array("H", (p | 0x8000 if p else 0 for p in pixels))  # the highest bit: something is there
    pixels.byteswap()
    return pixels.tobytes()


def locker_room(data: Path) -> bytes:
    """448 x 320: larger than the screen, it scrolls."""
    met = (data / "MATT/LOCKER/LOCKERBG.MET").read_bytes()
    where = entries(met)
    vram = VideoMemory((data / "MATT/LOCKER/LOCKER.TIM").read_bytes())
    pixels = tiled(met, where["LOCKERBK.BGD"], where["LOCKER.CEL"], vram, 28, 20)
    pixels.byteswap()
    return pixels.tobytes()


# ---------------------------------------------------------------- with alpha: width, height, then red, green, blue, alpha
def with_alpha(size: tuple[int, int], numbers: bytes, palette: list[int], alpha: Callable[[int], int]) -> bytes:
    colours = [bytes(4)] + [rgb(c) + bytes((alpha(i),)) for i, c in enumerate(palette) if i]
    return picture(*size, b"".join(colours[n] for n in numbers))


def pads(data: Path) -> bytes:
    """The controller of the team selection, in two of its sizes. Alpha 254 is the outline, which has the player's colour."""
    outline = 116
    palette, pictures = plain((data / "MATT/FLUFF/HUFS/CONTRL.HUF").read_bytes())
    return b"".join(
        with_alpha((w, h), numbers, palette, lambda i: 254 if i >= outline else 255) for w, h, numbers in pictures[:2]
    )


def font(folder: Path, name: str) -> bytes:
    """The letters 32 to 127. A font is a 16-bit TIM and a table: letter, width, height, x, y."""
    tim, table = (folder / f"{name}.TIM").read_bytes(), (folder / f"{name}.BIN").read_bytes()
    line, height = struct.unpack_from("<2H", tim, 16)
    pixels = struct.unpack_from(f"<{line * height}H", tim, 20)
    letters = {row[0]: row[1:] for row in struct.iter_unpack("<5H", table[: len(table) // 10 * 10])}
    result = b""
    for letter in range(32, 128):
        w, h, x, y = letters.get(letter, (0, 0, 0, 0))
        block = (pixels[(y + j) * line + x + i] for j in range(h) for i in range(w))
        result += picture(w, h, b"".join(rgb(c) + (b"\xff" if c else b"\0") for c in block))
    return result


def lettering(data: Path) -> bytes:
    """Of the menus: the texts of 6 buttons, then the yellow letters and the orange ones."""
    palette, pictures = plain((data / "MATT/FLUFF/HUFS/BUTTEXT.HUF").read_bytes())
    if len(pictures) != 6:
        raise ValueError("another number of buttons")
    buttons = b"".join(with_alpha((w, h), numbers, palette, lambda i: 255) for w, h, numbers in pictures)
    return buttons + font(data / "MATT/FONT", "FFONTH") + font(data / "MATT/FONT", "FFONT")


# ---------------------------------------------------------------- small pictures, in groups of two letters (sprites.inc)
def make_group(tag: str, palette: list[int], pictures: list[tuple[int, int, bytes]]) -> bytes:
    return group(tag.encode(), [b"".join(map(rgb, palette))], [picture(*p) for p in pictures])


def without(numbers: set[int]) -> bytes:
    """A table for bytes.translate: these become see-through."""
    return bytes(0 if n in numbers else n for n in range(256))


def poses(data: Path) -> bytes:
    """Of the player selection, those that only this version has with their shadow."""
    wanted = (("BBINTRO", "bb", range(81, 91)), ("FHINTRO", "fh", range(51, 52)), ("SVINTRO", "sv", range(62, 63)))
    folder = data / "JUDD/FLUFF"
    return b"".join(make_group(tag, *packed((folder / f"{name}.HUF").read_bytes(), which)) for name, tag, which in wanted)


FURNITURE = {
    "T_BAG": "tg",
    "WINSHADE": "ws",
    "LAMPTILT": "lt",
    "COUCHCSN": "cc",
    "LCHRCSN": "lc",
    "RCHRCSN": "rc",
    "FIRE": "fi",
    "PNDULEM": "pn",
    "DRESSER": "dr",
    "LTROPHY": "lp",
    "RTROPHY": "rp",
    "TANKBL": "tb",
    "TANKNC": "tn",
    "SCRBRD1": "sb",
}
FURNITURE_ON_SCREENS = {
    "COUCHBG": "a0",
    "CHARMBG": "a1",
    "RTABLEBG": "a2",
    "LCHAIRBG": "a3",
    "RCHAIRBG": "a4",
    "CHRARMBG": "a5",
}


def cut_out(tag: str, pixels: array, line: int) -> bytes:
    """What is on a screen that is otherwise empty."""
    filled = [i for i, p in enumerate(pixels) if p]
    left, right = min(i % line for i in filled), max(i % line for i in filled) + 1
    top, bottom = filled[0] // line, filled[-1] // line + 1
    palette = [0, *sorted(set(pixels) - {0})]
    if len(palette) > 256:
        raise ValueError("too many colours")
    number = {c: i for i, c in enumerate(palette)}
    piece = bytes(number[pixels[y * line + x]] for y in range(top, bottom) for x in range(left, right))
    return make_group(tag, palette, [(right - left, bottom - top, piece)])


def furniture(data: Path) -> bytes:
    """Of Daffy's trophy room."""
    folder = data / "JUDD/TROPHY"
    met = (folder / "TROPHY.MET").read_bytes()
    where = entries(met)
    result = b"".join(make_group(tag, *any_kind(met[where[f"{name}.LOS"] + 12 :])) for name, tag in FURNITURE.items())
    met = (folder / "TROPHYBG.MET").read_bytes()
    where = entries(met)
    vram = VideoMemory((folder / "TROPHYBG.TIM").read_bytes())
    for name, tag in FURNITURE_ON_SCREENS.items():
        result += cut_out(tag, tiled(met, where[f"{name}.BGD"], where["TROPHYBG.CEL"], vram, 20, 15), 320)
    return result


IN_MATCH = {
    "CARDS": "ca",
    "TURBOBAR": "tu",
    "TRON": "tr",
    "GUN": "gu",
    "GUNNUMS": "gn",
    "MSGS": "ms",
    "BALL": "ba",
    "MARVIN": "mv",
}
IN_LOCKERS = {
    "LOCKER/DOORS": "do",
    "META/FRIDGE": "fr",
    "META/BACROSS": "bx",
    "META/BDOWN": "bd",
    "META/STEAM": "st",
    "META/GRAB": "gr",
    "META/CRUSH": "cr",
    "META/BOMB": "bm",
    "META/FOOTBALL": "ft",
    "META/DUCK": "du",
    "META/BBALL": "bk",
    "META/SOCCER": "sc",
    "META/CARROT": "ct",
    "META/ANVIL": "an",
    "META/FROG": "fg",
    "FLUFF/HUFS/POINTER": "pt",
}
MORE_IN_LOCKERS = {"SHOWER": "s1", "SHOWER2": "s2", "SHOWER3": "s3", "BOXING": "bo", "CLOSED": "cl"}
MAIN_MENU = {"PANELS": "mp", "BUTTEXTN": "mb"}
SHIPS = range(3, 10)  # of Space Race: those that only this version has


def channels(colour: int) -> tuple[int, int, int]:
    return colour & 31, colour >> 5 & 31, colour >> 10 & 31


def is_dot_around_ball(colour: int) -> bool:
    red, green, _ = channels(colour)
    return colour & 0x7FFF == 0x7FFF or green > red


def is_pink_of_fur(colour: int) -> bool:
    red, green, blue = channels(colour)
    return red == 31 and 4 < green < 8 and 10 < blue < 14


def is_line_around_ship(colour: int) -> bool:
    red, green, blue = channels(colour)
    return blue < 12 and ((green > 27 and red < 10) or (red > 27 and green < 4))


def in_match_and_lockers(data: Path) -> bytes:
    game, lockers = (data / "TOM/GAME.BIN").read_bytes(), (data / "MATT/LOCKER2/L1ART.BIN").read_bytes()
    in_game, in_lockers = entries(game), entries(lockers)
    files = [(tag, game[in_game[f"{name}.HUF"] + 12 :]) for name, tag in IN_MATCH.items()]
    files += [(tag, (data / f"MATT/{name}.HUF").read_bytes()) for name, tag in IN_LOCKERS.items()]
    files += [(tag, lockers[in_lockers[f"{name}.HUF"] + 12 :]) for name, tag in MORE_IN_LOCKERS.items()]
    result = b""
    for tag, file in files:
        palette, pictures = any_kind(file)
        if tag == "ba":  # three of the ball have white and green dots around them
            dots = without({i for i, c in enumerate(palette) if i and is_dot_around_ball(c)})
            pictures = [(w, h, p.translate(dots) if 12 <= i <= 14 else p) for i, (w, h, p) in enumerate(pictures)]
        if tag == "gr":  # the edge of his fur is pink in two pictures, red in the others
            palette = [0x001A if is_pink_of_fur(c) else c for c in palette]
        result += make_group(tag, palette, pictures)
    return result


def main_menu(data: Path) -> bytes:
    met = (data / BACKGROUNDS / "TITLE0.MET").read_bytes()
    where = entries(met)
    return b"".join(make_group(tag, *any_kind(met[where[f"{name}.HUF"] + 12 :])) for name, tag in MAIN_MENU.items())


def clear_around(pixels: bytes, width: int, height: int, palette: list[int]) -> bytes:
    """One portrait has its own black for number 0, and pure black, which is see-through there, around it."""
    clear = [i for i, c in enumerate(palette) if not c & 0x7FFF]
    if not clear or not palette[0] & 0x7FFF:
        return pixels
    dark = {0, *clear}
    outside: set[int] = set()
    todo = [y * width + x for y in range(height) for x in (0, width - 1)]
    todo += [y * width + x for x in range(width) for y in (0, height - 1)]
    while todo:
        at = todo.pop()
        if at in outside or pixels[at] not in dark:
            continue
        outside.add(at)
        x = at % width
        todo += [at - 1] * (x > 0) + [at + 1] * (x < width - 1)
        todo += [at - width] * (at >= width) + [at + width] * (at < width * (height - 1))
    return bytes(0 if i in outside else n or clear[0] for i, n in enumerate(pixels))


def player_selection(data: Path) -> bytes:
    """The stats board and its portraits: groups qa, qb..., in the order of runtime/picture/board.inc."""
    met = (data / "MATT/FLUFF/PLAYER/METAFILE.BIN").read_bytes()
    where = entries(met)
    result = b""
    for number, name in enumerate(sorted(n for n in where if n.endswith(".LOS"))):
        palette, pictures = any_kind(met[where[name] + 12 :])
        pictures = [(w, h, clear_around(p, w, h, palette)) for w, h, p in pictures]
        result += make_group("q" + chr(ord("a") + number), palette, pictures)
    return result


def ships(data: Path) -> bytes:
    """Without the thick line around them, green or red, which is not shown in the race."""
    result = b""
    for number in SHIPS:
        palette, pictures = plain((data / f"JOHN/SPACE/SHIP{number}.LOS").read_bytes())
        line = without({i for i, c in enumerate(palette) if is_line_around_ship(c)})
        result += make_group(f"h{number}", palette, [(w, h, p.translate(line)) for w, h, p in pictures])
    return result


def race(data: Path) -> bytes:
    """The background of Space Race: how many tiles, the tiles, then three maps of 64 x 64 (space_race.c)."""
    met = (data / "JOHN/SPACE/SPACE.BIN").read_bytes()
    where = entries(met)
    memory = PaletteMemory((data / "JOHN/SPACE/BG.TIM").read_bytes())
    size, none = 64 * 64, 0xFFFF
    maps = [struct.unpack_from(f"<{size}H", met, where[f"{name}BG.BGD"] + 20) for name in ("FRONT", "MID", "BACK")]
    used = sorted({n for numbers in maps for n in numbers} - {none})
    tiles = b"".join(memory.tile(met, where["BG.CEL"] + 20 + 8 * n).tobytes() for n in used)
    place = {n: i for i, n in enumerate(used)} | {none: none}
    return struct.pack("<H", len(used)) + tiles + b"".join(struct.pack(f"<{size}H", *map(place.get, m)) for m in maps)


# ----------------------------------------------------------------
def extract(cue: Path, out: Path) -> None:
    image, files = open_disc(cue)
    data, pic = out / "data", out / "pic"
    count = extract_files(image, data)
    if len(files) > 1:
        write_wav(out / "track02.wav", files[1].read_bytes()[PREGAP * RAW_SECTOR :])
    pic.mkdir(parents=True, exist_ok=True)

    def attempt(name: str, make: Callable[..., bytes], *args: str) -> bytes:
        try:
            return make(data, *args)
        except BROKEN as e:
            print("not found:", name, e)
            return b""

    made = {name: attempt(name, screen, *where) for name, *where in SCREENS}
    made["LOCKER"] = attempt("LOCKER", locker_room)
    screens = sum(map(bool, made.values()))
    made["PADS"] = attempt("PADS", pads)
    made["LETTERS"] = attempt("LETTERS", lettering)
    made["RACE"] = attempt("RACE", race)
    groups = (poses, furniture, in_match_and_lockers, main_menu, player_selection, ships)
    made["SPRITES"] = b"".join(attempt(f"small pictures ({make.__name__})", make) for make in groups)
    for name, content in made.items():
        if content:
            (pic / name).write_bytes(content)
    print(f"PlayStation: {count} files, {screens} screens")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    try:
        extract(Path(sys.argv[1]), Path(sys.argv[2]))
    except WrongDisc as e:
        sys.exit(str(e))
