<p align="center"><img src="docs/images/banner.png" alt="Space Jam Recomp"></p>

**Static recompilation of *Space Jam* (Sculptured Software / Acclaim, DOS, 1996) to native C.**

No DOSBox: the original x86 code is translated to C and built for your computer. It takes the best graphics and sound of the DOS, Saturn and
PlayStation versions, shows more of the court, and lets four people play, also online. **Windows and Mac.**

<p align="center"><img src="docs/images/four-players.jpg" alt="Four players, widescreen" width="854"></p>

> 💿 **You need your own copy of the game.** This repository contains no game files and no code made from them.

## Features

| | |
|---|---|
| 🏀 **1 to 4 players** | Any split of teams, any mix of keyboards and controllers |
| 🌐 **Online** | Two to four people, with rollback: a slow connection does not make your player slow |
| 🖥️ **Widescreen** | Matches really show more of the court. 60 pictures a second; the animations keep their speed |
| 💿 **The best of three discs** | Only the DOS one is needed, the others are used automatically. [What comes from where, and why](docs/versions.md) |
| 👕 **Costumes** | Seven players as they were in *Looney Tunes B-Ball* (SNES), if you have that game too |
| 🎮 **Mini-games** | Whenever you like, also online |
| 🔓 **7 hidden courts, 17 cheats** | Once typed at the DOS prompt, now in a menu |
| ⚙️ **Settings in the game's own style** | Keys and buttons, display, sound. The look of an old TV too, if you like |

<p align="center"><img src="docs/images/before-after.jpg" alt="The same moment in the original and here"><br><em>Left: DOS, 1996. Right: Recomp. The mark under a player fills up when they have the ball.</em></p>

| Settings | A hidden court |
|---|---|
| ![Settings](docs/images/settings.jpg) | ![Western town](docs/images/hidden-court.jpg) |
| **Before a match, black in the original** | **Daffy's trophy room** |
| ![Loading screen](docs/images/loading.jpg) | ![Trophy room](docs/images/trophy-room.jpg) |

### Like on an old TV

Nine filters, in F1 > Display or with F12. Two of them, up close:

<p align="center"><img src="docs/images/crt-lottes.jpg" alt="CRT Lottes" width="854"><br><em>CRT Lottes</em></p>
<p align="center"><img src="docs/images/crt-royale.jpg" alt="CRT Royale" width="854"><br><em>CRT Royale</em></p>

## Status

| | |
|---|---|
| Matches, tournament, mini-games, films, credits | ✅ |
| Windows, Mac | ✅ |
| Controllers | ✅ |
| Saturn and PlayStation pictures, music, commentary | ✅ |
| Online | 🚧 works between copies on one computer with simulated delays, not yet tried between two |

## Build

1. Install Python 3, then `pip install capstone`.
2. Install the compiler:
   - **Windows:** Visual Studio with C++, CMake, Ninja, and SDL2's [VC development package](https://github.com/libsdl-org/SDL/releases/tag/release-2.32.10) unpacked in `deps/`.
   - **Mac:** `xcode-select --install`, then `brew install cmake sdl2`.
3. Give it your discs, or a folder with all of them:

```
python build.py DOS.iso [Saturn.cue] [PlayStation.cue] [LooneyTunesBBall.sfc]
```

The result is `build/SpaceJam` (`.exe` on Windows). To add another disc later, run it again with just that one.

Optional, for the CRT filters: put [librashader](https://github.com/SnowflakePowered/librashader) 0.12 and RetroArch's
[slang-shaders](https://github.com/libretro/slang-shaders) (as `shaders/`) in `deps/librashader/` before building.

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

## Two games, one set of players

*Looney Tunes B-Ball* came out for the SNES in 1995, *Space Jam* in November 1996, with the film. Both were made by Sculptured Software in
Salt Lake City, the first for Sunsoft, the second for Acclaim. Comparing their pictures shows that *Space Jam*'s toons
**are** the *B-Ball* ones, redrawn with the film's shirts: the same size, almost the same number of colours, and most of the 65 moves match
one to one. [The comparison](docs/versions.md#looney-tunes-b-ball-snes)

| Playable toons | |
|---|---|
| In both | Bugs, Daffy, Elmer, Wile E. Coyote, Taz, Yosemite Sam, Sylvester |
| Only in *B-Ball* | Marvin the Martian, who is the referee in *Space Jam* |
| New in *Space Jam* | Lola Bunny, Foghorn Leghorn, Porky Pig, Pepé Le Pew |

So the old clothes fit. With your own copy of *B-Ball* (USA version), F1 > Looks > B-Ball costumes puts the seven back in what they wore in 1995, in
matches. Looks only: they play the same. The sounds of props they don't have there, such as Wile E.'s springs, are left out.

<p align="center"><img src="docs/images/costumes.jpg" alt="Daffy, Bugs and Elmer in Space Jam's clothes, and in those of Looney Tunes B-Ball" width="640"><br><em>The same moment without and with costumes.</em></p>

## Added to the original

- The pause menu has an Options line, which opens the same settings as F1.

## Fixed in the original

- Marvin turns to where the ball is, and has a shadow.
- From the tournament's second game on, only the space bar left the player selection. Now the confirm button does too.
- The mark under each player now has the colour of their controller on Select Team.
- Skipping a film with a controller, or with Enter, no longer presses Play Game as well.

## How it works

```
SJ.EXE (from your disc)
   │  tools/recomp.py
   ▼
build/gen/*.c        one C function for each of the game's
   │  + runtime/     processor, DOS, sound, picture, online play, rewritten functions
   ▼
build/SpaceJam
```

[How it works](docs/how-it-works.md) · [The three versions compared](docs/versions.md) · [Disc formats](docs/formats.md)

## Licence

GPL-3.0. The translator and much of the runtime come from [DoubleTroubleRecomp](https://github.com/Linkatplug/DoubleTroubleRecomp)
(MIT), parts of online play from cps2recomp by Tommy McLeroy (GPL-3.0).

Not affiliated with the owners of *Space Jam*. The game, its characters and everything in the screenshots belong to them.
