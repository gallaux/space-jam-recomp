/* The emulated memory is 64 MB, of which a match uses some 11 and changes 100 KB a frame. `shadow` is a copy
 * as of the newest snapshot; each snapshot keeps the pages that changed since the one before, as they were in
 * that one. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "coro.h"
#include "cpu.h"
#include "rt.h"
#include "snap.h"
#define PAGE 4096u
#define NREG 128

static struct {
    uint8_t *p;
    size_t n;
} reg[NREG];

static int nreg;
static size_t reg_bytes;

void snap_region(void *p, size_t n) {
    if (nreg == NREG) rt_fatal("too many regions");
    reg[nreg].p = p;
    reg[nreg++].n = n;
    reg_bytes += n;
}

static uint8_t *shadow;

static struct {
    uint64_t frame;
    int used;
    uint8_t *regs;
    uint8_t *stacks;
    size_t stack_max;
    uint32_t *page;
    uint8_t *old;
    int n, max;
} snap[SNAPS];

static int newest = -1;

void *snap_regions(void) {
    static uint8_t *b;
    int i;
    uint8_t *o;
    if (!b && !(b = malloc(reg_bytes))) rt_fatal("not enough memory");
    for (o = b, i = 0; i < nreg; i++) {
        memcpy(o, reg[i].p, reg[i].n);
        o += reg[i].n;
    }
    return b;
}

int snap_regions_back(const void *was) {
    int i, n = 0;
    const uint8_t *o = was;
    for (i = 0; i < nreg; i++) {
        if (memcmp(reg[i].p, o, reg[i].n)) {
            memcpy(reg[i].p, o, reg[i].n);
            n |= 1 << (i & 31);
        }
        o += reg[i].n;
    }
    return n;
}

static uint8_t *first;

void snap_begin(void) {
    int i;
    uint8_t *o = first = malloc(reg_bytes);
    if (!o) rt_fatal("not enough memory");
    for (i = 0; i < nreg; i++) {
        memcpy(o, reg[i].p, reg[i].n);
        o += reg[i].n;
    }
}

void snap_restart(void) {
    int i;
    const uint8_t *o = first;
    memset(M, 0, MEM_SIZE);
    memset(touched, 3, sizeof touched);
    for (i = 0; i < nreg; i++) {
        memcpy(reg[i].p, o, reg[i].n);
        o += reg[i].n;
    }
    coro_reset();
    snap_reset();
}

int snap_check; /* tests: look for writes that touch() was not told of */

void snap_reset(void) {
    int i;
    for (i = 0; i < SNAPS; i++) snap[i].used = 0;
    newest = -1;
}

static void check(void) {
    uint32_t p;
    for (p = 0; p < MEM_SIZE >> 12; p++)
        if (!(touched[p] & 1) && memcmp(M + p * PAGE, shadow + p * PAGE, PAGE)) {
            fprintf(stderr, "page %x changed unseen\n", p * PAGE);
            rt_fatal("a write was missed");
        }
}

/* the next page written since the last snapshot, or 0 pages left */
#define EACH_TOUCHED(p)                                    \
    for (p = 0; p < MEM_SIZE >> 12; p++)                   \
        if (!(p & 7) && !*(const uint64_t *)(touched + p)) \
            p += 7;                                        \
        else if (touched[p] & 1)

void snap_take(uint64_t frame) {
    uint32_t p;
    int i, k = (newest + 1) % SNAPS;
    uint8_t *o;
    size_t need;
    if (!shadow && !(shadow = calloc(1, MEM_SIZE))) rt_fatal("not enough memory");
    if (!snap[k].regs && !(snap[k].regs = malloc(reg_bytes))) rt_fatal("not enough memory");
    if (snap_check) check();
    snap[k].n = 0;
    EACH_TOUCHED(p) {
        uint32_t a = p * PAGE;
        touched[p] &= 2;
        if (!memcmp(M + a, shadow + a, PAGE)) continue;
        if (newest >= 0) {
            if (snap[k].n == snap[k].max) {
                snap[k].max = snap[k].max ? snap[k].max * 2 : 128;
                snap[k].page = realloc(snap[k].page, (size_t)snap[k].max * 4);
                snap[k].old = realloc(snap[k].old, (size_t)snap[k].max * PAGE);
                if (!snap[k].page || !snap[k].old) rt_fatal("not enough memory");
            }
            snap[k].page[snap[k].n] = a;
            memcpy(snap[k].old + (size_t)snap[k].n++ * PAGE, shadow + a, PAGE);
        }
        memcpy(shadow + a, M + a, PAGE);
    }
    for (o = snap[k].regs, i = 0; i < nreg; i++) {
        memcpy(o, reg[i].p, reg[i].n);
        o += reg[i].n;
    }
    need = coro_save(snap[k].stacks, snap[k].stack_max);
    if (need > snap[k].stack_max) {
        snap[k].stack_max = need * 2;
        free(snap[k].stacks);
        if (!(snap[k].stacks = malloc(snap[k].stack_max))) rt_fatal("not enough memory");
        coro_save(snap[k].stacks, snap[k].stack_max);
    }
    snap[k].frame = frame;
    snap[k].used = 1;
    newest = k;
}

int snap_back(uint64_t frame) {
    uint32_t p, a;
    int i, j, k;
    const uint8_t *o;
    for (k = 0; k < SNAPS; k++)
        if (snap[k].used && snap[k].frame == frame) break;
    if (k == SNAPS) return 0;
    EACH_TOUCHED(p) {
        memcpy(M + p * PAGE, shadow + p * PAGE, PAGE);
        touched[p] = 2;
    }
    while (newest != k) {
        for (j = 0; j < snap[newest].n; j++) {
            a = snap[newest].page[j];
            memcpy(M + a, snap[newest].old + (size_t)j * PAGE, PAGE);
            memcpy(shadow + a, M + a, PAGE);
            touched[a >> 12] |= 2;
        }
        snap[newest].used = 0;
        newest = (newest + SNAPS - 1) % SNAPS;
    }
    for (o = snap[k].regs, i = 0; i < nreg; i++) {
        memcpy(reg[i].p, o, reg[i].n);
        o += reg[i].n;
    }
    coro_restore(snap[k].stacks);
    if (snap_check) check();
    return 1;
}

uint32_t snap_hash(void) {
    uint64_t h = 1469598103934665603u;
    uint32_t a;
    for (a = G(0xb0000u); a < IMAGE_END; a += 8) {
        uint64_t v;
        memcpy(&v, M + a, 8);
        h = (h ^ v) * 1099511628211u;
        h ^= h >> 29;
    }
    for (a = 0; a < 8; a++) h = (h ^ cpu.r[a].d) * 1099511628211u;
    h = (h ^ clock_now()) * 1099511628211u;
    return (uint32_t)(h ^ h >> 32);
}
