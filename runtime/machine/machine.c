/* Hardware: VGA, PIT, PIC and keyboard ports; clock and keyboard interrupts. */
#include <stdio.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "coro.h"
#include "snap.h"

uint8_t vga_dac[768];
static uint32_t dac_w, dac_r;
uint32_t pit_reload = 0; /* 0 = 65536 (18.2 Hz) */
static int pit_lohi;
uint8_t kbd_port60;
static uint32_t retrace_toggle;
static uint32_t latch;
static int hi; /* reading the PIT */

uint32_t rt_in(uint32_t port, int size) {
    (void)size;
    switch (port) {
    case 0x40: { /* PIT counter 0: counts down from the reload value */
        if (!hi) {
            uint32_t d = pit_reload ? pit_reload : 65536u;
            latch = d - 1u - (uint32_t)(host_time_us() * 1193182u / 1000000u % d);
        }
        hi ^= 1;
        return hi ? latch & 0xffu : latch >> 8 & 0xffu;
    }
    case 0x60: return kbd_port60;
    case 0x61: return 0;
    case 0x201: return 0xff; /* no joystick on the game port */
    case 0x64: return 0x1c;
    case 0x3c9: {
        uint32_t v = vga_dac[dac_r % 768];
        dac_r++;
        return v;
    }
    case 0x3da:
        retrace_toggle ^= 9;
        if (retrace_toggle & 8) rt_poll();
        return retrace_toggle;
    case 0x21:
    case 0xa1: return 0;
    default:
        if (rt_cfg.verbose) fprintf(stderr, "[port] in %03x\n", port);
        return 0xff;
    }
}

void rt_out(uint32_t port, uint32_t v, int size) {
    (void)size;
    switch (port) {
    case 0x3c8: dac_w = (v & 0xff) * 3; break;
    case 0x3c7: dac_r = (v & 0xff) * 3; break;
    case 0x3c9:
        vga_dac[dac_w % 768] = (uint8_t)(v & 63);
        dac_w = (dac_w + 1) % 768;
        break;
    case 0x43: pit_lohi = 0; break;
    case 0x40:
        if (!pit_lohi) {
            pit_reload = (pit_reload & 0xff00u) | (v & 0xff);
            pit_lohi = 1;
        } else {
            pit_reload = (pit_reload & 0x00ffu) | ((v & 0xff) << 8);
            pit_lohi = 0;
            if (rt_cfg.verbose) fprintf(stderr, "[pit] divisor %u\n", pit_reload);
        }
        break;
    case 0x20:
    case 0xa0:
    case 0x21:
    case 0xa1:
    case 0x61: break;
    default:
        if (rt_cfg.verbose) fprintf(stderr, "[port] out %03x <- %02x\n", port, v);
        break;
    }
}

/* ------------------------------------------------------------------ hardware interrupts */
static int in_irq;

void rt_raise_irq(int irq) {
    int vec = irq < 8 ? 8 + irq : 0x70 + irq - 8;
    uint32_t off = pm_vec_off[vec];
    if (!off || in_irq) {
        if (irq == 0) WR32(0x46c, RD32(0x46c) + 1);
        return;
    }
    {
        uint32_t op = cpu.lf_op, sz = cpu.lf_sz, a = cpu.lf_a, b = cpu.lf_b, r = cpu.lf_r, c = cpu.lf_c,
                 fl = cpu.lf_flags;
        uint32_t df = cpu.df, lr = last_ret;
        in_irq = 1;
        Cpu before = cpu;
        PUSH32(get_eflags());
        PUSH32(pm_vec_sel[vec]);
        PUSH32(0xfffffff0u); /* made-up return address, popped by iretd */
        rt_call(off);
        in_irq = 0;
        if (memcmp(before.r, cpu.r, sizeof cpu.r) ||
            memcmp(before.seg, cpu.seg, sizeof cpu.seg)) { /* must be transparent */
            static int told;
            if (told++ < 5) {
                int k;
                fprintf(stderr, "[irq %d] registers changed:", irq);
                for (k = 0; k < 8; k++)
                    if (before.r[k].d != cpu.r[k].d) fprintf(stderr, " r%d %08x->%08x", k, before.r[k].d, cpu.r[k].d);
                for (k = 0; k < 6; k++)
                    if (before.seg[k] != cpu.seg[k])
                        fprintf(stderr, " seg%d %04x->%04x", k, before.seg[k], cpu.seg[k]);
                fprintf(stderr, "\n");
            }
        }
        cpu.lf_op = op;
        cpu.lf_sz = sz;
        cpu.lf_a = a;
        cpu.lf_b = b;
        cpu.lf_r = r;
        cpu.lf_c = c;
        cpu.lf_flags = fl;
        cpu.df = df;
        last_ret = lr;
    }
}

void rt_callback(uint32_t addr) {
    Cpu save = cpu;
    uint32_t lr = last_ret;
    in_irq = 1;
    PUSH32(0xfffffff0u);
    rt_call(addr);
    in_irq = 0;
    cpu = save;
    last_ret = lr;
}

/* a timer in place of AIL_register_timer */
static uint32_t game_timer_fn, game_timer_hz;
static uint64_t next_game_us;

void rt_game_timer(uint32_t callback, uint32_t hz) {
    game_timer_fn = callback;
    game_timer_hz = hz;
    next_game_us = 0;
}

/* called all the time by the translated code (POLL) */
uint32_t poll_counter;
static uint64_t next_tick_us, next_frame_us;
static uint32_t polls_since_frame;

/* The game's own rate. As long as a frame: its ticks could otherwise come so shortly before the end of one that the
 * picture is sometimes ready in time and sometimes not. */
#define PIT_60_HZ 19887u

/* the next event that can change anything for the game: clock (IRQ 0), its timer, the next frame */
static uint64_t next_event_us(void) {
    uint64_t t = next_tick_us < next_frame_us ? next_tick_us : next_frame_us;
    if (game_timer_fn && next_game_us && next_game_us < t) t = next_game_us;
    return t;
}

/* A loop that only waits, found by tools/recomp.py: it just reads memory again ("while (tics < n) ;"). Only
 * an event can end it, so sleep until the next one and handle it: same behaviour without burning a processor
 * core. */
void rt_wait_loop(void) {
    if (!in_irq && next_frame_us) {
        uint64_t now = host_time_us(), next = next_event_us();
        if (next > now) host_sleep_us(next - now);
    }
    rt_poll();
}

/* The main loops of a match and of Space Race draw as often as they can: thousands of times a second here, all the
 * same until the clock ticks. Once is enough. */
void rt_wait_for_tick(void) {
    enum { TICKS_DUE = 0x138724, TICKS = 0x138758, TRIES = 8 };

    const uint32_t now = RD32(G(TICKS));
    int i;
    for (i = 0; i < TRIES && (int32_t)RD32(G(TICKS_DUE)) <= 0 && RD32(G(TICKS)) == now; i++) rt_wait_loop();
}

#ifdef SJ_PROFILE
#include <stdlib.h>

static struct {
    uint32_t a[3];
    unsigned n;
} prof[512];

static void prof_print(void) {
    int i, k;
    for (k = 0; k < 14; k++) {
        int b = 0;
        for (i = 1; i < 512; i++)
            if (prof[i].n > prof[b].n) b = i;
        if (prof[b].n)
            fprintf(stderr, "[prof] %7u  %x < %x < %x\n", prof[b].n, prof[b].a[0], prof[b].a[1], prof[b].a[2]);
        prof[b].n = 0;
    }
}

static uint32_t watch_adr; /* SJ_WATCH=hex address: report every change of that word */

static void watch(void) {
    static int init, last;
    int v;
    if (!init) {
        const char *e = getenv("SJ_WATCH");
        init = 1;
        if (e) watch_adr = G((uint32_t)strtoul(e, NULL, 16));
    }
    if (watch_adr && (v = RD16(watch_adr)) != last) {
        uint32_t a = R(4);
        int n = 0;
        fprintf(stderr, "[watch] %d -> %d; eax=%x ebx=%x edx=%x edi=%x; stack:", last, v, R(0), R(3), R(2), R(7));
        last = v;
        for (; n < 6 && a < R(4) + 512; a += 4) {
            uint32_t c = RD32(a);
            if (c > G(0x10000) && c < G(0xaf000) && M[c - 5] == 0xe8) {
                fprintf(stderr, " %x", c - REBASE);
                n++;
            }
        }
        fprintf(stderr, "\n");
    }
}

static void prof_hit(void) {
    uint32_t a = R(4), c[3] = {0}, n = 0;
    int i;
    static int once;
    if (!once) {
        once = 1;
        atexit(prof_print);
    }
    for (; n < 3 && a < R(4) + 512; a += 4) {
        uint32_t v = RD32(a);
        if (v > G(0x10000) && v < G(0xaf000) && M[v - 5] == 0xe8) c[n++] = v - REBASE;
    }
    for (i = 0; i < 512; i++) {
        if (!prof[i].n) memcpy(prof[i].a, c, sizeof c);
        if (!memcmp(prof[i].a, c, sizeof c)) {
            prof[i].n++;
            return;
        }
    }
}
#endif
int rt_no_time, rt_rehearsing;
unsigned speed_ticks, speed_frames;

void rt_poll(void) {
    if (rt_no_time) {
        poll_counter = 0;
        return;
    }
    uint64_t now;
    int guard = 0;
    poll_counter = 0;
    if (in_irq) return;
#ifdef SJ_PROFILE
    watch();
    prof_hit();
#endif
    now = host_time_us();
    if (!next_tick_us) {
        next_tick_us = now;
        next_frame_us = now;
    }
    while (now >= next_tick_us && guard++ < 8) {
        uint32_t div = pit_reload ? pit_reload : 65536u;
        speed_ticks += pit_reload == PIT_60_HZ;
        /* at the game's own rate the end of the frame brings the next one: see below */
        next_tick_us += pit_reload == PIT_60_HZ ? 2 * FRAME_US : (uint64_t)div * 1000000u / 1193182u;
        rt_raise_irq(0);
    }
    if (guard >= 8) next_tick_us = now;
    if (game_timer_fn) {
        if (!next_game_us) next_game_us = now;
        guard = 0;
        while (now >= next_game_us && guard++ < 8) {
            next_game_us += 100000000u / (game_timer_hz * 100u); /* 100 % = 46 Hz */
            rt_callback(game_timer_fn);
        }
        if (guard >= 8) next_game_us = now;
    }
    /* A busy wait the translator did not recognise (retrace, a loop calling a function): after a number of
     * rounds without a new frame, sleep until the next event. */
    if (++polls_since_frame > 4096) {
        uint64_t next = next_event_us();
        if (next > now + 1000) host_sleep_us(next - now);
    }
    if (now >= next_frame_us) {
        uint8_t sc;
        polls_since_frame = 0;
        next_frame_us += FRAME_US;
        if (next_frame_us <= now) next_frame_us = now + FRAME_US;
        coro_to_host(); /* host_frame(), which is then outside the game */
        if (pit_reload == PIT_60_HZ) {
            next_tick_us = now; /* each picture has one tick, right after it */
            speed_frames++;
        }
        if (pm_vec_off[9]) /* the game's keyboard handler; otherwise the BIOS queue (int 16h) */
            while (host_key_pop(&sc)) {
                kbd_port60 = sc;
                rt_raise_irq(1);
            }
    }
}

void machine_init(void) {
#define S_(v) snap_region(&v, sizeof v)
    S_(vga_dac);
    S_(dac_w);
    S_(dac_r);
    S_(pit_reload);
    S_(pit_lohi);
    S_(kbd_port60);
    S_(retrace_toggle);
    S_(latch);
    S_(hi);
    S_(in_irq);
    S_(game_timer_fn);
    S_(game_timer_hz);
    S_(next_game_us);
    S_(poll_counter);
    S_(next_tick_us);
    S_(next_frame_us);
    S_(polls_since_frame);
}

/* the hardware as at power-on */
void machine_reset(void) {
    pit_reload = 0;
    pit_lohi = 0;
    kbd_port60 = 0;
    retrace_toggle = 0;
    in_irq = 0;
    game_timer_fn = 0;
    game_timer_hz = 0;
    next_game_us = 0;
    next_tick_us = 0;
    next_frame_us = 0;
    polls_since_frame = 0;
    poll_counter = 0;
}
