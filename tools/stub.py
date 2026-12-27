"""Empty stand-ins for the translated game, so that the program compiles and links where there is no disc (CI): stub.py

Refuses to touch a real translation. The result does nothing when run.
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GENERATED = ROOT / "build/gen"
FUNCTION = r"F_[0-9a-f]{8}"
ENTRY = "F_00010000"

HEADER = """/* stand-in, not the game (tools/stub.py) */
#pragma once
{declarations}
#define SJ_ENTRY {entry}
#define SJ_STACK 0x200000u
extern const FnEntry sj_fn_table[];
extern const unsigned sj_fn_count;
"""
SOURCE = """#include "cpu.h"
#include "recomp_sj.h"
{definitions}
const FnEntry sj_fn_table[] = {{{{0x110000u, {entry}}}}};
const unsigned sj_fn_count = 1;
"""


def main() -> None:
    if (GENERATED / "sj_000.c").exists():
        sys.exit("build/gen holds a real translation")
    files = (p for p in sorted((ROOT / "runtime").rglob("*")) if p.suffix in (".c", ".cpp", ".h"))
    code = re.sub(r"/\*.*?\*/", "", "".join(p.read_text(encoding="utf-8") for p in files), flags=re.S)
    used = {ENTRY, *re.findall(rf"\b{FUNCTION}(?:_orig)?\b", code)}
    ours = set(re.findall(rf"^void ({FUNCTION})\(void\) {{", code, re.M))
    GENERATED.mkdir(parents=True, exist_ok=True)
    declarations = "\n".join(f"void {f}(void);" for f in sorted(used))
    definitions = "\n".join(f"void {f}(void) {{}}" for f in sorted(used - ours))
    (GENERATED / "recomp_sj.h").write_text(HEADER.format(declarations=declarations, entry=ENTRY))
    (GENERATED / "stub.c").write_text(SOURCE.format(definitions=definitions, entry=ENTRY))
    print(f"{len(used)} functions, {len(used - ours)} empty")


if __name__ == "__main__":
    main()
