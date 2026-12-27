"""Extract the DOS version: iso.py IMAGE OUTDIR"""

from __future__ import annotations

import sys
from pathlib import Path

from disc import Image


def is_game(path: Path) -> bool:
    if path.suffix.lower() != ".iso":
        return False
    with open(path, "rb") as f:
        return b"SJ.EXE" in f.read(1 << 20)


def extract(path: Path, out: Path) -> None:
    image = Image(path)
    for entry in image.files():
        target = out / entry.path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(image.read(entry.sector, entry.size))


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    extract(Path(sys.argv[1]), Path(sys.argv[2]))
