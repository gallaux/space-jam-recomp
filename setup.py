"""What a download runs: it makes the game from the player's own discs, once, and plays it. Nothing has to be installed.

    SpaceJamRecomp [DISC...]        plays; the first time, or with another disc, it makes the game first

For launchers (recomplauncher.json), without a window or a question:

    SpaceJamRecomp --prepare --game=ISO [--saturn=CUE] [--psx=CUE] [--bball=SFC] [--data FOLDER]
    SpaceJamRecomp --play [--data FOLDER] [options of the game...]

Everything it makes is in FOLDER: --data, or RECOMPLAUNCHER_DATA, or else recompdata/ next to this file.
"""

from __future__ import annotations

import ctypes
import hashlib
import os
import shutil
import subprocess
import sys
import threading
from collections.abc import Callable
from dataclasses import dataclass, field
from functools import partial
from pathlib import Path

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT / "tools"))

import compile as compiler  # noqa: E402
import discs  # noqa: E402

WINDOWS = os.name == "nt"
MAC_APP = ROOT.parent.name == "Contents"  # in SpaceJamRecomp.app
PROGRAM = "SpaceJam.exe" if WINDOWS else "SpaceJam"
NOT_BUILT = 20  # recomplauncher.json says what the exit codes mean
INPUTS = {"game": discs.DOS, "saturn": discs.SATURN, "psx": discs.PSX, "bball": discs.SNES}
MADE_FROM = ("setup.py", "tools", "runtime", "third_party")


class Failed(Exception):
    pass


def progress(part: float, what: str) -> None:
    print(f"progress {part:.2f} {what}", flush=True)


# ---------------------------------------------------------------- where things are
def writable(folder: Path) -> bool:
    try:
        folder.mkdir(parents=True, exist_ok=True)
        (folder / "test").write_text("")
        (folder / "test").unlink()
    except OSError:
        return False
    return True


def usual_data() -> Path:
    if given := os.environ.get("RECOMPLAUNCHER_DATA"):
        return Path(given)
    if MAC_APP:
        return Path.home() / "Library/Application Support/SpaceJamRecomp"
    here = ROOT / "recompdata"
    if writable(here):
        return here
    home = Path(os.environ.get("LOCALAPPDATA") or os.environ.get("XDG_DATA_HOME") or Path.home() / ".local/share")
    return home / "SpaceJamRecomp"  # an AppImage cannot write next to itself


def this_release() -> str:
    """Another one makes the game again."""
    total = hashlib.sha256()
    for name in MADE_FROM:
        for path in [ROOT / name] if (ROOT / name).is_file() else sorted((ROOT / name).rglob("*")):
            if path.is_file() and "__pycache__" not in path.parts:
                total.update(path.relative_to(ROOT).as_posix().encode() + path.read_bytes())
    return total.hexdigest()


# ---------------------------------------------------------------- making the game
@dataclass
class Request:
    data: Path
    images: dict[str, Path] = field(default_factory=dict)  # by the names of INPUTS

    @property
    def build(self) -> Path:
        return self.data / "build"

    @property
    def done(self) -> Path:
        return self.data / "ready.txt"


def described(image: Path) -> str:
    about = image.stat()
    return f"{image.resolve()}|{about.st_size}|{about.st_mtime_ns}"


def read_done(path: Path) -> dict[str, str]:
    if not path.exists():
        return {}
    return dict(line.split("=", 1) for line in path.read_text(encoding="utf-8").splitlines() if "=" in line)


def wrong(name: str, why: str) -> Failed:
    print(f"wrong-input {name} {why}", flush=True)
    return Failed(why)


def slowly(begin: float, end: float, what: str, work: Callable[[], object], seconds: float) -> None:
    """For work that cannot say how far it is: about so long."""
    over = threading.Event()

    def tick() -> None:
        passed = 0.0
        while not over.wait(1):
            passed += 1
            progress(begin + (end - begin) * passed / (passed + seconds), what)

    progress(begin, what)
    clock = threading.Thread(target=tick, daemon=True)
    clock.start()
    try:
        work()
    finally:
        over.set()
        clock.join()


def unpacked_from(said: str | None) -> Path | None:
    """The disc of the last time, if it is still there."""
    image = Path(said.split("|")[0]) if said else None
    return image if image and image.exists() else None


def unpack_discs(request: Request, before: dict[str, str], is_new_release: bool) -> dict[str, str]:
    """A new release may take more from the same discs."""
    now = {name: said for name, said in before.items() if name in INPUTS}
    for number, (name, version) in enumerate(INPUTS.items()):
        image = request.images.get(name) or (unpacked_from(now.get(name)) if is_new_release else None)
        if not image:
            continue
        if not image.exists():
            raise wrong(name, "The file is not there any more.")
        if not is_new_release and now.get(name) == described(image) and (request.build / version.folder).exists():
            continue
        begin = 0.02 + 0.07 * number
        try:
            slowly(begin, begin + 0.07, f"Unpacking: {version.name}", partial(discs.unpack, version, image, request.build), 10)
        except (discs.WrongDisc, OSError) as e:
            raise wrong(name, f"This is not the {version.name} this program knows: {e or 'another disc'}.") from None
        now[name] = described(image)
    return now


def put_filters_beside(program: Path) -> None:
    for name in ("shaders", "librashader.dll", "librashader.so", "librashader.dylib"):
        source, there = ROOT / "toolchain/filters" / name, program.parent / name
        if source.is_dir():
            shutil.copytree(source, there, dirs_exist_ok=True)
        elif source.exists():
            shutil.copy2(source, there)
    for library in [p for f in ("lib", "lib/x64") for p in (ROOT / "toolchain/sdl2" / f).glob("*SDL2*") if p.is_file()]:
        if ".so" in library.name or library.suffix in (".dll", ".dylib"):
            shutil.copy2(library, program.parent / library.name)


def make(build: Path) -> None:
    slowly(0.30, 0.45, "Translating the game", partial(discs.translate, build), 25)
    put_filters_beside(build / PROGRAM)
    for cache in ("ZIG_GLOBAL_CACHE_DIR", "ZIG_LOCAL_CACHE_DIR"):  # else it is in the user's own folders
        os.environ[cache] = str(build.parent / "cache/zig")
    compiler.compile_game(build, build / PROGRAM, lambda part, what: progress(0.45 + 0.54 * part, what))
    for left in (build / "gen", build / "objects", build.parent / "cache/zig"):  # some 200 MB, of no more use
        shutil.rmtree(left, ignore_errors=True)


def is_made(request: Request) -> bool:
    """By this release, and from these discs."""
    before = read_done(request.done)
    given = {name: described(p) for name, p in request.images.items() if p.exists()}
    same = len(given) == len(request.images) and all(before.get(n) == d for n, d in given.items())
    return same and before.get("release") == this_release() and (request.build / PROGRAM).exists()


def prepare(request: Request) -> None:
    build, before, release = request.build, read_done(request.done), this_release()
    made = before.get("release") == release and (build / PROGRAM).exists()
    if is_made(request):
        progress(1, "Already built")
        return
    build.mkdir(parents=True, exist_ok=True)
    for left in [*build.glob("*.new"), build / "gen"]:  # of a run that was stopped
        shutil.rmtree(left, ignore_errors=True)
    now = unpack_discs(request, before, is_new_release=before.get("release") != release)
    if not (build / "data/SJ.EXE").exists():
        raise wrong("game", "The DOS version of Space Jam is needed: an .iso image of its CD.")
    request.done.unlink(missing_ok=True)
    if not made:
        make(build)
    lines = [f"release={release}", *(f"{name}={said}" for name, said in now.items())]
    request.done.write_text("\n".join(lines) + "\n", encoding="utf-8")
    progress(1, "Ready to play")


# ---------------------------------------------------------------- playing
def play(request: Request, options: list[str]) -> int:
    program = request.build / PROGRAM
    if not (request.done.exists() and program.exists()):  # a set-up that was stopped leaves pieces
        print("The game is not made yet.", flush=True)
        return NOT_BUILT
    if os.environ.get("RECOMPLAUNCHER_MODE") == "bigpicture":
        options = ["--fullscreen", *options]
    return subprocess.run([str(program), "--saves", str(request.data / "saves"), *options]).returncode


# ---------------------------------------------------------------- by hand
def pick_on_windows() -> list[Path]:
    class OpenFileName(ctypes.Structure):
        _fields_ = [
            ("size", ctypes.c_uint32),
            ("owner", ctypes.c_void_p),
            ("instance", ctypes.c_void_p),
            ("filter", ctypes.c_wchar_p),
            ("custom", ctypes.c_wchar_p),
            ("custom_size", ctypes.c_uint32),
            ("filter_index", ctypes.c_uint32),
            ("file", ctypes.c_void_p),
            ("file_size", ctypes.c_uint32),
            ("title_out", ctypes.c_wchar_p),
            ("title_size", ctypes.c_uint32),
            ("folder", ctypes.c_wchar_p),
            ("title", ctypes.c_wchar_p),
            ("flags", ctypes.c_uint32),
            ("rest", ctypes.c_byte * 64),
        ]

    names = ctypes.create_unicode_buffer(8192)
    ask = OpenFileName(size=0, file=ctypes.addressof(names), file_size=8192)
    ask.size = 152  # of the 64-bit structure
    ask.filter = "Discs (*.iso; *.cue; *.sfc; *.smc)\0*.iso;*.cue;*.sfc;*.smc\0"
    ask.title = "Your Space Jam disc for DOS (.iso), and with Ctrl the others you have"
    ask.flags = 0x00080000 | 0x00000200 | 0x00001000 | 0x00000008  # explorer, several, must exist, keep the folder
    if not ctypes.windll.comdlg32.GetOpenFileNameW(ctypes.byref(ask)):
        return []
    folder, *files = names[:].rstrip("\0").split("\0")
    return [Path(folder) / f for f in files] or [Path(folder)]


def apple_script(*lines: str) -> list[str]:
    return ["osascript", *(part for line in lines for part in ("-e", line))]


PICK_ON_MAC = apple_script(
    "activate",
    'set chosen to choose file with prompt "Your Space Jam disc for DOS (.iso), and with Cmd the others you have" '
    "with multiple selections allowed",
    'set found to ""',
    "repeat with one in chosen",
    "set found to found & POSIX path of one & linefeed",
    "end repeat",
    "found",
)
WAIT_ON_MAC = apple_script(
    "activate",
    'display dialog "Making the game from your disc. It starts by itself in a minute or two." '
    'with title "Space Jam" buttons {"Hide"} giving up after 3600',
)


def say_on_mac(what: str) -> None:
    text = what.replace("\\", "\\\\").replace('"', '\\"')
    subprocess.run(apple_script("activate", f'display dialog "{text}" with title "Space Jam" buttons {{"OK"}} with icon stop'))


def pick() -> list[Path]:
    if WINDOWS:
        return pick_on_windows()
    if MAC_APP:
        said = subprocess.run(PICK_ON_MAC, capture_output=True, text=True).stdout
        return [Path(line) for line in said.splitlines() if line]
    title = "Your Space Jam disc for DOS (.iso), and the others you have"
    for command in (["zenity", "--file-selection", "--multiple", "--separator=\n", f"--title={title}"],):
        if shutil.which(command[0]):
            said = subprocess.run(command, capture_output=True, text=True).stdout
            return [Path(line) for line in said.splitlines() if line]
    sys.exit("Give it your disc: SpaceJamRecomp DISC.iso [Saturn.cue] [PlayStation.cue] [LooneyTunesBBall.sfc]")


def beside(image: Path) -> Path:
    """Of a .bin, its .cue."""
    cue = image.with_suffix(".cue")
    return cue if image.suffix.lower() == ".bin" and cue.exists() else image


def sort_out(paths: list[Path]) -> dict[str, Path]:
    """Which file is which: by its ending, and a .cue by what is on the disc."""
    found: dict[str, Path] = {}
    for image in discs.find_images(paths):
        for name, version in INPUTS.items():
            if name in found or image.suffix.lower() not in version.endings:
                continue
            if image.suffix.lower() == ".cue" and not looks_like(name, image):
                continue
            found[name] = image
            break
    return found


def looks_like(name: str, cue: Path) -> bool:
    opened = {"saturn": discs.saturn.open_disc, "psx": discs.psx.open_disc}[name]
    try:
        opened(cue)
    except discs.WrongDisc:
        return False
    return True


def by_hand(request: Request, arguments: list[str]) -> int:
    paths = [Path(a) for a in arguments if not a.startswith("-")]
    options = [a for a in arguments if a.startswith("-")]
    if not paths and not (request.build / "data/SJ.EXE").exists():
        paths = pick()
        if not paths:
            return 0
    request.images = sort_out(paths)
    waiting = subprocess.Popen(WAIT_ON_MAC, stdout=subprocess.DEVNULL) if MAC_APP and not is_made(request) else None
    try:
        prepare(request)
    finally:
        if waiting:
            waiting.kill()
    return play(request, options)


def main(arguments: list[str]) -> int:
    request, rest, mode = Request(usual_data()), [], ""
    waiting = iter(arguments)
    for argument in waiting:
        name, _, value = argument.removeprefix("--").partition("=")
        if argument in ("--prepare", "--play"):
            mode = argument
        elif argument == "--data":
            request.data = Path(next(waiting, "."))
        elif argument.startswith("--") and value and name in INPUTS:
            request.images[name] = beside(Path(value))
        elif argument in ("-h", "--help"):
            print(__doc__)
            return 0
        else:
            rest.append(argument)
    request.data = request.data.resolve()
    try:
        if mode == "--prepare":
            prepare(request)
            return 0
        return play(request, rest) if mode == "--play" else by_hand(request, rest)
    except (Failed, OSError, RuntimeError) as e:
        print(e, flush=True)
        if not mode and WINDOWS:
            ctypes.windll.user32.MessageBoxW(None, str(e)[-1500:], "Space Jam", 0x10)
        elif not mode and MAC_APP:
            say_on_mac(str(e)[-600:])
        return 1


if __name__ == "__main__":
    for stream in (sys.stdout, sys.stderr):
        if stream:
            stream.reconfigure(encoding="utf-8", errors="replace")
    sys.exit(main(sys.argv[1:]))
