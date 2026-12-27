/* DPMI (int 31h): selectors, memory, interrupt vectors, calls into real mode. */
#include <stdio.h>
#include <string.h>
#include "dos.h"
#include "rt.h"
#include "snap.h"

/* ------------------------------------------------------------------ selectors */
#define NSEL 1024
static uint32_t sel_tab_base[NSEL];
static uint8_t sel_used[NSEL];

uint32_t sel_base(uint16_t sel) {
    unsigned i = sel >> 3;
    return i < NSEL ? sel_tab_base[i] : 0;
}

uint16_t sel_alloc(uint32_t base, uint32_t limit) {
    unsigned i;
    (void)limit;
    for (i = 0x40; i < NSEL; i++)
        if (!sel_used[i]) {
            sel_used[i] = 1;
            sel_tab_base[i] = base;
            return (uint16_t)(i << 3 | 7);
        }
    rt_fatal("out of selectors");
    return 0;
}

void sel_fixed(uint16_t sel, uint32_t base) {
    sel_used[sel >> 3] = 1;
    sel_tab_base[sel >> 3] = base;
}

void set_seg(int s, uint16_t sel) {
    cpu.seg[s] = sel;
    cpu.sb[s] = sel_base(sel);
}

/* ------------------------------------------------------------------ memory */
uint32_t pm_vec_off[256];
uint16_t pm_vec_sel[256];
static uint32_t rm_vec[256];
static uint32_t low_top = LOWMEM_BASE;

/* blocks in use, by address; what is between them is free (first fit) */
#define NBLOCK 1024

static struct {
    uint32_t at, size;
} block[NBLOCK];

static int nblock;

static uint32_t heap_alloc(uint32_t size) {
    uint32_t a = HEAP_BASE;
    int i, k;
    size = size ? (size + 0xfffu) & ~0xfffu : 0x1000u;
    if (nblock == NBLOCK) return 0;
    for (i = 0; i < nblock; i++) {
        if (block[i].at - a >= size) break;
        a = block[i].at + block[i].size;
    }
    if (size > TASK_STACKS || a + size > TASK_STACKS) return 0;
    for (k = nblock++; k > i; k--) block[k] = block[k - 1];
    block[i].at = a;
    block[i].size = size;
    memset(M + a, 0, size);
    touch(a, size);
    if (rt_cfg.verbose) fprintf(stderr, "[mem] +%x at %x, %d blocks\n", size, a, nblock);
    return a;
}

static int heap_find(uint32_t a) {
    int i;
    for (i = 0; i < nblock; i++)
        if (block[i].at == a) return i;
    return -1;
}

static int heap_free(uint32_t a) {
    int i = heap_find(a);
    if (i < 0) return 0;
    for (nblock--; i < nblock; i++) block[i] = block[i + 1];
    if (rt_cfg.verbose) fprintf(stderr, "[mem] free %x, %d blocks\n", a, nblock);
    return 1;
}

static uint32_t heap_room(void) {
    uint32_t a = HEAP_BASE, best = 0;
    int i;
    for (i = 0; i <= nblock; i++) {
        uint32_t e = i < nblock ? block[i].at : TASK_STACKS;
        if (e - a > best) best = e - a;
        if (i < nblock) a = e + block[i].size;
    }
    return best;
}

static void real_mode_int(uint8_t n, uint32_t rs);

void dpmi_int31(void) {
    uint16_t ax = W(0);
    set_cf(0);
    switch (ax) {
    case 0x0000: {
        unsigned i;
        uint16_t first = 0;
        for (i = 0; i < W(1); i++) {
            uint16_t s = sel_alloc(0, 0xffffffffu);
            if (!i) first = s;
        }
        W(0) = first;
        return;
    }
    case 0x0001: return;
    case 0x0002: W(0) = sel_alloc((uint32_t)W(3) << 4, 0xffff); return;
    case 0x0003: W(0) = 8; return;
    case 0x0006: {
        uint32_t b = sel_base(W(3));
        W(1) = (uint16_t)(b >> 16);
        W(2) = (uint16_t)b;
        return;
    }
    case 0x0007:
        sel_tab_base[(W(3) >> 3) % NSEL] = ((uint32_t)W(1) << 16) | W(2);
        {
            int s;
            for (s = 0; s < 6; s++)
                if (cpu.seg[s] == W(3)) cpu.sb[s] = sel_base(W(3));
        }
        return;
    case 0x0008:
    case 0x0009:
    case 0x000c: return;
    case 0x000a: W(0) = sel_alloc(sel_base(W(3)), 0xffffffffu); return;
    case 0x000b: {
        uint32_t a = LIN(S_ES, R(7)), i;
        for (i = 0; i < 8; i++) WR8(a + i, 0);
        WR16(a, 0xffff);
        WR16(a + 2, (uint16_t)sel_base(W(3)));
        WR8(a + 4, (uint8_t)(sel_base(W(3)) >> 16));
        WR8(a + 5, 0xf2);
        WR8(a + 6, 0xcf);
        WR8(a + 7, (uint8_t)(sel_base(W(3)) >> 24));
        return;
    }
    case 0x0100: {
        uint32_t size = (uint32_t)W(3) << 4, a = (low_top + 15u) & ~15u;
        if (a + size > LOWMEM_END) {
            W(0) = 8;
            W(3) = (uint16_t)((LOWMEM_END - a) >> 4);
            set_cf(1);
            return;
        }
        low_top = a + size;
        W(0) = (uint16_t)(a >> 4);
        W(2) = sel_alloc(a, size);
        return;
    }
    case 0x0101:
    case 0x0102: return;
    case 0x0200:
        W(1) = (uint16_t)(rm_vec[BL_(3)] >> 16);
        W(2) = (uint16_t)rm_vec[BL_(3)];
        return;
    case 0x0201: rm_vec[BL_(3)] = ((uint32_t)W(1) << 16) | W(2); return;
    case 0x0202:
    case 0x0203: return;
    case 0x0204:
        W(1) = pm_vec_sel[BL_(3)] ? pm_vec_sel[BL_(3)] : SEL_CODE;
        R(2) = pm_vec_off[BL_(3)];
        return;
    case 0x0205:
        pm_vec_sel[BL_(3)] = W(1);
        pm_vec_off[BL_(3)] = R(2);
        if (rt_cfg.verbose) fprintf(stderr, "[dpmi] vector %02x -> %04x:%08x\n", BL_(3), W(1), R(2));
        return;
    case 0x0300: real_mode_int(BL_(3), LIN(S_ES, R(7))); return;
    case 0x0301:
    case 0x0302:
        fprintf(stderr, "[dpmi] real mode call %04x not handled\n", ax);
        set_cf(1);
        return;
    case 0x0303:
        W(1) = 0xf000;
        W(2) = 0x0100;
        return;
    case 0x0304: return;
    case 0x0400:
        W(0) = 0x005a;
        W(3) = 0x0005;
        BL_(1) = 4;
        BH_(2) = 0x08;
        BL_(2) = 0x70;
        return;
    case 0x0500: {
        uint32_t a = LIN(S_ES, R(7)), i, fr = heap_room();
        for (i = 0; i < 48; i += 4) WR32(a + i, 0xffffffffu);
        WR32(a, fr);
        WR32(a + 4, fr >> 12);
        WR32(a + 8, fr >> 12);
        WR32(a + 0x14, fr >> 12);
        WR32(a + 0x18, MEM_SIZE >> 12);
        WR32(a + 0x1c, fr >> 12);
        return;
    }
    case 0x0501: {
        uint32_t size = ((uint32_t)W(3) << 16) | W(1), a = heap_alloc(size);
        if (!a) {
            set_cf(1);
            W(0) = 0x8013;
            return;
        }
        W(3) = (uint16_t)(a >> 16);
        W(1) = (uint16_t)a;
        W(6) = (uint16_t)(a >> 16);
        W(7) = (uint16_t)a;
        return;
    }
    case 0x0502:
        if (!heap_free((uint32_t)W(6) << 16 | W(7))) {
            set_cf(1);
            W(0) = 0x8023;
        }
        return;
    case 0x0503: {
        uint32_t size = ((uint32_t)W(3) << 16) | W(1), old = ((uint32_t)W(6) << 16) | W(7);
        int b = heap_find(old);
        uint32_t had = b < 0 ? 0 : block[b].size, a;
        if (b < 0) {
            set_cf(1);
            W(0) = 0x8023;
            return;
        }
        if (size <= had) return;
        if (!(a = heap_alloc(size))) {
            set_cf(1);
            W(0) = 0x8013;
            return;
        }
        memcpy(M + a, M + old, had);
        heap_free(old);
        W(3) = (uint16_t)(a >> 16);
        W(1) = (uint16_t)a;
        W(6) = (uint16_t)(a >> 16);
        W(7) = (uint16_t)a;
        return;
    }
    case 0x0600:
    case 0x0601:
    case 0x0602:
    case 0x0603:
    case 0x0702:
    case 0x0703: return;
    case 0x0604:
        W(3) = 0;
        W(1) = 0x1000;
        return;
    case 0x0800: return; /* physical address = linear */
    case 0x0801: return;
    case 0x0900:
    case 0x0901:
    case 0x0902: BL_(0) = 1; return;
    default:
        fprintf(stderr, "[dpmi] int 31h AX=%04Xh not handled\n", ax);
        set_cf(1);
        return;
    }
}

/* DPMI 0300h: the real mode call structure */
static void real_mode_int(uint8_t n, uint32_t rs) {
    Cpu saved = cpu;
    uint32_t es_base;
    R(7) = RD32(rs);
    R(6) = RD32(rs + 4);
    R(5) = RD32(rs + 8);
    R(3) = RD32(rs + 0x10);
    R(2) = RD32(rs + 0x14);
    R(1) = RD32(rs + 0x18);
    R(0) = RD32(rs + 0x1c);
    es_base = (uint32_t)RD16(rs + 0x22) << 4;
    cpu.sb[S_ES] = es_base;
    cpu.sb[S_DS] = (uint32_t)RD16(rs + 0x24) << 4;
    set_eflags(0x202);
    rt_int(n);
    WR32(rs, R(7));
    WR32(rs + 4, R(6));
    WR32(rs + 8, R(5));
    WR32(rs + 0x10, R(3));
    WR32(rs + 0x14, R(2));
    WR32(rs + 0x18, R(1));
    WR32(rs + 0x1c, R(0));
    WR16(rs + 0x20, (uint16_t)get_eflags());
    cpu = saved;
    set_cf(0);
}

/* ------------------------------------------------------------------ */
uint32_t dos_heap_top(void) { return nblock ? block[nblock - 1].at + block[nblock - 1].size : HEAP_BASE; }

void dpmi_reset(void) {
    memset(sel_tab_base, 0, sizeof sel_tab_base);
    memset(sel_used, 0, sizeof sel_used);
    memset(pm_vec_off, 0, sizeof pm_vec_off);
    memset(pm_vec_sel, 0, sizeof pm_vec_sel);
    memset(rm_vec, 0, sizeof rm_vec);
    nblock = 0;
    low_top = LOWMEM_BASE;
}

void dpmi_init(void) {
    snap_region(&sel_tab_base, sizeof sel_tab_base);
    snap_region(&sel_used, sizeof sel_used);
    snap_region(&pm_vec_off, sizeof pm_vec_off);
    snap_region(&pm_vec_sel, sizeof pm_vec_sel);
    snap_region(&rm_vec, sizeof rm_vec);
    snap_region(&block, sizeof block);
    snap_region(&nblock, sizeof nblock);
    snap_region(&low_top, sizeof low_top);
}
