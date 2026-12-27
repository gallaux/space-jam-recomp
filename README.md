# space-jam-recomp

Turns **your own copy** of the 1996 MS-DOS game *Space Jam* into a native program for modern computers, with the best graphics and sound
of its DOS, Saturn and PlayStation versions.

![Four players, widescreen](docs/images/four-players.jpg)

**Status:** plays from start to credits on Windows. Online play was only tested between copies on one computer, with simulated delays.
The Mac code compiles but has never been run on a Mac.

## Features

- **1 to 4 players**, any split of teams, on one computer, a home network or the internet. Online play uses rollback, so a slow
  connection does not make your player slow.
- **Widescreen** matches that really show more of the court.
- The look of an old TV, if you like (RetroArch's CRT filters).
- **The best of three discs.** Only the DOS one is needed; the others are used automatically if you have them. [What comes from where, and why](docs/versions.md)
- **Costumes**: seven players as they were in *Looney Tunes B-Ball* (SNES), if you have that game too.
- **Settings in the game's own style** (F1): keys and controller buttons, display, sound.
- **Mini-games** whenever you like, also online.
- **The 7 hidden courts and 17 cheats**, once typed at the DOS prompt, in a menu.
- 60 pictures a second. The game's own animations keep their original speed.

![The same moment in the original and here](docs/images/before-after.jpg)
*Left: DOS, 1996. Right: here. The mark under a player fills up when they have the ball.*

| Settings | A hidden court |
|---|---|
| ![Settings](docs/images/settings.jpg) | ![Western town](docs/images/hidden-court.jpg) |
| **Before a match, black in the original** | **Daffy's trophy room** |
| ![Loading screen](docs/images/loading.jpg) | ![Trophy room](docs/images/trophy-room.jpg) |

## Build

You need Python 3 with `capstone` (`pip install capstone`), and:

- **Windows:** Visual Studio with C++, CMake, Ninja, and SDL2's [VC development package](https://github.com/libsdl-org/SDL/releases/tag/release-2.32.10) unpacked in `deps/`.
- **Mac:** `xcode-select --install`, then `brew install cmake sdl2`.

    python build.py DOS.iso [Saturn.cue] [PlayStation.cue] [LooneyTunesBBall.sfc]

Only the DOS disc is required. A folder is searched for all of them. To add another disc later, run it again with just that one. The result is `build/SpaceJam` (`.exe` on Windows).

Optional, for the CRT filters: [librashader](https://github.com/SnowflakePowered/librashader) 0.12 and RetroArch's
[slang-shaders](https://github.com/libretro/slang-shaders). Put the library and `shaders/` in `deps/librashader/` before building.

## Play

| | Keyboard 1 | Keyboard 2 | Keyboard 3 | Keyboard 4 (keypad) | Controller |
|---|---|---|---|---|---|
| Move | arrows | W D X A | T H G F | 8 6 5 4 | left stick or D-pad |
| Pass / steal | right Ctrl | I | B | 0 | A |
| Shoot / jump | right Alt | K | N | . | B |
| Turbo | right Shift | J | V | + | Y, shoulders, triggers |
| Switch player | / | U | C | - | X |
| Confirm in menus | Enter | J | B or V | 0 or + | A |
| Pause | Esc | | | | Start |

Four can play, in any mix. Controllers come first, keyboard players fill the places left. Many keyboards lose keys when several people press at once.

- **F1** (Select or Guide on a controller): all settings, keys and cheats. The mouse works there and on the main menu. **F11**: full screen. **F12**: next filter.
- On a controller, **B** goes back: from Select Team and the player selection, to the main menu (Esc on a keyboard). Between two games of a tournament it does nothing; Esc there ends the tournament.
- Up to three people a side. The computer plays the rest.
- Saves and settings are in `build/saves`.

## Online

Main menu > **Online Play**. Two to four people on two to four computers, one or two people at each.

- The host chooses a match or a mini-game (left / right). Later, Online Play starts another mini-game without leaving.
- Mini-games have one player a side, as in the original: with more people, teammates take turns.
- Same network: the game shows up in the list. Otherwise type the address the host's screen shows.
- If others cannot join, open UDP port 7996 in the host's router.
- Everybody needs the DOS disc and the same version of this program. The other discs make no difference; B-Ball costumes are each player's own choice.

## Costumes

![Bugs and Sylvester without and with costumes](docs/images/costumes.jpg)

F1 > Looks > B-Ball costumes. Bugs, Daffy, Elmer, Wile E. Coyote, Taz, Sam and Sylvester then play their matches as they were in
*Looney Tunes B-Ball* (USA version needed). Looks only: they play the same. The sounds of props they don't have there, such as Wile E.'s springs, are left out.

## Added to the original

- The pause menu has an Options line, which opens the same settings as F1.

## Fixed in the original

- Marvin turns to where the ball is, and has a shadow.
- From the tournament's second game on, only the space bar left the player selection. Now the confirm button does too.
- The mark under each player now has the colour of their controller on Select Team.

## Never share `build/`

It contains the game. This repository must not: run `python tools/check_clean.py` before every commit.

More: [the three versions compared](docs/versions.md), [disc formats](docs/formats.md), [how it works](docs/how-it-works.md).

## Licence

GPL-3.0. The translator and much of the runtime come from [DoubleTroubleRecomp](https://github.com/Linkatplug/DoubleTroubleRecomp)
(MIT), parts of online play from cps2recomp by Tommy McLeroy (GPL-3.0).

Not affiliated with the owners of *Space Jam*. The game, its characters and everything in the screenshots belong to them.
