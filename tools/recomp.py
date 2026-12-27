"""Static translator: a 32-bit x86 program (Watcom, DOS/4GW) into C.   recomp.py PROGRAM OUTDIR MODULE

- Code is found by following it from the entry point, the targets of calls and every relocated code address (in an LE every
  absolute address is a relocation, so no pointer to a function is missed).
- One C function per entry point, made of the blocks reached by jumps (a shared block is simply copied); a jump to another
  function's entry becomes a tail call.
- Registers, the stack (in emulated memory) and lazy flags are those of runtime/machine/cpu.h. `call` really pushes the return
  address and `ret` pops it.

The C comes from the user's own copy of the game: it stays in build/ and is not distributed.
"""

from __future__ import annotations

import os
import re
import sys
from collections import defaultdict
from pathlib import Path

import capstone
from capstone import x86 as X
from le import load_le

FNS_PER_FILE = 60

# Functions called with DS or SS pointing elsewhere: keep their segment arithmetic.
FAR_DATA_FNS: set[int] = set()

# "ret" used as a jump into the table of "int n; ret" stubs (3 bytes each): ret address -> table address.
INT_THUNKS = {0x9F398: 0x9F41A, 0x9F419: 0x9F41A}

# The game is loaded this much higher than its file says, above 1 MB as DOS/4GW did: at its own addresses it would share
# memory with the screen (0xA0000) and low DOS memory. Function names keep the file's addresses. As in runtime/machine/rt.h.
REBASE = 0x100000

RUNTIME = Path(__file__).resolve().parent.parent / "runtime"
SETS_FLAGS = set("add sub cmp and or xor test neg inc dec adc sbb mul imul bsf bsr".split())  # noqa: SIM905


class open_changed:
    """Write a text file only when its content changes (keeps builds incremental)."""

    def __init__(self, path):
        self.path, self.parts = path, []

    def __enter__(self):
        return self

    def write(self, s):
        self.parts.append(s)

    def __exit__(self, *exc):
        new = "".join(self.parts)
        if exc[0] is None and not (os.path.exists(self.path) and Path(self.path).read_text(encoding="utf-8") == new):
            with open(self.path, "w", encoding="utf-8") as f:
                f.write(new)


_FPU_KNOWN: set[str] | None = None


def fpu_known() -> set[str]:
    """The x87 instructions there are: the FPU_* of runtime/machine/cpu.h."""
    global _FPU_KNOWN
    if _FPU_KNOWN is None:
        h = (RUNTIME / "machine/cpu.h").read_text(encoding="utf-8")
        _FPU_KNOWN = set(re.findall(r"void FPU_([A-Z0-9]+)\(", h))
    return _FPU_KNOWN


REG32 = {"eax": 0, "ecx": 1, "edx": 2, "ebx": 3, "esp": 4, "ebp": 5, "esi": 6, "edi": 7}
REG16 = {"ax": 0, "cx": 1, "dx": 2, "bx": 3, "sp": 4, "bp": 5, "si": 6, "di": 7}
REG8L = {"al": 0, "cl": 1, "dl": 2, "bl": 3}
REG8H = {"ah": 0, "ch": 1, "dh": 2, "bh": 3}
SEGS = {"es": 0, "cs": 1, "ss": 2, "ds": 3, "fs": 4, "gs": 5}
SEG_IDS = {X.X86_REG_ES: 0, X.X86_REG_CS: 1, X.X86_REG_SS: 2, X.X86_REG_DS: 3, X.X86_REG_FS: 4, X.X86_REG_GS: 5}

JCC = {
    "jo": "OF",
    "jno": "!OF",
    "jb": "CF",
    "jae": "!CF",
    "je": "ZF",
    "jne": "!ZF",
    "jbe": "(CF||ZF)",
    "ja": "!(CF||ZF)",
    "js": "SF",
    "jns": "!SF",
    "jp": "PF",
    "jnp": "!PF",
    "jl": "(SF!=OF)",
    "jge": "(SF==OF)",
    "jle": "(ZF||(SF!=OF))",
    "jg": "(!ZF&&(SF==OF))",
}
SETCC = {"set" + k[1:]: v for k, v in JCC.items()}
COND_FN = {"OF": "cOF()", "CF": "cCF()", "ZF": "cZF()", "SF": "cSF()", "PF": "cPF()"}


def cond_lazy(expr: str) -> str:
    for k, v in COND_FN.items():
        expr = expr.replace(k, v)
    return expr


def fused_cmp(cc: str, sz: int) -> str:
    """The condition right after `cmp a, b` (temporaries a, b)."""
    s = {8: "int8_t", 16: "int16_t", 32: "int32_t"}[sz]
    u = {8: "uint8_t", 16: "uint16_t", 32: "uint32_t"}[sz]
    return {
        "e": f"(({u})a==({u})b)",
        "ne": f"(({u})a!=({u})b)",
        "b": f"(({u})a<({u})b)",
        "ae": f"(({u})a>=({u})b)",
        "be": f"(({u})a<=({u})b)",
        "a": f"(({u})a>({u})b)",
        "l": f"(({s})a<({s})b)",
        "ge": f"(({s})a>=({s})b)",
        "le": f"(({s})a<=({s})b)",
        "g": f"(({s})a>({s})b)",
        "s": f"(({s})(a-b)<0)",
        "ns": f"(({s})(a-b)>=0)",
    }.get(cc)


def fused_test(cc: str, sz: int) -> str:
    s = {8: "int8_t", 16: "int16_t", 32: "int32_t"}[sz]
    u = {8: "uint8_t", 16: "uint16_t", 32: "uint32_t"}[sz]
    return {
        "e": f"(({u})r==0)",
        "ne": f"(({u})r!=0)",
        "s": f"(({s})r<0)",
        "ns": f"(({s})r>=0)",
        "l": f"(({s})r<0)",
        "ge": f"(({s})r>=0)",
        "le": f"(({s})r<=0)",
        "g": f"(({s})r>0)",
        "be": f"(({u})r==0)",
        "a": f"(({u})r!=0)",
        "b": "0",
        "ae": "1",
    }.get(cc)


class Recompiler:
    def __init__(self, exe: str):
        self.img = load_le(exe, REBASE)
        self.code = self.img.code
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
        self.md.detail = True
        self._cache: dict[int, object] = {}
        self.tables: dict[int, list[int]] = {}  # address of the indirect jmp -> targets
        self.table_sites: set[int] = set()
        self.entries: set[int] = set()
        self.unresolved: dict[int, str] = {}
        self.traps: dict[int, str] = {}
        self._labels: set[int] = set()
        self._cur = 0
        self.overrides: set[int] = set()
        self._fused = -1
        self._insns: dict = {}
        self.wait_loops: set[int] = set()  # loops that only wait (WAIT_LOOP)

    # ------------------------------------------------------------------ decoding
    def in_code(self, a: int) -> bool:
        return self.code.base <= a < self.code.base + self.code.vsize

    def ins(self, a: int):
        if a in self._cache:
            return self._cache[a]
        r = None
        if self.in_code(a):
            for i in self.md.disasm(self.img.read(a, 16), a, count=1):
                r = i
        self._cache[a] = r
        return r

    def jump_table(self, i) -> list[int] | None:
        """jmp dword ptr [idx*4 + table] : entries = consecutive relocations to code."""
        op = i.operands[0]
        if op.type != X.X86_OP_MEM:
            return None
        scaled = op.mem.base == 0 and op.mem.scale == 4 and op.mem.index != 0
        prescaled = op.mem.index == 0 and op.mem.base != 0 and op.mem.disp > 0
        if not (scaled or prescaled):
            return None
        t = op.mem.disp & 0xFFFFFFFF
        out = []
        while t in self.img.fixups and self.in_code(self.img.fixups[t]):
            out.append(self.img.fixups[t])
            self.table_sites.add(t)
            t += 4
        return out or None

    def successors(self, i) -> tuple[list[int], list[int], bool]:
        """(jumps within the function, calls, does it go on to the next instruction?)"""
        m, nxt = i.mnemonic, i.address + i.size
        op0 = i.operands[0] if i.operands else None
        if m == "jmp":
            if op0.type == X.X86_OP_IMM:
                return [op0.imm & 0xFFFFFFFF], [], False
            tab = self.jump_table(i)
            if tab:
                self.tables[i.address] = tab
                return tab, [], False
            self.unresolved[i.address] = f"{m} {i.op_str}"
            return [], [], False
        if m in JCC or m in ("loop", "loope", "loopne", "jecxz", "jcxz"):
            return [op0.imm & 0xFFFFFFFF, nxt], [], False
        if m == "call":
            if op0.type == X.X86_OP_IMM:
                return [], [op0.imm & 0xFFFFFFFF], True
            return [], [], True
        if m in ("ret", "retf", "iretd", "iret", "hlt"):
            return [], [], False
        return [], [], True

    # ------------------------------------------------------------------ finding the code
    def loads_ds_ss(self, i) -> bool:
        return i.mnemonic in ("lds", "lss") or (
            i.mnemonic in ("mov", "pop")
            and bool(i.operands)
            and i.operands[0].type == X.X86_OP_REG
            and i.reg_name(i.operands[0].reg) in ("ds", "ss")
        )

    def closure(self, entry: int, stop_at_entries: bool) -> tuple[dict[int, object], set[int], set[int]]:
        insns: dict[int, object] = {}
        labels: set[int] = {entry}
        calls: set[int] = set()
        work = [entry]
        while work:
            a = work.pop()
            while a not in insns:
                i = self.ins(a)
                if i is None:
                    self.traps[a] = "instruction illisible"
                    insns[a] = None
                    break
                insns[a] = i
                jumps, cs, falls = self.successors(i)
                calls.update(cs)
                for t in jumps:
                    if stop_at_entries and t in self.entries and t != entry:
                        continue
                    labels.add(t)
                    work.append(t)
                if not falls:
                    break
                a = i.address + i.size
        return insns, labels, calls

    def discover(self, extra: list[int]):
        seeds = {self.img.entry, *extra}
        while True:
            code_ptrs = {t for s, t in self.img.fixups.items() if self.in_code(t) and s not in self.table_sites}
            entries = seeds | code_ptrs
            done: set[int] = set()
            work = list(entries)
            while work:
                e = work.pop()
                if e in done:
                    continue
                done.add(e)
                _, _, calls = self.closure(e, stop_at_entries=False)
                for c in calls:
                    if c not in entries and self.in_code(c):
                        entries.add(c)
                        work.append(c)
            code_ptrs2 = {t for s, t in self.img.fixups.items() if self.in_code(t) and s not in self.table_sites}
            if code_ptrs2 == code_ptrs:
                self.entries = {e for e in entries if self.in_code(e)}
                break

    # ------------------------------------------------------------------ operands
    def reg(self, i, r: int) -> str:
        n = i.reg_name(r)
        if n in REG32:
            return f"R({REG32[n]})"
        if n in REG16:
            return f"W({REG16[n]})"
        if n in REG8L:
            return f"BL_({REG8L[n]})"
        if n in REG8H:
            return f"BH_({REG8H[n]})"
        if n in SEGS:
            return f"SEGR({SEGS[n]})"
        raise NotImplementedError(f"register {n}")

    def ea(self, i, op) -> str:
        m = op.mem
        parts = []
        if m.base:
            parts.append(self.reg(i, m.base))
        if m.index:
            idx = self.reg(i, m.index)
            parts.append(idx if m.scale == 1 else f"{idx}*{m.scale}u")
        if m.disp or not parts:
            parts.append(f"0x{m.disp & 0xFFFFFFFF:x}u")
        if m.segment in SEG_IDS:
            seg = SEG_IDS[m.segment]
        elif m.base in (X.X86_REG_ESP, X.X86_REG_EBP):
            seg = 2
        else:
            seg = 3
        base = [] if self.flat and seg in (2, 3) else [f"SB({seg})"]  # DS and SS are flat outside a few helpers
        return "(uint32_t)(" + "+".join(base + parts) + ")"

    def ea_noseg(self, i, op) -> str:
        """lea: the effective address alone, without the segment's base."""
        m = op.mem
        parts = []
        if m.base:
            parts.append(self.reg(i, m.base))
        if m.index:
            idx = self.reg(i, m.index)
            parts.append(idx if m.scale == 1 else f"{idx}*{m.scale}u")
        if m.disp or not parts:
            parts.append(f"0x{m.disp & 0xFFFFFFFF:x}u")
        return "(uint32_t)(" + "+".join(parts) + ")"

    def rd(self, i, op, sz: int | None = None) -> str:
        sz = sz or op.size * 8
        if op.type == X.X86_OP_REG:
            return self.reg(i, op.reg)
        if op.type == X.X86_OP_IMM:
            return f"0x{op.imm & ((1 << sz) - 1):x}u"
        return f"RD{sz}({self.ea(i, op)})"

    def wr(self, i, op, val: str) -> str:
        sz = op.size * 8
        if op.type == X.X86_OP_REG:
            r = self.reg(i, op.reg)
            if r.startswith("SEGR("):
                return f"set_seg({r[5:-1]}, (uint16_t)({val}));"
            return f"{r} = ({ {8: 'uint8_t', 16: 'uint16_t', 32: 'uint32_t'}[sz] })({val});"
        return f"WR{sz}({self.ea(i, op)}, {val});"

    # ------------------------------------------------------------------ translation
    def emit_fn(self, entry: int) -> list[str]:
        insns, labels, _ = self.closure(entry, stop_at_entries=True)
        self._insns = insns
        order = sorted(insns)
        self._fused = -1
        name = f"{self.prefix}_{entry - REBASE:08x}" + ("_orig" if entry in self.overrides else "")
        out = [f"void {name}(void) {{", "    int fz = 0; (void)fz;", "    POLL();", f"    goto L_{entry:08x};"]
        self.flat = not any(i is not None and self.loads_ds_ss(i) for i in insns.values()) and entry not in FAR_DATA_FNS
        # labels: jump targets, and blocks that do not follow the one before
        fall_targets = set()
        for k, a in enumerate(order):
            i = insns[a]
            if i is None:
                continue
            nxt = a + i.size
            _, _, falls = self.successors(i)
            if (falls or i.mnemonic in JCC or i.mnemonic.startswith("loop") or i.mnemonic == "jecxz") and (
                k + 1 >= len(order) or order[k + 1] != nxt
            ):
                fall_targets.add(nxt)
        labels |= fall_targets
        self.flag_liveness(insns, labels, entry)
        for k, a in enumerate(order):
            i = insns[a]
            if a in labels:
                out.append(f"L_{a:08x}:")
            if i is None:
                out.append(f"    TRAP(0x{a:x}u); return;")
                continue
            prev = insns.get(order[k - 1]) if k else None
            if prev is not None and prev.address + prev.size != a:
                prev = None
            try:
                self._labels = labels
                self._cur = a
                body = self.translate(i, entry, prev)
            except NotImplementedError as e:
                self.traps[a] = f"{i.mnemonic} {i.op_str} ({e})"
                body = [f"TRAP(0x{a:x}u); return; /* {i.mnemonic} {i.op_str} */"]
            out.append(f"    /* {a - REBASE:08x}  {i.mnemonic} {i.op_str} */")
            out.extend("    " + b for b in body)
            nxt = a + i.size
            if nxt in fall_targets and (k + 1 >= len(order) or order[k + 1] != nxt):
                _, _, falls = self.successors(i)
                if falls or i.mnemonic in JCC or i.mnemonic.startswith("loop") or i.mnemonic == "jecxz":
                    out.append(f"    {self.goto(nxt, entry)}")
        out.append("}")
        return out

    # ------------------------------------------------------------------ flag liveness
    # Two bits: 1 = CF, 2 = the others. An instruction only updates the flags if someone can read them.
    def flag_effect(self, i, fused: set[int]) -> tuple[int, int]:
        """(flags read, flags always overwritten)"""
        m, ops = i.mnemonic, i.operands
        if m in ("add", "sub", "cmp", "and", "or", "xor", "test", "neg", "mul", "imul"):
            return 0, 3
        if m in ("adc", "sbb"):
            return 1, 3
        if m in ("inc", "dec"):
            return 0, 2
        if m in ("shl", "sal", "shr", "sar") and (len(ops) == 1 or (ops[1].type == X.X86_OP_IMM and ops[1].imm & 31)):
            return 0, 3
        if m in ("shl", "sal", "shr", "sar", "rol", "ror", "shld", "shrd", "bsf", "bsr"):
            return 0, 0
        if m in ("rcl", "rcr"):
            return 1, 0
        if m in JCC or m in SETCC:
            if i.address in fused:
                return 0, 0
            c = JCC["j" + (m[1:] if m in JCC else m[3:])]
            return (1 if "CF" in c else 0) | (2 if any(f in c for f in ("ZF", "SF", "OF", "PF")) else 0), 0
        if m in (
            "mov",
            "movzx",
            "movsx",
            "lea",
            "xchg",
            "push",
            "pop",
            "pushal",
            "popal",
            "nop",
            "cdq",
            "cwde",
            "cbw",
            "cwd",
            "leave",
            "not",
            "cld",
            "std",
            "bswap",
            "jecxz",
            "loop",
            "les",
            "lds",
            "lfs",
            "lgs",
            "lss",
            "div",
            "idiv",
            "in",
            "out",
            "enter",
            "wait",
            "cli",
            "sti",
            "xlatb",
        ):
            return 0, 0
        if m == "jmp" and i.operands[0].type == X.X86_OP_IMM:
            return 0, 0
        if m[:4] in ("movs", "stos", "lods") or m in (
            "rep movsb",
            "rep movsw",
            "rep movsd",
            "rep stosb",
            "rep stosw",
            "rep stosd",
        ):
            return 0, 0
        if m.startswith("f") and m not in ("fcomi", "fcomip", "fucomi", "fucomip"):
            return 0, 0
        return 3, 0  # calls, returns, interrupts, anything else: may read them all

    def flag_liveness(self, insns, labels, entry: int):
        fused = set()
        for a, i in insns.items():
            if i is None or i.mnemonic not in ("cmp", "test"):
                continue
            nx = insns.get(a + i.size)
            if nx is not None and nx.address not in labels and (nx.mnemonic in JCC or nx.mnemonic in SETCC):
                cc = nx.mnemonic[1:] if nx.mnemonic in JCC else nx.mnemonic[3:]
                sz = i.operands[0].size * 8
                if fused_cmp(cc, sz) if i.mnemonic == "cmp" else fused_test(cc, sz):
                    fused.add(nx.address)
        succ, eff, pred = {}, {}, defaultdict(list)
        for a, i in insns.items():
            if i is None:
                succ[a], eff[a] = [], (3, 0)
                continue
            jumps, _, falls = self.successors(i)
            s = list(jumps) + ([a + i.size] if falls else [])
            succ[a], eff[a] = s, self.flag_effect(i, fused)
            for t in s:
                pred[t].append(a)

        # leaving the function (tail call, unknown target): everything is live
        def inside(t: int) -> bool:
            return t in insns and not (t in self.entries and t != entry)

        live_in, live_out = dict.fromkeys(insns, 0), dict.fromkeys(insns, 0)
        work = list(insns)
        while work:
            a = work.pop()
            out = 0
            for t in succ[a]:
                out |= live_in[t] if inside(t) else 3
            use, kill = eff[a]
            new = use | (out & ~kill)
            live_out[a] = out
            if new != live_in[a]:
                live_in[a] = new
                work.extend(p for p in pred[a] if p in insns)
        self.live = live_out

    def goto(self, t: int, entry: int) -> str:
        if t in self.entries and t != entry:
            return f"{{ {self.prefix}_{t - REBASE:08x}(); return; }}"
        if t <= self._cur:
            if self.is_wait_loop(t, self._cur):
                self.wait_loops.add(t)
                return f"{{ WAIT_LOOP(); goto L_{t:08x}; }}"
            return f"{{ POLL(); goto L_{t:08x}; }}"
        return f"goto L_{t:08x};"

    def is_wait_loop(self, t: int, end: int) -> bool:
        """A loop that only waits: from t to the jump back at end, at most 8 instructions that read memory (mov/movzx/movsx to
        a register, cmp, test) and jump; no write, call or calculation, and no address register changed in the loop
        (walking a list goes on by itself). Only an event from outside can end it, so the runtime sleeps until the next."""

        def fam(r: int) -> str:  # eax, ax, al, ah -> ax ; esi, si -> si
            n = self.md.reg_name(r).lower()
            if len(n) == 3 and n[0] == "e":
                n = n[1:]
            return n[0] + "x" if len(n) == 2 and n[0] in "abcd" and n[1] in "lhx" else n

        a, n, reads, written, addr_regs = t, 0, False, set(), set()
        while a <= end:
            i = self._insns.get(a)
            if i is None or n >= 8:
                return False
            m, ops = i.mnemonic, i.operands
            if m in ("mov", "movzx", "movsx"):
                if len(ops) != 2 or ops[0].type != X.X86_OP_REG or ops[0].reg == X.X86_REG_ESP:
                    return False
                written.add(fam(ops[0].reg))
            elif m in ("cmp", "test"):
                pass
            elif m in JCC or (m == "jmp" and a == end):
                if a != end and not (ops and ops[0].type == X.X86_OP_IMM):
                    return False
            else:
                return False
            for o in ops:
                if o.type == X.X86_OP_MEM:
                    reads = True
                    addr_regs |= {fam(r) for r in (o.mem.base, o.mem.index) if r}
            a += i.size
            n += 1
        return reads and a > end and not (written & addr_regs)

    def translate(self, i, entry: int, prev) -> list[str]:
        lines = self.translate_full(i, entry, prev)
        live = self.live.get(i.address, 3)
        if live == 3:
            return lines
        m = i.mnemonic
        if m in ("inc", "dec") and not live & 1:  # nobody needs the carry these preserve
            lines = [line.replace("uint32_t c = cCF();", "uint32_t c = 0;") for line in lines]
        if live == 0:
            if m in ("shl", "sal", "shr", "sar", "rol", "ror"):
                lines = [re.sub(r"\b(SHL|SHR|SAR|ROL|ROR)(8|16|32)\(", r"NF_\1\2(", line) for line in lines]
            elif m in SETS_FLAGS:
                lines = [
                    re.sub(r"\bLF(_MULFLAGS|_ZF)?\(.*\);", ";", line)
                    if "LF_MULFLAGS" not in line
                    else re.sub(r"LF_MULFLAGS\(.*?\);", "", line)
                    for line in lines
                ]
        return lines

    def translate_full(self, i, entry: int, prev) -> list[str]:
        m = i.mnemonic
        ops = i.operands
        nxt = i.address + i.size
        sz = ops[0].size * 8 if ops else 32
        mask = {8: "0xffu", 16: "0xffffu", 32: "0xffffffffu"}.get(sz, "0xffffffffu")

        # rep prefixes: capstone writes "rep movsd", "repne scasb"...
        if m.startswith("rep ") or m.startswith("repne ") or m.startswith("repe "):
            pre, base = m.split(" ", 1)
            return self.string_op(i, base, pre)
        if m in (
            "movsb",
            "movsw",
            "movsd",
            "stosb",
            "stosw",
            "stosd",
            "lodsb",
            "lodsw",
            "lodsd",
            "cmpsb",
            "cmpsw",
            "cmpsd",
            "scasb",
            "scasw",
            "scasd",
        ) and not (m == "movsd" and len(ops) == 2 and ops[0].type == X.X86_OP_REG):
            # capstone hides F2 before movs/stos/lods (Watcom writes "repne movsd"):
            # read the prefixes from the bytes; there F2 and F3 both mean rep
            pre = ""
            for byte in i.bytes:
                if byte in (0xF2, 0xF3):
                    pre = "repne" if byte == 0xF2 else "repe"
                elif byte not in (0x66, 0x67, 0x26, 0x2E, 0x36, 0x3E, 0x64, 0x65, 0xF0):
                    break
            if pre and m[:4] in ("movs", "stos", "lods"):
                pre = "rep"
            return self.string_op(i, m, pre)

        if m == "nop" or m == "wait" or m in ("cli", "sti", "fwait"):
            return [";"]
        if m == "mov":
            if ops[0].type == X.X86_OP_REG and self.reg(i, ops[0].reg).startswith("SEGR("):
                return [self.wr(i, ops[0], self.rd(i, ops[1]))]
            src = self.rd(i, ops[1], sz)
            if ops[1].type == X.X86_OP_REG and self.reg(i, ops[1].reg).startswith("SEGR("):
                src = self.reg(i, ops[1].reg)
            return [self.wr(i, ops[0], src)]
        if m in ("movsx", "movzx"):
            ssz = ops[1].size * 8
            st = {8: "int8_t", 16: "int16_t"}[ssz] if m == "movsx" else {8: "uint8_t", 16: "uint16_t"}[ssz]
            dst = {16: "int16_t", 32: "int32_t"}[sz] if m == "movsx" else "uint32_t"
            return [self.wr(i, ops[0], f"({dst})({st})({self.rd(i, ops[1])})")]
        if m == "lea":
            return [self.wr(i, ops[0], self.ea_noseg(i, ops[1]))]
        if m == "xchg":
            if ops[0].type == X.X86_OP_REG and ops[1].type == X.X86_OP_REG and ops[0].reg == ops[1].reg:
                return [";"]
            return [
                "{",
                f"  uint32_t t = {self.rd(i, ops[0])};",
                "  " + self.wr(i, ops[0], self.rd(i, ops[1])),
                "  " + self.wr(i, ops[1], "t"),
                "}",
            ]
        if m == "push":
            if ops[0].type == X.X86_OP_IMM:
                return [f"PUSH32(0x{ops[0].imm & 0xFFFFFFFF:x}u);"]
            if ops[0].type == X.X86_OP_REG and self.reg(i, ops[0].reg).startswith("SEGR("):
                return [f"PUSH32({self.reg(i, ops[0].reg)});"]
            if ops[0].size == 2:
                return [f"PUSH16({self.rd(i, ops[0])});"]
            return [f"PUSH32({self.rd(i, ops[0])});"]
        if m == "pop":
            if ops[0].type == X.X86_OP_REG and self.reg(i, ops[0].reg).startswith("SEGR("):
                return ["{ uint32_t t = POP32(); " + self.wr(i, ops[0], "t") + " }"]
            if ops[0].size == 2:
                return ["{ uint16_t t = POP16(); " + self.wr(i, ops[0], "t") + " }"]
            if ops[0].type == X.X86_OP_MEM:
                return ["{ uint32_t t = POP32(); " + self.wr(i, ops[0], "t") + " }"]
            return [self.wr(i, ops[0], "POP32()")]
        if m == "pushal":
            return ["PUSHAD();"]
        if m == "popal":
            return ["POPAD();"]
        if m in ("pushfd", "pushf"):
            return ["PUSH32(get_eflags());"]
        if m in ("popfd", "popf"):
            return ["set_eflags(POP32());"]
        if m == "lahf":
            return ["BH_(0) = (uint8_t)get_eflags();"]
        if m == "sahf":
            return ["set_eflags((get_eflags() & ~0xffu) | BH_(0));"]
        if m == "cld":
            return ["cpu.df = 0;"]
        if m == "std":
            return ["cpu.df = 1;"]
        if m == "clc":
            return ["set_eflags(get_eflags() & ~1u);"]
        if m == "stc":
            return ["set_eflags(get_eflags() | 1u);"]
        if m == "cmc":
            return ["set_eflags(get_eflags() ^ 1u);"]
        if m == "cwde":
            return ["R(0) = (uint32_t)(int32_t)(int16_t)W(0);"]
        if m == "cbw":
            return ["W(0) = (uint16_t)(int16_t)(int8_t)BL_(0);"]
        if m == "cwd":
            return ["W(2) = ((int16_t)W(0) < 0) ? 0xffffu : 0;"]
        if m == "cdq":
            return ["R(2) = ((int32_t)R(0) < 0) ? 0xffffffffu : 0;"]
        if m == "leave":
            return ["R(4) = R(5); R(5) = POP32();"]
        if m in ("les", "lds", "lfs", "lgs", "lss"):
            seg = {"les": 0, "lds": 3, "lfs": 4, "lgs": 5, "lss": 2}[m]
            a = self.ea(i, ops[1])
            return [
                "{",
                f"  uint32_t ea = {a};",
                "  " + self.wr(i, ops[0], "RD32(ea)"),
                f"  set_seg({seg}, RD16(ea + 4));",
                "}",
            ]
        if m == "lsl":
            return [self.wr(i, ops[0], "0xffffffffu") + " LF_ZF(1);"]
        if m == "lar":
            return [self.wr(i, ops[0], "0x00cff300u") + " LF_ZF(1);"]
        if m == "verr" or m == "verw":
            return ["LF_ZF(1);"]
        if m == "enter":
            if ops[1].imm != 0:
                raise NotImplementedError("nested enter")
            return [f"PUSH32(R(5)); R(5) = R(4); R(4) -= 0x{ops[0].imm:x}u;"]

        # ---------------------------------------------------------- arithmetic
        if m in ("add", "sub", "and", "or", "xor", "cmp", "test", "adc", "sbb"):
            a = self.rd(i, ops[0], sz)
            b = self.rd(i, ops[1], sz)
            if ops[1].type == X.X86_OP_IMM:
                b = f"0x{ops[1].imm & ((1 << sz) - 1):x}u"
            lines = ["{", f"  uint32_t a = {a}, b = {b};"]
            if m in ("add", "adc"):
                cin = " + c" if m == "adc" else ""
                if m == "adc":
                    lines.append("  uint32_t c = cCF();")
                lines.append(f"  uint32_t r = (a + b{cin}) & {mask};")
                lines.append(f"  LF({'LF_ADC' if m == 'adc' else 'LF_ADD'}, {sz}, a, b, r{', c' if m == 'adc' else ', 0'});")
            elif m in ("sub", "cmp", "sbb"):
                cin = " - c" if m == "sbb" else ""
                if m == "sbb":
                    lines.append("  uint32_t c = cCF();")
                lines.append(f"  uint32_t r = (a - b{cin}) & {mask};")
                lines.append(f"  LF({'LF_SBB' if m == 'sbb' else 'LF_SUB'}, {sz}, a, b, r{', c' if m == 'sbb' else ', 0'});")
            else:
                op = {"and": "&", "test": "&", "or": "|", "xor": "^"}[m]
                if m == "xor" and ops[0].type == X.X86_OP_REG and ops[1].type == X.X86_OP_REG and ops[0].reg == ops[1].reg:
                    lines = ["{", "  uint32_t r = 0;"]
                else:
                    lines.append(f"  uint32_t r = (a {op} b) & {mask};")
                lines.append(f"  LF(LF_LOGIC, {sz}, 0, 0, r, 0);")
            if m not in ("cmp", "test"):
                lines.append("  " + self.wr(i, ops[0], "r"))
            nx = self.ins(nxt)
            # fusion cmp/test + jcc/setcc
            if (
                m in ("cmp", "test")
                and nx is not None
                and (nx.mnemonic in JCC or nx.mnemonic in SETCC)
                and nxt not in self._labels
            ):
                cc = nx.mnemonic[1:] if nx.mnemonic in JCC else nx.mnemonic[3:]
                cexpr = fused_cmp(cc, sz) if m == "cmp" else fused_test(cc, sz)
                if cexpr:
                    lines.append(f"  fz = {cexpr};")
                    self._fused = nxt
            lines.append("}")
            return lines
        if m in ("inc", "dec", "neg", "not"):
            a = self.rd(i, ops[0])
            if m == "not":
                return [self.wr(i, ops[0], f"~{a}")]
            expr = {"inc": f"(a + 1) & {mask}", "dec": f"(a - 1) & {mask}", "neg": f"(0u - a) & {mask}"}[m]
            lf = {"inc": "LF_INC", "dec": "LF_DEC", "neg": "LF_NEG"}[m]
            cf = "cCF()" if m != "neg" else "0"
            return [
                "{",
                f"  uint32_t a = {a}; uint32_t c = {cf};",
                f"  uint32_t r = {expr};",
                f"  LF({lf}, {sz}, a, 0, r, c);",
                "  " + self.wr(i, ops[0], "r"),
                "}",
            ]
        if m in ("shl", "sal", "shr", "sar", "rol", "ror", "rcl", "rcr"):
            a = self.rd(i, ops[0])
            cnt = "1u" if len(ops) == 1 else self.rd(i, ops[1], 8)
            fn = {
                "shl": "SHL",
                "sal": "SHL",
                "shr": "SHR",
                "sar": "SAR",
                "rol": "ROL",
                "ror": "ROR",
                "rcl": "RCL",
                "rcr": "RCR",
            }[m]
            return [
                "{",
                f"  uint32_t n = ({cnt}) & 31u;",
                f"  uint32_t r = {fn}{sz}({a}, n);",
                "  " + self.wr(i, ops[0], "r"),
                "}",
            ]
        if m in ("shld", "shrd"):
            if sz != 32:
                raise NotImplementedError("shld/shrd 16")
            cnt = self.rd(i, ops[2], 8)
            return [
                "{",
                f"  uint32_t n = ({cnt}) & 31u;",
                f"  uint32_t r = {m.upper()}32({self.rd(i, ops[0])}, {self.rd(i, ops[1])}, n);",
                "  " + self.wr(i, ops[0], "r"),
                "}",
            ]
        if m in ("bsf", "bsr") and sz == 32:
            step = ("0u", "n++", "1u << n") if m == "bsf" else ("31u", "n--", "1u << n")
            return [
                "{",
                f"  uint32_t v = {self.rd(i, ops[1])};",
                f"  if (v) {{ uint32_t n = {step[0]}; while (!(v & ({step[2]}))) {step[1]}; {self.wr(i, ops[0], 'n')} }}",
                "  LF_ZF(v == 0);",
                "}",
            ]
        if m == "imul":
            if len(ops) == 1:
                if sz == 32:
                    return [
                        "{ int64_t p = (int64_t)(int32_t)R(0) * (int32_t)" + self.rd(i, ops[0]) + ";",
                        "  R(0) = (uint32_t)p; R(2) = (uint32_t)(p >> 32); LF_MULFLAGS(p != (int64_t)(int32_t)p); }",
                    ]
                if sz == 16:
                    return [
                        "{ int32_t p = (int32_t)(int16_t)W(0) * (int16_t)" + self.rd(i, ops[0]) + ";",
                        "  W(0) = (uint16_t)p; W(2) = (uint16_t)(p >> 16); LF_MULFLAGS(p != (int32_t)(int16_t)p); }",
                    ]
                return [
                    "{ int16_t p = (int16_t)(int8_t)BL_(0) * (int8_t)" + self.rd(i, ops[0]) + ";",
                    "  W(0) = (uint16_t)p; LF_MULFLAGS(p != (int16_t)(int8_t)p); }",
                ]
            src1 = self.rd(i, ops[1]) if len(ops) == 3 else self.rd(i, ops[0])
            src2 = f"0x{ops[2].imm & 0xFFFFFFFF:x}u" if len(ops) == 3 else self.rd(i, ops[1])
            st = {16: "int16_t", 32: "int32_t"}[sz]
            wide = {16: "int32_t", 32: "int64_t"}[sz]
            return [
                "{",
                f"  {wide} p = ({wide})({st})({src1}) * ({wide})({st})({src2});",
                "  " + self.wr(i, ops[0], "p"),
                f"  LF_MULFLAGS(p != ({wide})({st})p);",
                "}",
            ]
        if m == "mul":
            if sz == 32:
                return [
                    "{ uint64_t p = (uint64_t)R(0) * " + self.rd(i, ops[0]) + ";",
                    "  R(0) = (uint32_t)p; R(2) = (uint32_t)(p >> 32); LF_MULFLAGS(R(2) != 0); }",
                ]
            if sz == 16:
                return [
                    "{ uint32_t p = (uint32_t)W(0) * " + self.rd(i, ops[0]) + ";",
                    "  W(0) = (uint16_t)p; W(2) = (uint16_t)(p >> 16); LF_MULFLAGS(W(2) != 0); }",
                ]
            return ["{ uint16_t p = (uint16_t)BL_(0) * " + self.rd(i, ops[0]) + ";", "  W(0) = p; LF_MULFLAGS(BH_(0) != 0); }"]
        if m in ("div", "idiv"):
            return [f"{m.upper()}{sz}({self.rd(i, ops[0])}, 0x{i.address:x}u);"]
        if m in SETCC:
            return [self.wr(i, ops[0], self.cond(m[3:], i.address))]

        # ---------------------------------------------------------- control flow
        if m == "jmp":
            if ops[0].type == X.X86_OP_IMM:
                return [self.goto(ops[0].imm & 0xFFFFFFFF, entry)]
            if i.address in self.tables:
                op = ops[0]
                idx = self.reg(i, op.mem.index) if op.mem.index else f"({self.reg(i, op.mem.base)} >> 2)"
                tab = self.tables[i.address]
                lines = [f"switch ({idx}) {{"]
                for k, t in enumerate(tab):
                    lines.append(f"  case {k}: {self.goto(t, entry)}")
                lines.append(f"  default: JUMP_INDIRECT(RD32({self.ea(i, op)})); return;")
                lines.append("}")
                return lines
            if ops[0].type == X.X86_OP_MEM and i.modrm >> 3 & 7 == 5:  # jmp far [m16:32] (FF /5)
                return [f"JUMP_FAR({self.ea(i, ops[0])}); return;"]
            return [f"JUMP_INDIRECT({self.rd(i, ops[0])}); return;"]
        if m in JCC:
            return [f"if ({self.cond(m[1:], i.address)}) {self.goto(ops[0].imm & 0xFFFFFFFF, entry)}"]
        if m == "jecxz":
            return [f"if (R(1) == 0) {self.goto(ops[0].imm & 0xFFFFFFFF, entry)}"]
        if m == "loop":
            return [f"if (--R(1) != 0) {self.goto(ops[0].imm & 0xFFFFFFFF, entry)}"]
        if m in ("loope", "loopne"):
            c = "cZF()" if m == "loope" else "!cZF()"
            return [f"if (--R(1) != 0 && {c}) {self.goto(ops[0].imm & 0xFFFFFFFF, entry)}"]
        if m == "call":
            if ops[0].type == X.X86_OP_IMM:
                t = ops[0].imm & 0xFFFFFFFF
                if t == nxt:  # call $+5 : reads eip
                    return [f"PUSH32(0x{nxt:x}u);"]
                if t not in self.entries:  # data taken for code
                    return [f"TRAP(0x{i.address:x}u); return;"]
                return [f"PUSH32(0x{nxt:x}u); {self.prefix}_{t - REBASE:08x}(); CHKRET(0x{nxt:x}u);"]
            if ops[0].type == X.X86_OP_MEM and i.modrm >> 3 & 7 == 3:  # call far [m16:32] (FF /3)
                return [f"CALL_FAR({self.ea(i, ops[0])}, 0x{nxt:x}u);"]
            return [
                "{",
                f"  uint32_t t = {self.rd(i, ops[0])};",
                f"  PUSH32(0x{nxt:x}u); CALL_INDIRECT(t); CHKRET(0x{nxt:x}u);",
                "}",
            ]
        if m == "ret":
            n = ops[0].imm if ops else 0
            if i.address - REBASE in INT_THUNKS:  # Watcom int386(): push &(int n; ret) then ret
                return [f"INT_THUNK(0x{INT_THUNKS[i.address - REBASE] + REBASE:x}u); return;"]
            return [f"RET({n}u); return;"]
        if m == "retf" and not ops:  # interrupt handler chaining to the previous vector
            return ["RETF_CHAIN(); return;"]
        if m == "iretd":
            return ["R(4) += 12u; return;"]
        if m == "int":
            return [f"rt_int(0x{ops[0].imm & 0xFF:x}u);"]
        if m == "int3":
            return ["rt_int(3u);"]
        if m == "in":
            p = self.rd(i, ops[1], 16) if ops[1].type == X.X86_OP_REG else f"0x{ops[1].imm & 0xFFFF:x}u"
            return [self.wr(i, ops[0], f"rt_in({p}, {sz})")]
        if m == "out":
            p = self.rd(i, ops[0], 16) if ops[0].type == X.X86_OP_REG else f"0x{ops[0].imm & 0xFFFF:x}u"
            return [f"rt_out({p}, {self.rd(i, ops[1])}, {ops[1].size * 8});"]
        if m == "hlt":
            return [f"TRAP(0x{i.address:x}u); return;"]
        if m.startswith("f"):
            return self.fpu(i)
        raise NotImplementedError("instruction not handled")

    def cond(self, cc: str, addr: int) -> str:
        """The condition: from the cmp/test right before (fz), or else from the lazy flags."""
        if self._fused == addr:
            return "fz"
        return cond_lazy(JCC["j" + cc])

    def string_op(self, i, base: str, pre: str) -> list[str]:
        k = base[:4]
        sz = {"b": 8, "w": 16, "d": 32}[base[-1]]
        fn = {"movs": "MOVS", "stos": "STOS", "lods": "LODS", "cmps": "CMPS", "scas": "SCAS"}[k]
        if pre and k in ("cmps", "scas"):
            return [f"REP{'NE' if pre == 'repne' else 'E'}_{fn}{sz}();"]
        if pre:
            return [f"REP_{fn}{sz}();"]
        return [f"{fn}{sz}();"]

    def fpu(self, i) -> list[str]:
        m = i.mnemonic
        ops = i.operands
        args = []
        for op in ops:
            if op.type == X.X86_OP_REG:
                n = i.reg_name(op.reg)
                if n.startswith("st"):
                    args.append(f"ST_REG({n[3:-1] if '(' in n else '0'})")
                else:
                    args.append(f"REG_{n}")
            elif op.type == X.X86_OP_MEM:
                args.append(f"MEM{ {28: 16}.get(op.size, op.size * 8) }({self.ea(i, op)})")
            else:
                args.append(f"0x{op.imm:x}u")
        name = {"FDISI8087_NOP": "FNCLEX", "FENI8087_NOP": "FNCLEX"}.get(m.upper(), m.upper())
        if len(args) == 2 and m in ("fadd", "fsub", "fsubr", "fmul", "fdiv", "fdivr"):
            if args[0] == "ST_REG(0)":
                args = args[1:]  # st(0) op= src : form with one operand
            else:
                name += "2"  # st(i) op= st(0)
        elif len(args) == 2 and m in ("faddp", "fsubp", "fsubrp", "fmulp", "fdivp", "fdivrp"):
            args = args[:1]  # st(i) = st(i) op st(0) ; pop
        if name not in fpu_known():  # not there (often data taken for code)
            self.traps[i.address] = f"{m} {i.op_str}"
            return [f"TRAP(0x{i.address:x}u); return;"]
        return [f"FPU_{name}({', '.join(args)});"]

    # ------------------------------------------------------------------ output
    def run(self, outdir: str, mod: str = "sj", prefix: str = "F"):
        self.prefix = prefix
        ov = RUNTIME / f"game/overrides_{mod}.txt"
        if ov.exists():
            for line in ov.read_text(encoding="utf-8").splitlines():
                line = line.split("#")[0].strip()
                if line:
                    self.overrides.add(int(line, 16) + REBASE)
        self.discover(sorted(self.overrides))
        os.makedirs(outdir, exist_ok=True)
        fns = sorted(self.entries)
        bodies = {e: self.emit_fn(e) for e in fns}
        hdr = f"recomp_{mod}.h"
        with open_changed(os.path.join(outdir, hdr)) as f:
            f.write("/* Made by tools/recomp.py from the game: do not edit, do not distribute. */\n#pragma once\n")
            for e in fns:
                f.write(f"void {prefix}_{e - REBASE:08x}(void);\n")
                if e in self.overrides:
                    f.write(f"void {prefix}_{e - REBASE:08x}_orig(void);\n")
            f.write(f"#define {mod.upper()}_ENTRY {prefix}_{self.img.entry - REBASE:08x}\n")
            f.write(f"#define {mod.upper()}_STACK 0x{self.img.stack:x}u\n")
            f.write(f"extern const FnEntry {mod}_fn_table[];\nextern const unsigned {mod}_fn_count;\n")
        for n in range(0, len(fns), FNS_PER_FILE):
            with open_changed(os.path.join(outdir, f"{mod}_{n // FNS_PER_FILE:03d}.c")) as f:
                f.write(f'#include "cpu.h"\n#include "{hdr}"\n\n')
                for e in fns[n : n + FNS_PER_FILE]:
                    f.write("\n".join(bodies[e]) + "\n\n")
        with open_changed(os.path.join(outdir, f"{mod}_fntable.c")) as f:
            f.write(f'#include "cpu.h"\n#include "{hdr}"\n\nconst FnEntry {mod}_fn_table[] = {{\n')
            for e in fns:
                f.write(f"    {{0x{e:x}u, {prefix}_{e - REBASE:08x}}},\n")
            f.write(f"}};\nconst unsigned {mod}_fn_count = {len(fns)};\n")
        report = [
            f"functions: {len(fns)}",
            f"jump tables: {len(self.tables)}",
            f"unresolved indirect jumps: {len(self.unresolved)}",
            f"waiting loops: {len(self.wait_loops)}",
            f"untranslated instructions: {len(self.traps)}",
        ]
        print("\n".join(report))
        report += [f"  {a:#x} {s}" for a, s in sorted(self.unresolved.items())] + [
            f"  {a:#x} waiting loop" for a in sorted(self.wait_loops)
        ]
        report += [f"  {a:#x} {s}" for a, s in sorted(self.traps.items())]
        with open(os.path.join(outdir, "report.txt"), "w", encoding="utf-8") as f:
            f.write("\n".join(report) + "\n")


def translate(program: Path, out: Path, module: str) -> None:
    Recompiler(str(program)).run(str(out), module)


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    translate(Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3])
