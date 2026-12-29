/* The emulated x86 processor, as used by the translated code (build/gen/*.c).
 *
 * Memory: one array M, indexed by the game's linear addresses (DOS/4GW's flat model).
 * Flags: lazy. An instruction that changes them notes operation, size, a, b and result; CF, ZF and the others
 * are only worked out when somebody reads them. */
#pragma once
#include <stdint.h>
#include <string.h>

typedef union {
    uint32_t d;
    uint16_t w;

    struct {
        uint8_t l, h;
    } b;
} Reg;

enum { LF_ADD, LF_ADC, LF_SUB, LF_SBB, LF_LOGIC, LF_INC, LF_DEC, LF_NEG, LF_FIXED };

enum { S_ES, S_CS, S_SS, S_DS, S_FS, S_GS };

typedef struct {
    Reg r[8]; /* eax ecx edx ebx esp ebp esi edi */
    uint32_t lf_op, lf_sz, lf_a, lf_b, lf_r, lf_c, lf_flags;
    uint32_t df;
    uint16_t seg[6];
    uint32_t sb[6]; /* segment bases (0 in the flat model) */
} Cpu;

typedef void (*RecompFn)(void);

typedef struct {
    uint32_t addr;
    RecompFn fn;
} FnEntry;

extern Cpu cpu;
extern const FnEntry *cur_fn_table; /* the program's functions */
extern unsigned cur_fn_count;

#define MEM_SIZE (64u << 20)
extern uint8_t M[MEM_SIZE + 16];
#define MEM_MASK (MEM_SIZE - 1u)

#define R(n)    cpu.r[n].d
#define W(n)    cpu.r[n].w
#define BL_(n)  cpu.r[n].b.l
#define BH_(n)  cpu.r[n].b.h
#define SEGR(n) cpu.seg[n]
#define SB(n)   cpu.sb[n]

/* ------------------------------------------------------------------ memory */
static inline uint8_t RD8(uint32_t a) { return M[a & MEM_MASK]; }

static inline uint16_t RD16(uint32_t a) {
    uint16_t v;
    memcpy(&v, M + (a & MEM_MASK), 2);
    return v;
}

static inline uint32_t RD32(uint32_t a) {
    uint32_t v;
    memcpy(&v, M + (a & MEM_MASK), 4);
    return v;
}

/* pages written to: bit 0 since the last snapshot (snap.c), bit 1 since the last wide picture (wide.c) */
extern uint8_t touched[(MEM_SIZE >> 12) + 1];

static inline void touch(uint32_t a, uint32_t n) {
    uint32_t p = (a & MEM_MASK) >> 12, e = n ? ((a & MEM_MASK) + n - 1) >> 12 : p;
    for (; p <= e && p <= MEM_SIZE >> 12; p++) touched[p] = 3;
}

#define TOUCH(a, n) (touched[((a) & MEM_MASK) >> 12] = 3, touched[(((a) & MEM_MASK) + (n) - 1) >> 12] = 3)

static inline void WR8(uint32_t a, uint32_t v) {
    touched[(a & MEM_MASK) >> 12] = 3;
    M[a & MEM_MASK] = (uint8_t)v;
}

static inline void WR16(uint32_t a, uint32_t v) {
    uint16_t x = (uint16_t)v;
    TOUCH(a, 2);
    memcpy(M + (a & MEM_MASK), &x, 2);
}

static inline void WR32(uint32_t a, uint32_t v) {
    TOUCH(a, 4);
    memcpy(M + (a & MEM_MASK), &v, 4);
}

static inline void PUSH32(uint32_t v) {
    R(4) -= 4;
    WR32(SB(S_SS) + R(4), v);
}

static inline uint32_t POP32(void) {
    uint32_t v = RD32(SB(S_SS) + R(4));
    R(4) += 4;
    return v;
}

static inline void PUSH16(uint32_t v) {
    R(4) -= 2;
    WR16(SB(S_SS) + R(4), v);
}

static inline uint16_t POP16(void) {
    uint16_t v = RD16(SB(S_SS) + R(4));
    R(4) += 2;
    return v;
}

void PUSHAD(void);
void POPAD(void);

/* ------------------------------------------------------------------ flags */
#define LF(op, sz, a, b, r, c) \
    (cpu.lf_op = (op), cpu.lf_sz = (sz), cpu.lf_a = (a), cpu.lf_b = (b), cpu.lf_r = (r), cpu.lf_c = (c))

static inline uint32_t lf_sign(void) { return 1u << (cpu.lf_sz - 1); }

static inline int cCF(void) {
    switch (cpu.lf_op) {
    case LF_ADD: return cpu.lf_r < cpu.lf_a;
    case LF_ADC: return cpu.lf_c ? cpu.lf_r <= cpu.lf_a : cpu.lf_r < cpu.lf_a;
    case LF_SUB: return cpu.lf_a < cpu.lf_b;
    case LF_SBB: return cpu.lf_c ? cpu.lf_a <= cpu.lf_b : cpu.lf_a < cpu.lf_b;
    case LF_LOGIC: return 0;
    case LF_INC:
    case LF_DEC: return (int)cpu.lf_c;
    case LF_NEG: return cpu.lf_a != 0;
    default: return (int)(cpu.lf_flags & 1u);
    }
}

static inline int cZF(void) { return cpu.lf_op == LF_FIXED ? (int)((cpu.lf_flags >> 6) & 1u) : cpu.lf_r == 0; }

static inline int cSF(void) {
    return cpu.lf_op == LF_FIXED ? (int)((cpu.lf_flags >> 7) & 1u) : (cpu.lf_r & lf_sign()) != 0;
}

static inline int cOF(void) {
    uint32_t s = lf_sign();
    switch (cpu.lf_op) {
    case LF_ADD:
    case LF_ADC: return ((cpu.lf_a ^ cpu.lf_r) & (cpu.lf_b ^ cpu.lf_r) & s) != 0;
    case LF_SUB:
    case LF_SBB: return ((cpu.lf_a ^ cpu.lf_b) & (cpu.lf_a ^ cpu.lf_r) & s) != 0;
    case LF_INC: return cpu.lf_r == s;
    case LF_DEC: return cpu.lf_a == s;
    case LF_NEG: return cpu.lf_a == s;
    case LF_LOGIC: return 0;
    default: return (int)((cpu.lf_flags >> 11) & 1u);
    }
}

static inline int cPF(void) {
    uint32_t v;
    if (cpu.lf_op == LF_FIXED) return (int)((cpu.lf_flags >> 2) & 1u);
    v = cpu.lf_r & 0xffu;
    v ^= v >> 4;
    v ^= v >> 2;
    v ^= v >> 1;
    return !(v & 1u);
}

static inline int cAF(void) {
    switch (cpu.lf_op) {
    case LF_ADD:
    case LF_ADC:
    case LF_SUB:
    case LF_SBB: return ((cpu.lf_a ^ cpu.lf_b ^ cpu.lf_r) & 0x10u) != 0;
    case LF_INC: return (cpu.lf_r & 0xfu) == 0;
    case LF_DEC: return (cpu.lf_r & 0xfu) == 0xfu;
    case LF_NEG: return (cpu.lf_a & 0xfu) != 0;
    case LF_LOGIC: return 0;
    default: return (int)((cpu.lf_flags >> 4) & 1u);
    }
}

uint32_t get_eflags(void);
void set_eflags(uint32_t v);
void LF_MULFLAGS(int cf_of);
void LF_ZF(int z);

/* ------------------------------------------------------------------ shifts */
uint32_t SHL8(uint32_t a, uint32_t n);
uint32_t SHL16(uint32_t a, uint32_t n);
uint32_t SHL32(uint32_t a, uint32_t n);
uint32_t SHR8(uint32_t a, uint32_t n);
uint32_t SHR16(uint32_t a, uint32_t n);
uint32_t SHR32(uint32_t a, uint32_t n);
uint32_t SAR8(uint32_t a, uint32_t n);
uint32_t SAR16(uint32_t a, uint32_t n);
uint32_t SAR32(uint32_t a, uint32_t n);
uint32_t ROL8(uint32_t a, uint32_t n);
uint32_t ROL16(uint32_t a, uint32_t n);
uint32_t ROL32(uint32_t a, uint32_t n);
uint32_t ROR8(uint32_t a, uint32_t n);
uint32_t ROR16(uint32_t a, uint32_t n);
uint32_t ROR32(uint32_t a, uint32_t n);
uint32_t RCL8(uint32_t a, uint32_t n);
uint32_t RCL16(uint32_t a, uint32_t n);
uint32_t RCL32(uint32_t a, uint32_t n);
uint32_t RCR8(uint32_t a, uint32_t n);
uint32_t RCR16(uint32_t a, uint32_t n);
uint32_t RCR32(uint32_t a, uint32_t n);

/* same results without flags, for when nobody reads them */
#define NF_SHIFTS(sz, S, U)                                                                        \
    static inline uint32_t NF_SHL##sz(uint32_t a, uint32_t n) { return (U)(n < 32 ? a << n : 0); } \
    static inline uint32_t NF_SHR##sz(uint32_t a, uint32_t n) { return (U)a >> n; }                \
    static inline uint32_t NF_SAR##sz(uint32_t a, uint32_t n) { return (U)((int32_t)(S)a >> n); }  \
    static inline uint32_t NF_ROL##sz(uint32_t a, uint32_t n) {                                    \
        n %= sz;                                                                                   \
        return n ? (U)((U)a << n | (U)a >> (sz - n)) : (U)a;                                       \
    }                                                                                              \
    static inline uint32_t NF_ROR##sz(uint32_t a, uint32_t n) {                                    \
        n %= sz;                                                                                   \
        return n ? (U)((U)a >> n | (U)a << (sz - n)) : (U)a;                                       \
    }
NF_SHIFTS(8, int8_t, uint8_t)
NF_SHIFTS(16, int16_t, uint16_t) NF_SHIFTS(32, int32_t, uint32_t) uint32_t SHLD32(uint32_t a, uint32_t b, uint32_t n);
uint32_t SHRD32(uint32_t a, uint32_t b, uint32_t n);

/* ------------------------------------------------------------------ divisions */
void DIV8(uint32_t v, uint32_t at);
void DIV16(uint32_t v, uint32_t at);
void DIV32(uint32_t v, uint32_t at);
void IDIV8(uint32_t v, uint32_t at);
void IDIV16(uint32_t v, uint32_t at);
void IDIV32(uint32_t v, uint32_t at);

/* ------------------------------------------------------------------ strings */
#define STR_DECL(op)         \
    void op##8(void);        \
    void op##16(void);       \
    void op##32(void);       \
    void REP_##op##8(void);  \
    void REP_##op##16(void); \
    void REP_##op##32(void);
STR_DECL(MOVS) STR_DECL(STOS) STR_DECL(LODS) void CMPS8(void);
void CMPS16(void);
void CMPS32(void);
void SCAS8(void);
void SCAS16(void);
void SCAS32(void);
void REPE_CMPS8(void);
void REPE_CMPS16(void);
void REPE_CMPS32(void);
void REPNE_CMPS8(void);
void REPNE_CMPS16(void);
void REPNE_CMPS32(void);
void REPE_SCAS8(void);
void REPE_SCAS16(void);
void REPE_SCAS32(void);
void REPNE_SCAS8(void);
void REPNE_SCAS16(void);
void REPNE_SCAS32(void);

/* ------------------------------------------------------------------ segments, control flow */
void set_seg(int s, uint16_t sel);
void rt_call(uint32_t addr);
#define CALL_INDIRECT(t) rt_call(t)
#define JUMP_INDIRECT(t) rt_call(t)
/* Every translated call checks that the callee really returned to it: catches ret-as-jump, longjmp and stack
 * switches, which a one-C-call-per-x86-call translation cannot follow by itself. */
extern uint32_t last_ret;
void ret_mismatch(uint32_t expected);
#define RET(n) (last_ret = RD32(SB(S_SS) + R(4)), R(4) += 4u + (n))
#define CHKRET(a)                             \
    do {                                      \
        if (last_ret != (a)) ret_mismatch(a); \
    } while (0)
#define INT_THUNK(tab)            \
    do {                          \
        uint32_t t = POP32();     \
        rt_int((t - (tab)) / 3u); \
        RET(0);                   \
    } while (0)
void JUMP_FAR(uint32_t ea);               /* jmp far [m16:32] : on to a previous handler */
void CALL_FAR(uint32_t ea, uint32_t ret); /* call far [m16:32] */
void RETF_CHAIN(void);                    /* push old vector ; retf : continue in it, still inside the interrupt */
void TRAP(uint32_t addr);

extern uint32_t poll_counter;
void rt_poll(void);
/* a loop of the game that only waits (found by tools/recomp.py): sleep until the next event */
void rt_wait_loop(void);
void rt_wait_for_tick(void);

#define WAIT_LOOP() rt_wait_loop()
#define POLL_EVERY  256u
#define POLL()                                       \
    do {                                             \
        if (++poll_counter >= POLL_EVERY) rt_poll(); \
    } while (0)

/* ------------------------------------------------------------------ DOS, BIOS, ports */
void rt_int(uint32_t n);
uint32_t rt_in(uint32_t port, int size);
void rt_out(uint32_t port, uint32_t v, int size);

/* ------------------------------------------------------------------ FPU */
typedef struct {
    int k;
    uint32_t a;
} FpuOp; /* k: 16/32/64/80 memory, 100+i st(i), 200 ax */

#define MEM16(a)  ((FpuOp){16, (a)})
#define MEM32(a)  ((FpuOp){32, (a)})
#define MEM64(a)  ((FpuOp){64, (a)})
#define MEM80(a)  ((FpuOp){80, (a)})
#define ST_REG(i) ((FpuOp){100 + (i), 0})
#define REG_ax    ((FpuOp){200, 0})
void FPU_FLD(FpuOp o);
void FPU_FILD(FpuOp o);
void FPU_FST(FpuOp o);
void FPU_FSTP(FpuOp o);
void FPU_FIST(FpuOp o);
void FPU_FISTP(FpuOp o);
void FPU_FLDZ(void);
void FPU_FLD1(void);
void FPU_FLDLG2(void);
void FPU_FADD(FpuOp o);
void FPU_FSUB(FpuOp o);
void FPU_FSUBR(FpuOp o);
void FPU_FMUL(FpuOp o);
void FPU_FDIV(FpuOp o);
void FPU_FDIVR(FpuOp o);
void FPU_FIADD(FpuOp o);
void FPU_FISUB(FpuOp o);
void FPU_FIMUL(FpuOp o);
void FPU_FIDIV(FpuOp o);
void FPU_FDIVP(FpuOp o);
void FPU_FMULP(FpuOp o);
void FPU_FADDP(FpuOp o);
void FPU_FSUBP(FpuOp o);
void FPU_FCOMP(FpuOp o);
void FPU_FCOM(FpuOp o);
void FPU_FCOMPP(void);
void FPU_FCHS(void);
void FPU_FABS(void);
void FPU_FRNDINT(void);
void FPU_FYL2X(void);
void FPU_FXCH(FpuOp a, FpuOp b);
void FPU_FNSTSW(FpuOp o);
void FPU_FNSTCW(FpuOp o);
void FPU_FLDCW(FpuOp o);
void FPU_FTST(void);
void FPU_FSQRT(void);
void FPU_FSIN(void);
void FPU_FCOS(void);
void FPU_FPREM(void);
void FPU_FPATAN(void);
void FPU_FLDLN2(void);
void FPU_FLDPI(void);
void FPU_FNCLEX(void);
void FPU_FINCSTP(void);
void FPU_FDECSTP(void);
void FPU_FNSTENV(FpuOp o);
void FPU_FLDENV(FpuOp o);
void FPU_FNINIT(void);
void FPU_FNSAVE(FpuOp o);
void FPU_FRSTOR(FpuOp o);
/* forms with two operands st(i), st(j) */
void FPU_FADD2(FpuOp a, FpuOp b);
void FPU_FSUB2(FpuOp a, FpuOp b);
void FPU_FSUBR2(FpuOp a, FpuOp b);
void FPU_FMUL2(FpuOp a, FpuOp b);
void FPU_FDIV2(FpuOp a, FpuOp b);
void FPU_FDIVR2(FpuOp a, FpuOp b);
void FPU_FSUBRP(FpuOp o);
void FPU_FDIVRP(FpuOp o);
