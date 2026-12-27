"""Disassemble the game's program, naming the texts it uses: sjdis.py START [END]   (hexadecimal, as in the file)"""

from __future__ import annotations

import sys
from pathlib import Path

import capstone
from le import LEImage, load_le

PROGRAM = Path(__file__).resolve().parent.parent / "build/data/SJ.EXE"
FIRST_DATA = 0xB0000


def text_at(image: LEImage, address: int) -> str | None:
    try:
        text = image.read(address, 40).split(b"\0")[0]
    except KeyError:
        return None
    return text.decode() if len(text) > 3 and all(32 <= c < 127 for c in text) else None


def disassemble(image: LEImage, start: int, end: int) -> None:
    decoder = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    while start < end:
        instruction = next(decoder.disasm(image.read(start, 16), start, 1), None)
        if not instruction:
            print(f"{start:x}  ??")
            start += 1
            continue
        targets = (image.fixups.get(a, 0) for a in range(start, start + instruction.size))
        texts = [t for a in targets if a >= FIRST_DATA and (t := text_at(image, a))]
        note = "".join(f' ; "{t}"' for t in texts)
        print(f"{start:x}  {instruction.mnemonic} {instruction.op_str}{note}")
        start += instruction.size


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    first = int(sys.argv[1], 16)
    disassemble(load_le(str(PROGRAM)), first, int(sys.argv[2], 16) if len(sys.argv) > 2 else first + 0x80)
