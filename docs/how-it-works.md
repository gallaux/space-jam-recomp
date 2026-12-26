# How it works

`build.py` does four things:

1. `tools/iso.py`, `saturn.py`, `psx.py`, `snes.py` unpack the discs and the SNES game into `build/data`, `saturn`, `psx`, `snes`.
2. `tools/recomp.py` translates `SJ.EXE` (32-bit, Watcom) into C, in `build/gen`. One C function `F_xxxxxxxx` per game function.
3. `runtime/` stands in for DOS and the PC.
4. CMake builds `SpaceJam` (the game) and `sj_headless` (tests, no window).

## Where things are

| `runtime/` | |
|---|---|
| `dos.c`, `machine.c`, `cpu.c`, `fpu.c` | DOS, memory, hardware, processor |
| `tasks.c`, `coro.c`, `clock.c` | the game's own tasks, and a clock that counts frames |
| `overrides.c`, `overrides_sj.txt` | game functions replaced by hand |
| `input.c`, `sound.c` | controls, sound |
| `snap.c`, `net.cpp`, `online_ui.c` | rewinding, online play, its screens |
| `wide.c`, `courts.c` | matches: widescreen, courts |
| `enhance.c`, `sprites.c` | menus and mini-games: pictures, music, commentary, PlayStation lettering (`letters.inc`: which word is where) |
| `costumes.c`, `costumes.inc` | the costumes: which SNES picture stands for which, and where the ball is held in dunks |
| `minigames.c` | starting a mini-game from the main menu, alone or online |
| `host_sdl.c`, `video.c` | window, filters |
| `settings.c`, `game_menu.c` | settings, the F1 menu (its artwork and letters come from the disc) |

## Rules

- **The game must run the same with and without every improvement.** Pictures are only changed on their way to the screen. Otherwise
  online play breaks.
- State the game depends on must be registered with `snap_region`, or rewinding loses it.
- Game addresses are written as in the file: `G(0x138744)`.

## Replacing a game function

1. Read it: `python tools/sjdis.py START END` (hexadecimal).
2. Add its address to `runtime/overrides_sj.txt`.
3. Write `void F_xxxxxxxx(void)`. The original stays callable as `F_xxxxxxxx_orig`. Arguments are in EAX, EDX, EBX, ECX: `R(0)`, `R(2)`, `R(3)`, `R(1)`.
4. Run `python build.py` without arguments.

Other changes need only the compiler (`build.bat`, or `cmake --build build/out`).

## Testing

    build/out/sj_headless build/data SAVES OUT FRAMES EVERY [options] [FRAME:KEY ...]

Runs without a window, writes a picture every EVERY frames to OUT and prints a checksum. Same checksum = same game.
Keys are PC scancodes in hexadecimal: `1100:1c` presses Enter at frame 1100.
`pads:f` connects controllers (a mask), `keyed:c` says which of them are keyboard players 3 and 4, `p2:1500:8:40` holds bits 8 (`input.h`) of the second for 40 frames.

| Option | |
|---|---|
| `--better build` | use the Saturn and PlayStation discs |
| `--wide` | widescreen |
| `--rewind 12 --check` | rewind all the time; the checksum must not change |
| `--host N`, `--join ADDRESS`, `--people 2` | online |
| `--net LAG,JITTER,LOSS`, `--random SEED` | a bad connection, random players |
| `--cheats MASK` | cheats, one bit each, in the order of `settings.c`; bits 17 to 20: which court |
| `--mini N` | mini-game 1 to 6 (`rt.h`) |
| `--letters` | PlayStation lettering |
| `--costumes` | B-Ball costumes on |
| `--win`, `--half` | win every match, or go through half-time first |
| `--poke FRAME:ADDRESS:VALUE` | change the game's memory |
| `-m FILE` | write all memory at the end |

## On GitHub

Every push checks that nothing from the game is in the repository, and compiles and links the program on Windows and Mac
(`.github/workflows/ci.yml`). There is no disc there, so `tools/stub.py` stands in for the translated game and nothing is run: play-test
before you push. A tag `v1.2` makes a release of the source, never a program: that would contain the game.
