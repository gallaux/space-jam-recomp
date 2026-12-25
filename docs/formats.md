# Disc formats

Worked out for this project. Offsets in bytes. "Bits, low first" = the lowest bit of each word is read first.

## DOS

**`SMACK/NAME.CSF`** Smacker videos one after another; each is one set of small pictures.
**`NAME.IDS`** 24 bytes per set: flags, then up to 5 offsets into the CSF, `ffffffff` = none. Several = the same set in other colours.
The game counts a set's pictures from 1.

**`SOUND/NAME.SND`** offsets (the first / 4 = how many), then WAV files.

## Saturn (big-endian)

**245760 or 153600 bytes** a 512 x 240 or 320 x 240 picture, 15-bit colour, red lowest.

**First word 256** a court: at 8 width and height in tiles, at 16 in pixels, at 24 number of tiles; at 48 256 colours; at 560 the map
(tile number x 2); then tiles of 8 x 8.

**`SPRT`** small pictures. `SPAL`: count, unused, colours; the first is pixel value 1. `SIMG`: width, height, flags, size.
Flags & 7: 0 = plain pixels, rows padded to 8. 2, 3, 4, 5 = packed with 5, 6, 7, 8 bits a pixel, and then:

- E (32 bits), T (32 bits): places in the file.
- At E: width, height, x offset, y offset (bytes), stream offset from T + 24.
- At T: sizes s1 s2 s3 at 15, number of blocks at 20, blocks of 4 x 3 pixels at 24 (16-bit words, low first).
- Stream (32-bit words, low first): 1 bit direction (1 = strips run down), 6 bits strips - 1, 3 bits a - 1, 2 bits b - 4.
  Each strip: a bits of pixels to skip, b bits of blocks, then each block: `1` + s1 bits, `01` + s2 bits (+ 2^s1), `00` + s3 bits (+ 2^s1 + 2^s2).

**Sound banks** the console's standard tone format, 8-bit samples.

## PlayStation (little-endian)

**`.MET`** count, then name (padded to 4), offset, size. `.BGD` = map (width, height, tile size at 16), `.CEL` = where each tile is in video memory.

**`.LOS`** players: blocks of 4 x 4. Bits, low first: `0` = empty block, `1` + 2 bits class + index of the class's length.

**`MATT/FONT/*.BIN` + `.TIM`** menu fonts. The TIM is 16-bit; the BIN has 10 bytes a letter: letter, width, height, x, y (16 bits each). FFONTH = selected, FFONT = not.

**`.HUF`, first byte 0** blocks of 4 x 4, 8 bits. A mask with one bit per block, then a 16-bit index for each 1.

**`.HUF`, first byte 2** 16-bit header from 2: tables, runs, palette (offsets), number of runs, pictures, colours; at 16 mask, first value.
Picture: width - 1 at 4, blocks at 12, base at 16, mask at 20, then a 16-bit offset (x 2, from the base) per 8 x 8 block, or `ffff` and
32 bits from the start of the file. A block is read 4 bits at a time, high half first: `table[state + n]` gives the next state (low 16 bits) and a run
(high 16): its length, then differences, last one first. Each is added to the value, `& mask`.

**`JUDD/CROWD/CBANM.TIM`** 28 palettes of 16 from 0x4fc, then a 1024 x 256 sheet, 4 bits a pixel, from 0x87c.
