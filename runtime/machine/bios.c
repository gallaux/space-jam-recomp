/* The BIOS (int 10h, 16h) and the mouse driver (int 33h). */
#include <stdio.h>
#include <string.h>
#include "dos.h"
#include "rt.h"
#include "snap.h"

int vga_mode = 3;

void bios_int10(void) {
    switch (BH_(0)) {
    case 0x00:
        vga_mode = BL_(0) & 0x7f;
        if (!(BL_(0) & 0x80) && vga_mode == 0x13) {
            touch(VGA_BASE, 64000);
            memset(M + VGA_BASE, 0, 64000);
        }
        break;
    case 0x0f:
        BL_(0) = (uint8_t)vga_mode;
        BH_(0) = 40;
        BH_(3) = 0;
        break;
    case 0x10:
        if (BL_(0) == 0x10) {
            vga_dac[BL_(3) * 3] = BH_(2) & 63;
            vga_dac[BL_(3) * 3 + 1] = BH_(1) & 63;
            vga_dac[BL_(3) * 3 + 2] = BL_(1) & 63;
        } else if (BL_(0) == 0x12) {
            uint32_t i, a = LIN(S_ES, R(2));
            for (i = 0; i < (uint32_t)W(1) * 3 && W(3) * 3 + i < 768; i++) vga_dac[W(3) * 3 + i] = RD8(a + i) & 63;
        } else if (BL_(0) == 0x17) {
            uint32_t i, a = LIN(S_ES, R(2));
            for (i = 0; i < (uint32_t)W(1) * 3 && W(3) * 3 + i < 768; i++) WR8(a + i, vga_dac[W(3) * 3 + i]);
        }
        break;
    case 0x1a:
        BL_(0) = 0x1a;
        W(3) = 0x0008;
        break;
    default: break;
    }
}

/* the BIOS only keeps presses: drop the releases first in the queue */
static int bios_peek(uint8_t *sc) {
    while (host_key_peek(sc)) {
        if (!(*sc & 0x80)) return 1;
        host_key_pop(sc);
    }
    return 0;
}

static const char kbd_ascii[0x3a] = {0,   27,  '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', 8,
                                     9,   'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', 13,  0,
                                     'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', 39,  '`', 0,   92,  'z',
                                     'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0,   '*', 0,   ' '};

void bios_int16(void) {
    uint8_t sc;
    switch (BH_(0)) {
    case 0x00:
    case 0x10:
        while (!bios_peek(&sc)) rt_wait_loop();
        host_key_pop(&sc);
        W(0) = (uint16_t)(sc << 8 | (sc < 0x3a ? (uint8_t)kbd_ascii[sc] : 0));
        return;
    case 0x01:
    case 0x11:
        if (bios_peek(&sc)) {
            W(0) = (uint16_t)(sc << 8 | (sc < 0x3a ? (uint8_t)kbd_ascii[sc] : 0));
            LF_ZF(0);
        } else
            LF_ZF(1);
        return;
    case 0x02: BL_(0) = 0; return;
    default: return;
    }
}

static int mouse_minx = 0, mouse_maxx = 639, mouse_miny = 0, mouse_maxy = 199;
static int mouse_lastx, mouse_lasty;

/* the position is absolute, in 320 x 200 pixels, within the range set if any */
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void mouse_int33(void) {
    int x, y, b;
    x = 160;
    y = 100;
    b = 0; /* the game has no mouse support */
    x = clampi(x, mouse_minx, mouse_maxx);
    y = clampi(y, mouse_miny, mouse_maxy);
    switch (W(0)) {
    case 0x00:
        W(0) = 0xffff;
        W(3) = 2;
        break;
    case 0x01:
    case 0x02: break;
    case 0x03:
        W(3) = (uint16_t)b;
        W(1) = (uint16_t)x;
        W(2) = (uint16_t)y;
        break;
    case 0x04: break;
    case 0x05:
    case 0x06:
        W(0) = (uint16_t)b;
        W(3) = 0;
        W(1) = (uint16_t)x;
        W(2) = (uint16_t)y;
        break;
    case 0x07:
        mouse_minx = (int16_t)W(1);
        mouse_maxx = (int16_t)W(2);
        break;
    case 0x08:
        mouse_miny = (int16_t)W(1);
        mouse_maxy = (int16_t)W(2);
        break;
    case 0x0b:
        W(1) = (uint16_t)(x - mouse_lastx);
        W(2) = (uint16_t)(y - mouse_lasty);
        mouse_lastx = x;
        mouse_lasty = y;
        break;
    case 0x0c: fprintf(stderr, "[mouse] event handler wanted (not handled)\n"); break;
    case 0x0f:
    case 0x1a:
    case 0x1d: break;
    case 0x21:
        W(0) = 0xffff;
        W(3) = 2;
        break;
    case 0x24:
        W(3) = 0x0626;
        BH_(1) = 4;
        BL_(1) = 0;
        break;
    default: fprintf(stderr, "[mouse] function %04x not handled\n", W(0)); break;
    }
}

/* ------------------------------------------------------------------ */
void bios_reset(void) {
    vga_mode = 3;
    mouse_minx = mouse_miny = 0;
    mouse_maxx = 639;
    mouse_maxy = 199;
}

void bios_init(void) {
    snap_region(&vga_mode, sizeof vga_mode);
    snap_region(&mouse_minx, sizeof mouse_minx);
    snap_region(&mouse_maxx, sizeof mouse_maxx);
    snap_region(&mouse_miny, sizeof mouse_miny);
    snap_region(&mouse_maxy, sizeof mouse_maxy);
    snap_region(&mouse_lastx, sizeof mouse_lastx);
    snap_region(&mouse_lasty, sizeof mouse_lasty);
}
