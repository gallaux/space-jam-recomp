"""Build the Space Jam recompilation: build.py PATH...

Each PATH is a disc image or a folder to search:

    the DOS version (ISO)                    required, the first time
    the Saturn and PlayStation versions      optional (CUE and BIN); the best of each is used automatically
    Looney Tunes B-Ball for the SNES (SFC)   optional: costumes

What was given before is kept, so another disc can be added later by itself. With no PATH: build again. Everything derived
from the games stays in build/.
"""

from __future__ import annotations

import hashlib
import os
import shutil
import subprocess
import sys
from collections.abc import Callable, Iterable
from pathlib import Path

ROOT = Path(__file__).resolve().parent
BUILD = ROOT / "build"
sys.path.insert(0, str(ROOT / "tools"))

import iso  # noqa: E402
import psx  # noqa: E402
import recomp  # noqa: E402
import saturn  # noqa: E402
import snes  # noqa: E402
from disc import WrongDisc  # noqa: E402

GAME = BUILD / "data/SJ.EXE"
GAME_MD5 = "3a6d647d326dcf289ce30e919c4acbaf"  # what overrides_sj.txt has the addresses of


def find_images(paths: Iterable[str]) -> list[Path]:
    images: list[Path] = []
    for path in map(Path, paths):
        if path.is_dir():
            images += sorted(p for p in path.rglob("*") if p.is_file())
        elif path.exists():
            images.append(path)
        else:
            sys.exit(f"not found: {path}")
    return [p.resolve() for p in images]


def extract(what: str, images: list[Path], endings: tuple[str, ...], tool: Callable[[Path, Path], None], out: Path) -> None:
    """With the first image that this tool accepts."""
    for image in images:
        if image.suffix.lower() not in endings:
            continue
        new = out.with_name(out.name + ".new")
        shutil.rmtree(new, ignore_errors=True)
        try:
            tool(image, new)
        except WrongDisc:
            shutil.rmtree(new, ignore_errors=True)
            continue
        shutil.rmtree(out, ignore_errors=True)
        new.rename(out)
        print(f"{what}: {image}")
        return
    print(f"{what}: {'as before' if out.exists() else 'none'}")


def extract_dos(image: Path, out: Path) -> None:
    if not iso.is_game(image):
        raise WrongDisc
    iso.extract(image, out)


def check_game() -> None:
    if not GAME.exists():
        sys.exit("The DOS version's ISO is required, and was not found.")
    md5 = hashlib.md5(GAME.read_bytes()).hexdigest()
    if md5 != GAME_MD5:
        sys.exit(f"Another version of SJ.EXE ({md5}): only that of the CD is supported.")


def translate() -> None:
    generated = BUILD / "gen"
    generated.mkdir(parents=True, exist_ok=True)
    (BUILD / "saves").mkdir(exist_ok=True)
    if (BUILD / "data/SJAM.ICO").exists():
        (generated / "icon.rc").write_text('1 ICON "../data/SJAM.ICO"\n')
    recomp.translate(GAME, generated, "sj")


def compile_all() -> None:
    if os.name == "nt":
        subprocess.run(["cmd", "/c", str(ROOT / "build.bat")], check=True)
        return
    subprocess.run(["cmake", "-S", str(ROOT), "-B", str(BUILD / "out"), "-DCMAKE_BUILD_TYPE=Release"], check=True)
    subprocess.run(["cmake", "--build", str(BUILD / "out"), "-j"], check=True)


def main(paths: list[str]) -> None:
    if paths in (["-h"], ["--help"]):
        sys.exit(__doc__)
    if paths:
        images = find_images(paths)
        BUILD.mkdir(exist_ok=True)
        extract("DOS disc", images, (".iso",), extract_dos, BUILD / "data")
        extract("Saturn disc", images, (".cue",), saturn.extract, BUILD / "saturn")
        extract("PlayStation disc", images, (".cue",), psx.extract, BUILD / "psx")
        extract("Looney Tunes B-Ball", images, (".sfc", ".smc"), snes.extract, BUILD / "snes")
    check_game()
    translate()
    compile_all()


if __name__ == "__main__":
    main(sys.argv[1:])
