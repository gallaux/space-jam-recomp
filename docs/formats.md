# Disc formats

Worked out for this project from the discs and the games' own unpackers. Offsets are in bytes.
"Low first": the bits of each word are read from the lowest one up.

| What | DOS | Saturn | PlayStation |
|---|---|---|---|
| Players in matches | Smacker, one set per movement | `SPRT`: blocks of 4 x 3 from a book | `.LOS`: blocks of 4 x 4 from a book |
| Small pictures of menus and mini-games | Smacker | `SPRT` | `.HUF`: plain blocks, or 4-bit table decoder |
| Full screens | BMP, 256 colours | raw, 15-bit | `.TIM`, 15-bit, cut in tiles |
| Courts | in the picture file `SJ.DAT` | tiles of 8 x 8, 256 colours | `.TIM` of 256 colours, tiles of 16 x 16 |
| Sound effects | WAV | tone bank, mostly 8-bit | tone bank, 4-bit ADPCM |
| Commentary | WAV, 22 kHz | CD audio | XA, 4-bit ADPCM, 37.8 kHz |
| Videos | Smacker | not used here | `.STR` |

The code that reads each one is named at the end of its section.

## DOS

**`SJ.DAT`** pictures one after another in IFF form (`FORM` ... `PBM `): `BMHD` (width, height, byte 10 = packed), `CMAP` (256 colours), `BODY`.
Packed = ByteRun1: n < 128 copies n + 1 bytes, n > 128 repeats the next byte 257 - n times. Rows are not padded, even odd ones.
Counted from 0: 32 is the ray gun, 35 to 70 small A-Z 0-9, 78 to 123 large `A-Z 0-9 ! % - = + : , . ? "`. (`picture/disc_pictures.c`)

**`SMACK/NAME.CSF`** Smacker videos one after another; each is one set of small pictures.
**`NAME.IDS`** says where they are, 24 bytes a set: flags, then up to 5 offsets into the CSF, `ffffffff` = none. Several = the same set in other
colours. The game counts a set's pictures from 1. (`picture/sprites.c`)

**`SOUND/NAME.SND`** 32-bit offsets (the first / 4 = how many), then WAV files. (`host_menu_sound` in `app/audio.c`)

**`SJ.EXE`** a DOS/4GW "LE" program, Watcom C. (`tools/le.py`)

## Saturn (big-endian)

The files are called `AAAAAAxx`; below, `xx`. Colours are 15-bit, red lowest.

**Full screens** no header. 153600 bytes = 320 x 240; 245760 = 512 x 240, of which 320 are shown. (`picture/consoles.c`)

**Courts** start with the word 256. At 8 width and height in tiles, at 16 in pixels, at 24 the number of tiles, at 48 the 256 colours, at 560
the map (16 bits: tile number x 2), then the tiles, 64 bytes each. Colour 0 = nothing. (`picture/courts.c`)

**Small pictures: `SPRT` files.** Look for the tags:

- `SSEQ`: which `SPAL` a movement uses (16 bits), how many steps, then for each a picture and how long.
- `SPAL`: count, unused, colours. The first colour is pixel value **1**; 0 is transparent.
- `SIMG`: width, height, flags, size (16 bits each), then at 12 either pixels or two offsets.

Flags & 7 says how the pixels are kept:

| Flags & 7 | |
|---|---|
| 0 | plain: rows padded to 8 pixels; 4 bits a pixel if (flags >> 11 & 7) < 2, else 8 |
| 2, 3, 4, 5 | packed: 5, 6, 7 or 8 bits a pixel |

Packed pictures are strips made of blocks of 4 x 3 pixels, taken from a book that several pictures share. The two offsets are E and T:

| Place | |
|---|---|
| E | width, height, x offset, y offset (a byte each), then where the stream starts, from T + 24 (24 bits) |
| T + 15 | three sizes s1, s2, s3 (a byte each) |
| T + 20 | number of blocks |
| T + 24 | the book: 12 pixels a block, in 16-bit words, low first |

The stream is 32-bit words, low first:

1. 1 bit: 1 = strips run down, 0 = across. 6 bits: strips - 1. 3 bits: a - 1. 2 bits: b - 4.
2. For each strip: a bits of pixels to skip, b bits = how many blocks follow.
3. For each block, its number: `1` + s1 bits; or `01` + s2 bits, + 2^s1; or `00` + s3 bits, + 2^s1 + 2^s2.

(`tools/saturn.py`)

**Tone banks** the console's standard format. At 0 four offsets; from 8 to the first of them, the offset of each voice. A voice has its number of
layers - 1 at 2 and 32 bytes a layer from 4: sound address (20 bits, from the lowest 4 of the first word), bit 4 = 8-bit samples, loop start, length.
Not used by the program.

**CD tracks 2 to 8 are the commentary**, many lines in a row; 10 and up are music. `runtime/sound/commentary.inc` says which part is which DOS sound.
Common dumps mark every audio track after the first 2 seconds late; `tools/saturn.py` puts that right.

## PlayStation (little-endian)

**`.TIM`** the console's standard picture.

**`.MET`** a small archive: count, then for each file its name (ended by 0, padded to 4), offset, 0. A file starts with a 12-byte header.

**Screens and places in tiles.** `.BGD` in a MET: at 16 width, height, tile width, tile height (a byte each), then the map, 16 bits a tile, `ffff` =
nothing. `.CEL`: from 20, 8 bytes a tile: x, y, -, - , page (16 bits at 6). The tile is in video memory at x + (page & 15) x 64,
y + (page >> 4 & 1) x 256. The matching `.TIM` says where in video memory it goes. (`tools/psx_pictures.py`, `picture/courts.c`)

**Players: `TOM/PLAYERS/NAME.BIN`**, an archive like MET. Its `.LOS`, after the 12 bytes:

| Offset | |
|---|---|
| 0 | 3 |
| 2, 4 | where the blocks and the colours start |
| 6, 10 | number of colours, of pictures |
| 14 | bits a pixel - 4 |
| 40 | four 32-bit masks: the number of 1s is the length of a block number of that class |
| 56 | four 32-bit bases, added to it |
| 72 | offset of each picture (32 bits) |

A picture has width - 1 at 4, height - 1 at 6, the number of 4 x 4 blocks at 12, then a stream of 16-bit words, low first. For each block:
`0` = empty; `1`, 2 bits of class, then the number.

Pixels of a block, low first: 4 bits = 8 bytes, two pixels each. 5 bits = 20 bytes for two blocks: 4 bytes with the top bits of both, then 8 bytes
each with the low 4 bits. 6 bits = 12 bytes: 4 with the top 2 bits, 8 with the low 4. The low halves come as two 32-bit words for rows 0-1 and
2-3; a row is every other half byte. The program only uses this for the furniture of the trophy room.

**Small pictures: `.HUF`.** The first byte says which of two kinds.

*0: plain blocks.* 16-bit header from 2: where the blocks start, -, colours, -, pictures. At 24 the offset of each picture, then the colours. A picture:
width at 4, height at 6, number of 4 x 4 blocks at 12, at 16 one bit per block (in whole 32-bit words), then a 16-bit block number for each 1.
A block is 16 bytes, 8 bits a pixel.

*2: packed.* 16-bit header from 2: offsets of the tables, the runs and the colours, then the number of runs, pictures and colours; at 16 mask
and first value. The byte at 1 is where the picture offsets are. A picture: width - 1 at 4, number of 8 x 8 blocks at 12, base at 16, at 20 one bit
per block, then for each 1 a 16-bit offset (x 2, from the base), or `ffff` and 32 bits from the start of the file.
A block is read 4 bits at a time, high half first: `table[state + n]` (32 bits) gives the next state (low half) and a run (high half). A run is its
length, then differences, last one first; each is added to the value so far, `& mask`, and gives a pixel. 64 pixels make the block.

The extension does not tell which it is: in `JUDD/TROPHY/TROPHY.MET`, the trophy room's furniture, `.LOS` files are of all three kinds. The couch, the table and the
armchairs are in `TROPHYBG.MET`, each as a whole screen in tiles. (`tools/psx.py`)

**In a match: `TOM/GAME.BIN`** `CIRCLES` (arrow, oval, full oval, square; 8 palettes), `GUN` and `GUNNUMS` (shot clock), `CARDS` (portraits, in the DOS version's order), `TURBOBAR` (full to
empty), `TRON` (scoreboard), `MSGS` (signs), `BALL`, `MARVIN`. Colours with bit 15 set are see-through.

**Locker room: `MATT/META/*.HUF`, `MATT/LOCKER/DOORS.HUF`, `MATT/LOCKER2/L1ART.BIN`. Space Race ships: `JOHN/SPACE/SHIP1` to `SHIP9.LOS`**, 128 directions each, `.HUF` of kind 0.

**Fonts: `MATT/FONT/NAME.BIN` + `.TIM`.** The TIM has 16-bit colours. The BIN has 10 bytes a letter: letter, width, height, x, y (16 bits each).
`FFONTH` = chosen, `FFONT` = not. (`tools/psx.py`)

**Crowd: `JUDD/CROWD/CBANM.TIM`** 28 palettes of 16 colours from 0x4fc, then a sheet of 1024 x 256, 4 bits a pixel, from 0x87c.

**Videos: `.STR`** 2336-byte sectors, picture and sound mixed. Pictures are the console's standard MDEC, versions 2 and 3, 320 x 240 at 15 a second.
(`picture/str.c`)

**Speech: `STR0/*.IXA`** 2336-byte sectors of standard XA ADPCM, mono, 37.8 kHz, 4 bits, several streams woven together (the channel is byte 1).

**Sound effects: `VABS/*.VH`, `*.VB`** the console's standard banks of 4-bit ADPCM.

## SNES: Looney Tunes B-Ball (USA, 2 MB, no header; low byte first)

`$bb:aaaa` is at (bb & 7F) x 8000h + (aaaa & 7FFFh) in the file. All of it is read by `tools/snes.py`.

**Moves** at B8000h: for each of 9 (0 ball and effects, Bugs, Daffy, Elmer, Wile E., Taz, Sam, Sylvester, Marvin) F8h bytes of 16-bit addresses,
from 36 before the start. There: 3 bytes a step (bank in the low 6 bits, address), `FF` = end.

**A pose**: how many pieces, how many of those are 16 x 16, a byte, then the pieces: y (top bit: upside down; the rest - 99), x (top bit: mirrored;
7 bits with sign), and 4 tile numbers (16 x 16) or 1 (8 x 8). Lone black dots, also those hanging on to the feet, are the shadow.

**A tile number**: high byte = entry of the table at 8BCDh (address, bank, size). Size bit 7: plain tiles of 32 bytes. Else size bytes each:
4 bytes say which of the 32 are not 0, then those.

**Packed data** (clothes' colours): unpacked size (16 bits), mode (1), then commands. It is written from the last byte to the first.

| First byte | |
|---|---|
| 1nnnn ddd + byte | copy n + 3 bytes from d + 1 back (11 bits) |
| 01nnnnnn | n + 1 bytes follow |
| 001nnnnn | copy one byte from n + 1 back |
| 000nnnnn | the next byte n + 2 times; n = 0: end |

Clothes: `$87:F827`, 4 palettes of 16 for each player, the first is used.
