# sj-recomp (working title)

Turns **your own copy** of the 1996 MS-DOS game *Space Jam* into a native program for modern computers.
Windows works. The Mac code compiles but has never been run on a Mac.

## Build

You need Python 3 with `capstone` (`pip install capstone`), and:

- **Windows:** Visual Studio with C++, CMake, Ninja, and SDL2's [VC development package](https://github.com/libsdl-org/SDL/releases/tag/release-2.32.10) unpacked in `deps/`.
- **Mac:** `xcode-select --install`, then `brew install cmake sdl2`.

    python build.py DOS.iso [Saturn.cue] [PlayStation.cue]

Only the DOS disc is required. A folder is searched for all three. The result is `build/SpaceJam` (`.exe` on Windows).

Optional, for upscaling and CRT filters: [librashader](https://github.com/SnowflakePowered/librashader) 0.12 and RetroArch's
[slang-shaders](https://github.com/libretro/slang-shaders). Put the library and `shaders/` in `deps/librashader/` before building.

## Play

| | Player 1 | Player 2 | Controller (up to 4) |
|---|---|---|---|
| Move | arrows | W D X A | left stick or D-pad |
| Pass / steal | right Ctrl | I | A |
| Shoot / jump | right Alt | K | B |
| Turbo | right Shift | J | Y, shoulders, triggers |
| Switch player | / | U | X |
| Pause | Esc | | Start |

- **F1** (Guide, or Back + Start on a controller): all settings, keys and cheats. **F11**: full screen. **F12**: next filter.
- One to four players, any split of teams, up to three a side. The computer plays the rest.
- Saves and settings are in `build/saves`.

## Online

Main menu > **Network Play**. Two to four people on two to four computers, one or two people at each.

- The host chooses a match or a mini-game (left / right). Later, Network Play starts another mini-game without leaving.
- Mini-games have one player a side, as in the original: with more people, teammates take turns.
- Same network: the game shows up in the list. Otherwise type the address the host's screen shows.
- If others cannot join, open UDP port 7996 in the host's router.
- Everybody needs the DOS disc and the same version of this program. The other discs make no difference.

## What each disc adds

The best version of each thing is used automatically. Nothing changes in the game itself.

| | Taken from |
|---|---|
| Players in matches, courts, locker room, introduction videos, mini-game cards | PlayStation |
| Player selection, portraits, buttons, Hall of Hijinx, Shoot Out, most full-screen pictures | Saturn |
| Music, commentary | Saturn |
| Sound effects, crowd, trophy room | DOS |
| Controllers on Select Team, menu lettering | your choice: F1 > Display |

## Changed from the original

- Widescreen matches, upscaling, 4 players at one computer, online play with rollback.
- The settings menu lists the 17 cheats that used to be typed on the command line.
- F1 > Mini-games plays any of the six directly.
- The seven hidden courts can be chosen (F1 > Cheats > Hidden courts). They needed `sj courts` at the DOS prompt, which picked one at random.
- From the tournament's second game on, only the space bar left the player selection. Now the confirm button does too.

## Never share `build/`

It contains the game. This repository must not: run `python tools/check_clean.py` before every commit.

More: [how it works](docs/how-it-works.md), [disc formats](docs/formats.md).

## Licence

GPL-3.0. The translator and much of the runtime come from [DoubleTroubleRecomp](https://github.com/Linkatplug/DoubleTroubleRecomp)
(MIT) and parts of online play from cps2recomp (GPL-3.0,
by Tommy McLeroy). Not affiliated with the owners of *Space Jam*.
