"""Copy the built game with everything it needs into one folder, to run it on another PC of yours: package.py FOLDER

It holds the contents of your own discs: for your own computers only, never to be shared.
"""

from __future__ import annotations

import shutil
import sys
from pathlib import Path

BUILD = Path(__file__).resolve().parent.parent / "build"
PARTS = ("SpaceJam.exe", "SDL2.dll", "librashader.dll", "shaders", "data", "saturn", "psx", "snes")
PC_VERSION_ONLY = '@start "" "%~dp0SpaceJam.exe" --dos-only\r\n'


def package(out: Path) -> None:
    if out.exists() and any(out.iterdir()) and not (out / "SpaceJam.exe").exists():
        sys.exit(f"{out} is not empty")
    out.mkdir(parents=True, exist_ok=True)
    for name in PARTS:
        part = BUILD / name
        if part.is_dir():
            shutil.copytree(part, out / name, dirs_exist_ok=True)
        elif part.exists():
            shutil.copy2(part, out / name)
    (out / "Play, PC version only.cmd").write_text(PC_VERSION_ONLY, newline="")
    size = sum(p.stat().st_size for p in out.rglob("*") if p.is_file())
    print(f"{out}: {size / 1e6:.0f} MB")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    package(Path(sys.argv[1]))
