"""Try a download, unpacked, without a disc: check.py FOLDER. Its own Python and zig must compile and link the program.

The translated game is replaced by empty functions (tools/stub.py)."""

from __future__ import annotations

import os
import re
import subprocess
import sys
from pathlib import Path


def check_filters(folder: Path, python: Path) -> None:
    """Every TV filter must draw. Linux only: its library is built here, by filters.sh."""
    beside = folder / "build/filters/SpaceJam"
    beside.parent.mkdir(parents=True)
    code = f"import sys; sys.path[:0] = {[str(folder), str(folder / 'tools')]}; import setup; from pathlib import Path; "
    subprocess.run([python, "-c", f"{code}setup.put_filters_beside(Path({str(beside)!r}))"], check=True)
    sources = [Path(__file__).with_name("filters.c"), folder / "runtime/app/video.c"]
    include = [f"-I{folder / f}" for f in ("runtime/app", "third_party", "toolchain/sdl2/include")]
    libraries = [f"-L{folder / 'toolchain/sdl2/lib'}", "-lSDL2", "-ldl", "-Wl,-rpath,$ORIGIN"]
    subprocess.run([folder / "toolchain/zig/zig", "cc", "-O1", "-w", *include, *sources, *libraries, "-o", beside], check=True)
    names = re.findall(r'"([\w/.-]+\.slangp)"', (folder / "runtime/app/settings.c").read_text(encoding="utf-8"))
    presets = [beside.parent / "shaders" / name for name in names]
    subprocess.run(["xvfb-run", "-a", "-s", "-screen 0 1600x1200x24", beside, *presets], check=True)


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
    if sys.platform == "linux":
        check_filters(folder, python)
    print("the download works:", *(f"{p.name} {p.stat().st_size}" for p in made))


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
