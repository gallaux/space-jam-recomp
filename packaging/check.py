"""Try a download, unpacked, without a disc: check.py FOLDER. Its own Python and zig must compile and link the program.

The translated game is replaced by empty functions (tools/stub.py)."""

from __future__ import annotations

import os
import platform
import re
import subprocess
import sys
from pathlib import Path

MAC = sys.platform == "darwin"


def check_app(app: Path, data: Path) -> None:
    """The Mac app is whole, and opens as from the Finder."""
    subprocess.run(["codesign", "--verify", "--deep", "--strict", "--verbose=2", app], check=True)
    subprocess.run(["plutil", "-lint", app / "Contents/Info.plist"], check=True)
    said = data.with_name("said.txt")
    subprocess.run(["open", "-W", "-n", "--stdout", said, app, "--args", "--play", "--data", data], check=True, timeout=120)
    if "not made yet" not in said.read_text(encoding="utf-8"):
        sys.exit(f"opened, the app says: {said.read_text(encoding='utf-8')}")
    print("the app opens")


def put_beside(folder: Path, python: Path, program: Path) -> None:
    """The libraries that setup.py puts next to the game."""
    program.parent.mkdir(parents=True, exist_ok=True)
    code = f"import sys; sys.path[:0] = {[str(folder), str(folder / 'tools')]}; import setup; from pathlib import Path; "
    subprocess.run([python, "-B", "-c", f"{code}setup.put_filters_beside(Path({str(program)!r}))"], check=True)


def check_filters(folder: Path, python: Path) -> None:
    """Every TV filter must draw, in a real window. Not on Windows, where GitHub's computers have no OpenGL 3.3."""
    beside = folder / "build/filters/SpaceJam"
    put_beside(folder, python, beside)
    sources = [Path(__file__).with_name("filters.c"), folder / "runtime/app/video.c"]
    include = [f"-I{folder / f}" for f in ("runtime/app", "third_party", "toolchain/sdl2/include")]
    libraries = [f"-L{folder / 'toolchain/sdl2/lib'}", "-lSDL2", f"-Wl,-rpath,{'@loader_path' if MAC else '$ORIGIN'}"]
    subprocess.run([folder / "toolchain/zig/zig", "cc", "-O1", "-w", *include, *sources, *libraries, "-o", beside], check=True)
    names = re.findall(r'"([\w/.-]+\.slangp)"', (folder / "runtime/app/settings.c").read_text(encoding="utf-8"))
    if MAC and platform.machine() == "x86_64":  # GitHub's have no graphics card: these two take a quarter of an hour
        names = [n for n in names if "royale" not in n and "guest" not in n]
    presets = [beside.parent / "shaders" / name for name in names]
    screen = [] if MAC else ["xvfb-run", "-a", "-s", "-screen 0 1600x1200x24"]
    subprocess.run([*screen, beside, *presets], check=True, timeout=900)


def main(folder: Path) -> None:
    app, data = folder, folder.parent / "données of a player"
    if folder.suffix == ".app":
        check_app(app, data)
        folder = app / "Contents/Resources"
    python = folder / "toolchain/python" / ("python.exe" if os.name == "nt" else "bin/python3")
    start = next(p for name in ("SpaceJamRecomp.exe", "AppRun", "Contents/MacOS/SpaceJamRecomp") if (p := app / name).exists())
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
    put_beside(folder, python, made[0])
    ran = subprocess.run([next(p for p in made if p.name.startswith("sj_"))], capture_output=True, text=True)
    if ran.returncode < 0 or ran.returncode > 2:
        sys.exit(f"what it made does not run: {ran.returncode} {ran.stderr}")
    if os.name != "nt":
        check_filters(folder, python)
    print("the download works:", *(f"{p.name} {p.stat().st_size}" for p in made))


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
