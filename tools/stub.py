"""Empty stand-ins for the translated game, so that the program compiles and links where there is no disc (CI): stub.py
Refuses to touch a real translation. The result does nothing when run."""
import os, re, sys
here = os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."); gen = os.path.join(here, "build", "gen"); run = os.path.join(here, "runtime")
if os.path.exists(os.path.join(gen, "sj_000.c")): sys.exit("build/gen holds a real translation")
text = "".join(open(os.path.join(run, f), encoding="utf-8").read() for f in sorted(os.listdir(run)) if f.endswith((".c", ".cpp", ".h")))
text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
used = set(re.findall(r"\bF_[0-9a-f]{8}(?:_orig)?\b", text))
for f, args in re.findall(r"^(?:MOVED|PICTURE|PLAIN|SHADOW)\((F_[0-9a-f]{8})(.*)", text, re.M): used |= {f, f + "_orig"}
used |= {f + "_orig" for f in re.findall(r"\b(?:MOVED|PICTURE|PLAIN|SHADOW)\((F_[0-9a-f]{8})", text)}
own = set(re.findall(r"^void (F_[0-9a-f]{8})\(void\)", text, re.M)) | set(re.findall(r"\b(?:MOVED|PICTURE|PLAIN|SHADOW)\((F_[0-9a-f]{8})", text))
used |= {"F_00010000"}
os.makedirs(gen, exist_ok=True)
with open(os.path.join(gen, "recomp_sj.h"), "w") as h:
    h.write("/* stand-in, not the game (tools/stub.py) */\n#pragma once\n" + "".join(f"void {f}(void);\n" for f in sorted(used)))
    h.write("#define SJ_ENTRY F_00010000\n#define SJ_STACK 0x200000u\nextern const FnEntry sj_fn_table[];\nextern const unsigned sj_fn_count;\n")
with open(os.path.join(gen, "stub.c"), "w") as c:
    c.write('#include "cpu.h"\n#include "recomp_sj.h"\n' + "".join(f"void {f}(void) {{}}\n" for f in sorted(used - own)))
    c.write("const FnEntry sj_fn_table[] = {{0x110000u, F_00010000}};\nconst unsigned sj_fn_count = 1;\n")
print(f"{len(used)} functions, {len(used - own)} empty")
