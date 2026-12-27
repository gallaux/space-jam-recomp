"""The player's own discs, unpacked into a build folder: data (DOS), saturn, psx, snes."""

from __future__ import annotations

import hashlib
import shutil
from collections.abc import Callable, Iterable
from dataclasses import dataclass
from pathlib import Path

import iso
import psx
import recomp
import saturn
import snes
from disc import WrongDisc

GAME_MD5 = "3a6d647d326dcf289ce30e919c4acbaf"  # of SJ.EXE: what overrides_sj.txt has the addresses of


def extract_dos(image: Path, out: Path) -> None:
    if not iso.is_game(image):
        raise WrongDisc
    iso.extract(image, out)
    if hashlib.md5((out / "SJ.EXE").read_bytes()).hexdigest() != GAME_MD5:
        raise WrongDisc("another version of the game")


@dataclass(frozen=True)
class Version:
    name: str
    endings: tuple[str, ...]
    folder: str
    extract: Callable[[Path, Path], None]


DOS = Version("DOS disc", (".iso",), "data", extract_dos)
SATURN = Version("Saturn disc", (".cue",), "saturn", saturn.extract)
PSX = Version("PlayStation disc", (".cue",), "psx", psx.extract)
SNES = Version("Looney Tunes B-Ball", (".sfc", ".smc"), "snes", snes.extract)
VERSIONS = (DOS, SATURN, PSX, SNES)


def find_images(paths: Iterable[Path]) -> list[Path]:
    """The files among these paths and in these folders."""
    images: list[Path] = []
    for path in paths:
        images += sorted(p for p in path.rglob("*") if p.is_file()) if path.is_dir() else [path]
    return [p.resolve() for p in images]


def unpack(version: Version, image: Path, build: Path) -> None:
    """What was there before goes only when this image is right. WrongDisc says what is wrong with it."""
    out = build / version.folder
    new = build / f"{version.folder}.new"
    if image.suffix.lower() not in version.endings:
        raise WrongDisc(f"not a {' or '.join(version.endings)} file")
    shutil.rmtree(new, ignore_errors=True)
    try:
        version.extract(image, new)
    except WrongDisc:
        shutil.rmtree(new, ignore_errors=True)
        raise
    shutil.rmtree(out, ignore_errors=True)
    new.rename(out)


def unpack_first(version: Version, images: Iterable[Path], build: Path) -> Path | None:
    """With the first image that is this version."""
    for image in images:
        try:
            unpack(version, image, build)
        except WrongDisc:
            continue
        return image
    return None


def translate(build: Path) -> None:
    """The DOS program into C, in build/gen."""
    generated = build / "gen"
    generated.mkdir(parents=True, exist_ok=True)
    if (build / "data/SJAM.ICO").exists():
        (generated / "icon.rc").write_text('1 ICON "../data/SJAM.ICO"\n')
    recomp.translate(build / "data/SJ.EXE", generated, "sj")
