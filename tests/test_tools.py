"""The build tools, with discs and pictures made up here. Needs nothing of the game: python -m unittest discover tests"""

from __future__ import annotations

import json
import re
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT / "tools"), str(ROOT)]

import psx_pictures  # noqa: E402
from disc import DATA, RAW_SECTOR, Image, WrongDisc, group, read_cue, rgb  # noqa: E402
from saturn import Bits, PictureFile  # noqa: E402

import setup  # noqa: E402


def record(name: bytes, sector: int, size: int, folder: bool = False) -> bytes:
    body = bytearray(33 + len(name) + (len(name) + 1) % 2)
    body[0] = len(body)
    struct.pack_into("<I", body, 2, sector)
    struct.pack_into("<I", body, 10, size)
    body[25] = 2 if folder else 0
    body[32] = len(name)
    body[33 : 33 + len(name)] = name
    return bytes(body)


def make_iso(files: dict[int, bytes]) -> bytes:
    """These sectors, the others empty."""
    image = bytearray(DATA * (max(files) + 2))
    for sector, content in files.items():
        image[sector * DATA : sector * DATA + len(content)] = content
    return bytes(image)


class Discs(unittest.TestCase):
    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)

    def image(self, root: bytes) -> Image:
        volume = bytes(156) + record(b"\0", 20, DATA, True)
        folder = record(b"\0", 21, DATA, True) + record(b"\1", 20, DATA, True) + record(b"B.BIN;1", 23, 5)
        path = self.folder / "disc.iso"
        path.write_bytes(make_iso({16: volume, 20: root, 21: folder, 22: b"first", 23: b"second"}))
        image = Image(path)
        self.addCleanup(image.file.close)
        return image

    def test_files_and_folders(self) -> None:
        image = self.image(record(b"\0", 20, DATA, True) + record(b"A.TXT;1", 22, 5) + record(b"SUB", 21, DATA, True))
        found = {e.path: image.read(e.sector, e.size) for e in image.files()}
        self.assertEqual(found, {"A.TXT": b"first", "SUB/B.BIN": b"secon"})

    def test_names_that_lead_elsewhere_are_refused(self) -> None:
        for name in (b"../X;1", b"C:X;1", b"A\\B;1", b".HIDDEN;1"):
            with self.subTest(name), self.assertRaises(WrongDisc):
                list(self.image(record(name, 22, 5)).files())

    def test_cue_sheet(self) -> None:
        (self.folder / "Game.bin").write_bytes(bytes(RAW_SECTOR))
        cue = self.folder / "game.cue"
        cue.write_text(
            'FILE "GAME.BIN" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n'
            "  TRACK 02 AUDIO\n    INDEX 00 00:02:00\n    INDEX 01 01:02:03\n"
        )
        tracks = read_cue(cue)
        self.assertEqual([(t.number, t.mode, t.start) for t in tracks], [(1, "MODE1/2352", 0), (2, "AUDIO", 62 * 75 + 3)])
        cue.write_text('FILE "OTHER.BIN" BINARY\n  TRACK 01 AUDIO\n    INDEX 01 00:00:00\n')
        with self.assertRaises(WrongDisc):
            read_cue(cue)


class Pictures(unittest.TestCase):
    def test_colours(self) -> None:
        self.assertEqual(rgb(0x7FFF), b"\xff\xff\xff")
        self.assertEqual(rgb(0x001F), b"\xff\0\0")

    def test_group(self) -> None:
        made = group(b"ab", [b"\1\2\3"], [b"picture"])
        self.assertEqual(made[:6], b"ab" + struct.pack("<HH", 1, 1))
        self.assertEqual(len(made), 6 + 768 + 7)

    def test_bits(self) -> None:
        bits = Bits(bytes.fromhex("1234"), 2)
        self.assertEqual([bits.take(4) for _ in range(4)], [4, 3, 2, 1])

    def test_saturn_plain_picture(self) -> None:
        pixels = bytes((0x12, 0x34, 0x56, 0x78))
        data = b"SIMG" + struct.pack(">4H", 7, 1, 1, len(pixels)) + pixels  # 4 bits each, 7 wide: stored 8 wide
        self.assertEqual(PictureFile(data).picture(0), (8, 1, bytes(range(1, 9))))

    def test_playstation_plain_picture(self) -> None:
        header = struct.pack("<7H", 0, 64, 0, 2, 0, 1, 0).ljust(24, b"\0")
        # one picture of 8 x 4: two places, of which only the second is used, with block 1
        entry = bytes(4) + struct.pack("<4BHHI", 7, 0, 3, 0, 0, 0, 2) + struct.pack("<I", 0b10) + struct.pack("<H", 1)
        data = (header + struct.pack("<I", 32) + struct.pack("<2H", 0, 0x1F) + entry).ljust(64, b"\0")
        data += bytes(16) + bytes([1] * 16)
        colours, pictures = psx_pictures.plain(data)
        self.assertEqual(colours, [0, 0x1F])
        self.assertEqual(pictures, [(8, 4, (bytes(4) + b"\1" * 4) * 4)])


class Updates(unittest.TestCase):
    def test_new_release_unpacks_again(self) -> None:
        with tempfile.TemporaryDirectory() as folder, mock.patch.object(setup.discs, "unpack") as unpack:
            disc = Path(folder) / "game.iso"
            disc.write_bytes(b"disc")
            request = setup.Request(Path(folder))
            before = {"game": setup.described(disc), "saturn": f"{folder}/gone.cue|1|2"}
            (request.build / setup.INPUTS["game"].folder).mkdir(parents=True)
            self.assertEqual(setup.unpack_discs(request, before, is_new_release=False), before)
            unpack.assert_not_called()
            self.assertEqual(setup.unpack_discs(request, before, is_new_release=True), before)
            self.assertEqual([call.args[1] for call in unpack.call_args_list], [disc.resolve()])


class LauncherFile(unittest.TestCase):
    """recomplauncher.json writes settings.ini: its keys, and how many choices each has, are those of settings.c."""

    def test_settings(self) -> None:
        code = (ROOT / "runtime/app/settings.c").read_text(encoding="utf-8")
        names = re.findall(r'"(\w+)"', re.search(r"ini_name\[NSETTING\] = \{(.*?)\};", code, re.S)[1])
        rows = re.search(r"feature\[NSETTING\] = \{(.*?)\n\};", code, re.S)[1]
        lists = re.findall(r"\{P_\w+,.*?,\s*(\w+)\},", rows, re.S)
        self.assertEqual(len(names), len(lists))
        choices = {"NULL": 2}
        for name, body in re.findall(r"static const char \*const (\w+)\[\] = \{(.*?)\};", code, re.S):
            choices[name] = len(re.findall(r'"[^"]*"', body))
        expected = {name: choices[which] for name, which in zip(names, lists)}
        for setting in json.loads((ROOT / "recomplauncher.json").read_text(encoding="utf-8"))["settings"]:
            values = sorted(int(choice["set"][setting["id"]]) for choice in setting["choices"])
            self.assertEqual(values, list(range(expected[setting["id"]])), setting["id"])
            self.assertIn(int(setting["defaults"][setting["id"]]), values)


if __name__ == "__main__":
    unittest.main()
