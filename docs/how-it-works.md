# How it works

`build.py` (for developers) and `setup.py` (what a download runs) do four things:

1. `tools/iso.py`, `saturn.py`, `psx.py`, `snes.py` unpack the discs and the SNES game into `build/data`, `saturn`, `psx`, `snes`.
2. `tools/recomp.py` translates `SJ.EXE` (32-bit, Watcom) into C, in `build/gen`. One C function `F_xxxxxxxx` per game function.
3. `runtime/` stands in for DOS and the PC.
4. `SpaceJam` is compiled: by CMake with your compiler, which also makes `sj_headless` (tests, no window), or by `tools/compile.py` with the zig in the download.

## Where things are

| `runtime/` | |
|---|---|
| `machine/` | what stands in for the PC: processor, DOS, hardware, the game's own tasks, a clock that counts frames |
| `game/` | game functions replaced by hand (`overrides.c`, `overrides_sj.txt`), controls, mini-games, Options in the pause menu, rewinding (`snap.c`) |
| `picture/` | what is changed on the way to the screen |
| `sound/` | mixing, the consoles' music and commentary |
| `online/` | online play (`net.cpp`), its screens |
| `app/` | the window: picture, filters, sound, keys and controllers, the F1 menu. `headless.c` is the program without one |

In `picture/`:

| | |
|---|---|
| `enhance.c` | decides which of these shows a screen |
| `consoles.c` | reads the pictures of the consoles' discs |
| `backgrounds.c`, `rooms.c`, `trophy_room.c`, `loading.c`, `videos.c`, `film.c` (before a tournament), `credits.c`, `main_menu.c` | whole screens |
| `sprites.h` | small pictures of menus and mini-games, and which file does which; `sprites.inc`: which DOS picture is which console's |
| `match.h` | matches: widescreen, courts, marks, pause, and which file does which |
| `costumes.c`, `costumes.inc` | which SNES picture stands for which, and where the ball is held in dunks |

`tools/` unpacks and translates; `packaging/` puts the downloads together; `tests/` below.

## Rules

- **Never share `build/`**: it contains the game. Nothing from it may get into the repository: run `python tools/check_clean.py` before
  every commit.
- **The game must run the same with and without every improvement.** Pictures are only changed on their way to the screen. Otherwise
  online play breaks. One exception, never online: the film before a tournament (`film.c`).
- State the game depends on must be registered with `snap_region`, or rewinding loses it.
- Game addresses are written as in the file: `G(0x138744)`.

## Replacing a game function

1. Read it: `python tools/sjdis.py START END` (hexadecimal).
2. Add its address to `runtime/game/overrides_sj.txt`.
3. Write `void F_xxxxxxxx(void)`. The original stays callable as `F_xxxxxxxx_orig`. Arguments are in EAX, EDX, EBX, ECX: `R(0)`, `R(2)`, `R(3)`, `R(1)`.
4. Run `python build.py` without arguments.

Other changes need only the compiler (`build.bat`, or `cmake --build build/out`).

## Testing

    python tests/regression.py [NAME ...] [--quick] [--record] [--jobs N]

Plays scripted games without a window and compares checksums of the game, the pictures and the sound with `tests/expected.json`.
The game's must never change. After an intended change to pictures or sound: look or listen, then `--record`. `--quick` leaves out
the three long ones; needs all discs.

    ctest --test-dir build/out          the processor, files, settings, rewinding, letters
    python -m unittest discover tests   the tools

These two need no disc.

    python tests/attack.py              online play, against garbage and hostile packets

One game by hand:

    build/out/sj_headless build/data SAVES OUT FRAMES EVERY [options] [FRAME:KEY ...]

Writes a picture every EVERY frames to OUT and prints the checksums.
Keys are PC scancodes in hexadecimal: `1100:1c` presses Enter at frame 1100.
`pads:f` connects controllers (a mask), `keyed:c` says which of them are keyboard players 3 and 4, `p2:1500:8:40` holds bits 8 (`input.h`) of the second for 40 frames.

| Option | |
|---|---|
| `--better build` | use the Saturn and PlayStation discs |
| `--hash` | checksums only, no pictures written |
| `--wide` | widescreen |
| `--rewind 12 --check` | rewind all the time; the checksum must not change |
| `--host N`, `--join ADDRESS`, `--people 2` | online |
| `--net LAG,JITTER,LOSS`, `--random SEED` | a bad connection, random players |
| `--cheats MASK` | cheats, one bit each, in the order of `app/settings.c`; bits 17 to 20: which court |
| `--mini N` | mini-game 1 to 6 (`rt.h`) |
| `--letters` | PlayStation lettering |
| `--costumes` | B-Ball costumes on |
| `--film` | the PlayStation's film before a tournament: the match begins later |
| `--win`, `--half` | win every match, or go through half-time first |
| `--poke FRAME:ADDRESS:VALUE` | change the game's memory |
| `-m FILE` | write all memory at the end |

## Style

`clang-format` (`.clang-format`) for C and C++, `ruff check` and `ruff format` for Python.

## On GitHub

Every push checks that nothing from the game is in the repository, compiles the program on Windows and Mac, and runs the tests that need
no disc (`.github/workflows/ci.yml`); `tools/stub.py` stands in for the translated game. Run `tests/regression.py` yourself before you
push. A tag `v1.2.3`
makes a release with `docs/releases/v1.2.3.md` as its text.

## Downloads

`packaging/release.py` makes one for each system: this source, zig, Python with Capstone, SDL2, the filters. There is no finished program in it: that would contain
the game. To make them without a release, start the workflow by hand on GitHub. `packaging/check.py` tries each one there.
On Linux, SDL2 and librashader are built from source (`sdl.sh`, `filters.sh`), and every filter must draw a picture (`filters.c`).

`recomplauncher.json` tells launchers how to use a download ([its format](https://github.com/elripalda/RecompLauncher/blob/main/docs/DEVELOPERS.md)):

    SpaceJamRecomp --prepare --game=ISO [--saturn=CUE] [--psx=CUE] [--bball=SFC] --data FOLDER
    SpaceJamRecomp --play --data FOLDER

It names settings as `runtime/app/settings.c` does; `tests/test_tools.py` compares them. Another release makes the game again, from the discs' files it kept.
To check zig's program as the other: `python tools/compile.py --headless`, then `tests/regression.py` with `SJ_HEADLESS` set to it.
