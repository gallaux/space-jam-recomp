"""Try a download, unpacked, without a disc: check.py FOLDER. Its own Python and zig must compile and link the program.

The translated game is replaced by empty functions (tools/stub.py)."""

from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path


def main(folder: Path) -> None:
    python = folder / "toolchain/python" / ("python.exe" if os.name == "nt" else "bin/python3")
    start = next(p for name in ("SpaceJamRecomp.exe", "AppRun", "SpaceJamRecomp") if (p := folder / name).exists())
    data = folder.parent / "données of a player"
    unready = subprocess.run([start, "--play", "--data", data], capture_output=True, text=True)
    if unready.returncode != 20:
        sys.exit(f"--play without a game: {unready.returncode}\n{unready.stdout}{unready.stderr}")
    refused = subprocess.run([start, "--prepare", f"--game={__file__}", "--data", data], capture_output=True, text=True)
    if refused.returncode != 1 or "wrong-input game" not in refused.stdout:
        sys.exit(f"--prepare with no disc: {refused.returncode}\n{refused.stdout}{refused.stderr}")
    subprocess.run([python, folder / "tools/stub.py"], check=True)
    cache = data / "cache"
    os.environ["ZIG_GLOBAL_CACHE_DIR"] = os.environ["ZIG_LOCAL_CACHE_DIR"] = str(cache)
    subprocess.run([python, folder / "tools/compile.py"], check=True)
    subprocess.run([python, folder / "tools/compile.py", "--headless"], check=True)
    made = sorted((folder / "build").glob("*-zig*"))
    if len(made) != 2:
        sys.exit(f"made: {made}")
    if os.name == "nt" and (more := list(cache.rglob("*.lib"))):
        sys.exit(f"zig built libraries, which takes players minutes: {more}")
    print("the download works:", *(f"{p.name} {p.stat().st_size}" for p in made))


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
