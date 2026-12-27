"""Build the Space Jam recompilation, for working on it: build.py PATH...   (To only play, see the README.)

Each PATH is a disc image or a folder to search:

    the DOS version (ISO)                    required, the first time
    the Saturn and PlayStation versions      optional (CUE and BIN); the best of each is used automatically
    Looney Tunes B-Ball for the SNES (SFC)   optional: costumes

What was given before is kept, so another disc can be added later by itself. With no PATH: build again. Everything derived
from the games stays in build/.
"""

from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
BUILD = ROOT / "build"
sys.path.insert(0, str(ROOT / "tools"))

import discs  # noqa: E402


def compile_all() -> None:
    if os.name == "nt":
        subprocess.run(["cmd", "/c", str(ROOT / "build.bat")], check=True)
        return
    subprocess.run(["cmake", "-S", str(ROOT), "-B", str(BUILD / "out"), "-DCMAKE_BUILD_TYPE=Release"], check=True)
    subprocess.run(["cmake", "--build", str(BUILD / "out"), "-j"], check=True)


def main(arguments: list[str]) -> None:
    if arguments in (["-h"], ["--help"]):
        sys.exit(__doc__)
    paths = [Path(a) for a in arguments]
    if missing := [p for p in paths if not p.exists()]:
        sys.exit(f"not found: {missing[0]}")
    BUILD.mkdir(exist_ok=True)
    images = discs.find_images(paths)
    for version in discs.VERSIONS if images else ():
        used = discs.unpack_first(version, images, BUILD)
        print(f"{version.name}: {used or ('as before' if (BUILD / version.folder).exists() else 'none')}")
    if not (BUILD / "data/SJ.EXE").exists():
        sys.exit("The DOS version's ISO is required, and was not found.")
    (BUILD / "saves").mkdir(exist_ok=True)
    discs.translate(BUILD)
    compile_all()


if __name__ == "__main__":
    main(sys.argv[1:])
