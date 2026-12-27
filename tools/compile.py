"""Compile the translated game and the runtime with zig, which needs nothing else on the computer: compile.py [--headless]

This is how a download builds itself (setup.py). Developers have build.bat and CMakeLists.txt, which also make the tests.
"""

from __future__ import annotations

import hashlib
import os
import platform
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from collections.abc import Callable
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RUNTIME = ROOT / "runtime"
FOLDERS = ("machine", "game", "picture", "sound", "online", "app")
WINDOWS, MAC = os.name == "nt", sys.platform == "darwin"
# The same results from every compiler and processor, or two computers online would drift apart.
SAME = ["-ffp-contract=off", "-fwrapv", "-fno-strict-aliasing", "-fno-sanitize=all"]
FLAGS = ["-O2", *SAME, "-w", "-DNOMINMAX", "-DSDL_MAIN_HANDLED"]

LIBRARIES = ROOT / "toolchain/libraries"
LINK_WINDOWS = [
    "-lldmingw",
    "-NOLOGO",
    "-MACHINE:X64",
    "-STACK:16777216",
    "-BREPRO",
    "-ALTERNATENAME:__image_base__=__ImageBase",
]

Progress = Callable[[float, str], None]


def zig() -> list[str]:
    here = ROOT / "toolchain/zig" / ("zig.exe" if WINDOWS else "zig")
    return [str(here)] if here.exists() else [sys.executable, "-m", "ziglang"]


def target() -> list[str]:
    machine = {"amd64": "x86_64", "x86_64": "x86_64", "arm64": "aarch64", "aarch64": "aarch64"}[platform.machine().lower()]
    system = "windows-gnu" if WINDOWS else "macos.11.0" if MAC else "linux-gnu.2.35"
    return ["-target", f"{machine}-{system}"]


def sdl() -> tuple[list[str], list[str]]:
    """How to compile and link with SDL2: from toolchain/ or deps/, or the system's own."""
    for folder in (ROOT / "toolchain/sdl2", *sorted((ROOT / "deps").glob("SDL2-*"))):
        if (folder / "include").exists():
            libraries = folder / "lib/x64" if (folder / "lib/x64").exists() else folder / "lib"
            return [f"-I{folder / 'include'}"], [f"-L{libraries}", "-lSDL2"]
    found = subprocess.run(["sdl2-config", "--cflags", "--libs"], capture_output=True, text=True, check=True).stdout
    flags = found.split()
    return [f for f in flags if f.startswith(("-I", "-D"))], [f for f in flags if f.startswith(("-L", "-l"))]


def run(command: list[str]) -> None:
    done = subprocess.run(command, capture_output=True, text=True, errors="replace")
    if done.returncode:
        raise RuntimeError(f"{command[-1]}\n{done.stderr[-3000:]}")


def is_current(result: Path, stamp: str) -> bool:
    note = result.with_suffix(".stamp")
    return result.exists() and note.exists() and note.read_text() == stamp


def compile_one(source: Path, result: Path, flags: list[str], headers: str) -> None:
    language = "c++" if source.suffix == ".cpp" else "cc"
    standard = "-std=c++17" if source.suffix == ".cpp" else "-std=gnu11"
    command = [*zig(), language, *flags, standard, "-c", "-o", str(result), str(source)]
    stamp = hashlib.sha256(source.read_bytes() + headers.encode() + " ".join(command).encode()).hexdigest()
    if not is_current(result, stamp):
        run(command)
        result.with_suffix(".stamp").write_text(stamp)


def put_together(parts: list[Path], program: Path, headless: bool) -> None:
    _, link = sdl()
    if (LIBRARIES / "order.txt").exists():
        libraries = [str(LIBRARIES / name) for name in (LIBRARIES / "order.txt").read_text().split()]
        system = "console" if headless else "windows"
        dll = ROOT / "toolchain/sdl2/lib/x64/SDL2.dll"
        options = [*LINK_WINDOWS, f"-SUBSYSTEM:{system},6.0", f"-OUT:{program}"]
        run([*zig(), "lld-link", *options, *map(str, parts), str(dll), *libraries])
        return
    if WINDOWS:
        link += ["-lws2_32", "-liphlpapi"] + ([] if headless else ["-Wl,--subsystem,windows"])
    elif not MAC:
        link += ["-lm", "-lpthread", "-ldl", "-Wl,-rpath,$ORIGIN"]
    else:
        link += ["-Wl,-rpath,@loader_path"]
    run([*zig(), "c++", *target(), "-O2", "-s", *map(str, parts), *link, "-o", str(program)])


def keep_libraries() -> None:
    """For the Windows download. zig makes the C and C++ libraries at its first use: minutes, and version 0.17.1 can stop for
    ever while doing so. With these it only has to link."""
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
        source, program, cache = (Path(folder) / name for name in ("a.cpp", "a.exe", "cache"))
        source.write_text("int main(int, char **) { return 0; }\n")
        command = [*zig(), "c++", *target(), "-O2", "-s", str(source), "-lws2_32", "-liphlpapi", "-o", str(program)]
        places = {"ZIG_GLOBAL_CACHE_DIR": str(cache), "ZIG_LOCAL_CACHE_DIR": str(cache), "ZIG_VERBOSE_LINK": "1"}
        for _ in range(4):  # each goes on where the last one stopped
            try:
                done = subprocess.run(command, capture_output=True, text=True, timeout=300, env={**os.environ, **places})
                break
            except subprocess.TimeoutExpired:
                print("zig stopped: again", flush=True)
        else:
            sys.exit("zig does not get its libraries made")
        line = next(text for text in done.stderr.splitlines() if text.startswith("lld-link"))
        used = [Path(p) for p in re.findall(re.escape(str(cache)) + r"\S+\.(?:lib|obj)", line) if Path(p).stem != "a"]
        LIBRARIES.mkdir(parents=True, exist_ok=True)
        for path in used:
            shutil.copy2(path, LIBRARIES)
        (LIBRARIES / "order.txt").write_text("\n".join(p.name for p in used) + "\n")
        print(f"{len(used)} libraries kept")


def resource(kind: int, name: int, data: bytes) -> bytes:
    ids = struct.pack("<4H", 0xFFFF, kind, 0xFFFF, name)
    entry = struct.pack("<2I", len(data), 32) + ids + struct.pack("<I2H2I", 0, 0x1030 if data else 0, 0, 0, 0) + data
    return entry + bytes(-len(entry) % 4)


def windows_resources(build: Path, objects: Path) -> Path:
    """The icon, from the player's disc, and the manifest, as a .res file. (`zig rc` first builds itself, for half a minute.)"""
    result = objects / "windows.res"
    parts = [resource(0, 0, b""), resource(24, 1, (RUNTIME / "app/spacejam.manifest").read_bytes())]
    if (icon := build / "data/SJAM.ICO").exists():
        data = icon.read_bytes()
        count = struct.unpack_from("<H", data, 4)[0]
        group = data[:6]
        for number in range(count):
            entry = data[6 + 16 * number :][:16]
            size, place = struct.unpack_from("<2I", entry, 8)
            parts.append(resource(3, number + 1, data[place : place + size]))
            group += entry[:12] + struct.pack("<H", number + 1)
        parts.append(resource(14, 1, group))
    result.write_bytes(b"".join(parts))
    return result


def compile_game(build: Path, program: Path, progress: Progress, headless: bool = False) -> None:
    """build/gen holds the translation; program is what comes out."""
    generated, objects = build / "gen", build / "objects"
    objects.mkdir(parents=True, exist_ok=True)
    include, _ = sdl()
    folders = [*(RUNTIME / f for f in FOLDERS), ROOT / "third_party", generated]
    flags = [*target(), *FLAGS, *include, *(f"-I{f}" for f in folders)]
    sources = [*generated.glob("*.c"), *(ROOT / "third_party/cps2recomp").glob("*.cpp")]
    sources += [s for f in FOLDERS for ending in ("*.c", "*.cpp") for s in (RUNTIME / f).glob(ending)]
    app = [s for s in sources if s.parent.name == "app"]
    wanted = [s for s in app if (s.name == "headless.c") == headless]
    sources = sorted([s for s in sources if s not in app] + wanted, key=lambda s: -s.stat().st_size)
    headers = hashlib.sha256(b"".join(p.read_bytes() for f in folders for p in sorted(f.rglob("*.h")))).hexdigest()
    headers += hashlib.sha256(b"".join(p.read_bytes() for p in sorted(RUNTIME.rglob("*.inc")))).hexdigest()
    results = [objects / f"{s.parent.name}-{s.stem}.o" for s in sources]
    total, done = sum(s.stat().st_size for s in sources), 0
    with ThreadPoolExecutor(os.cpu_count()) as workers:
        jobs = [workers.submit(compile_one, s, r, flags, headers) for s, r in zip(sources, results)]
        for source, job in zip(sources, jobs):
            job.result()
            done += source.stat().st_size
            progress(0.95 * done / total, "Compiling")
    progress(0.96, "Putting it together")
    if WINDOWS and not headless:
        results.append(windows_resources(build, objects))
    put_together(results, program, headless)


if __name__ == "__main__":
    if "--libraries" in sys.argv:
        sys.exit(keep_libraries())
    tests = "--headless" in sys.argv
    name = ("sj_headless" if tests else "SpaceJam") + "-zig" + (".exe" if WINDOWS else "")
    compile_game(ROOT / "build", ROOT / "build" / name, lambda part, what: print(f"{part:.2f} {what}"), tests)
