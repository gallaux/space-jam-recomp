/* The game draws a match (0x1753c) as pictures at places on a 320 pixel screen, out of a court of 912. When it has finished a
 * frame, its own drawing is run twice more with every picture moved to the left, so that other parts of the court come into
 * the 320 pixels; the parts are put together here, and all that this changed in the game's memory is put back. The game never
 * knows: a machine with this and one without play the same match. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "recomp_sj.h"
#include "rt.h"
#include "snap.h"
#include "wide.h"
#include "chars.h"
#include "courts.h"
#include "enhance.h"
#define FN(f, back) do { PUSH32(G(back)); f(); } while (0)
int wide_on;
static int dx, drawing;

/* --- the players from the PlayStation disc (chars.c), put into the game's own store of unpacked pictures while drawing */
static int better, more_x, more_y;                  /* the picture last asked for has so much more to its left and above */
#define NDONE 128
static struct { uint32_t at, number, set; int x, y; } done[NDONE]; static int ndone;
void F_000238f8(void) {
    uint32_t e, px, stride; int i, w, h, x, y; const CharPicture *p;
    F_000238f8_orig(); more_x = more_y = 0; e = R(0);
    if (!drawing || !better || !e) return;
    for (i = 0; i < ndone; i++) if (done[i].at == e && done[i].number == RD32(e - 12) && done[i].set == RD32(e - 8)) { more_x = done[i].x; more_y = done[i].y; return; }
    w = RD16(e); h = RD16(e + 2); px = RD32(e + 8); stride = RD32(G(0xb5838u));
    if (ndone == NDONE || w > (int)stride || stride > 640 || !w || !h || px > MEM_SIZE - 70000) return;
    p = chars_find(M + px, w, h, (int)stride);
    done[ndone].at = e; done[ndone].number = RD32(e - 12); done[ndone].set = RD32(e - 8); done[ndone].x = done[ndone].y = 0; ndone++;
    if (!p) return;
    if (p->w <= (int)stride && (uint32_t)p->h * stride <= RD32(e - 4)) { more_x = p->left; more_y = p->top; WR16(e, (uint32_t)p->w); WR16(e + 2, (uint32_t)p->h); w = p->w; h = p->h; x = y = 0; }
    else { x = p->left; y = p->top; }                /* no room for more: what fits */
    for (i = 0; i < h; i++) memcpy(M + px + (uint32_t)i * stride, p->px + (i + y) * p->w + x, (size_t)w);
    touch(px, (uint32_t)h * stride); done[ndone - 1].x = more_x; done[ndone - 1].y = more_y;
}
/* A person whose player is out of sight sees them small (scale 80) next to an arrow at the edge: here, the wide picture's edge. */
static int own_colours, ww = WIDE_W, left_now;      /* own_colours: 0 = draw exactly as the game does; ww: how wide, WIDE_W or 320 */
static int small_one(int scale, int x) { return own_colours && scale == 80 ? left_now + (x < 160 ? 0 : ww - 320) : 0; }
/* everything drawn takes its x in EDX and y in EBX, the marks under and beside players their x in EAX */
#define MOVED(f) void f(void) { if (drawing) R(2) -= (uint32_t)dx; f##_orig(); }
#define PICTURE(f, turned, flat, scaled) void f(void) { if (drawing) { \
    int s = scaled ? (int)RD32(G(0xb5830u)) : 256; R(2) += (uint32_t)small_one(s, (int32_t)R(2)); R(2) += (uint32_t)((turned ? more_x : -more_x) * s / 256 - dx); if (!flat) R(3) -= (uint32_t)(more_y * s / 256); more_x = more_y = 0; } f##_orig(); }
MOVED(F_0002718c) MOVED(F_00026be8) MOVED(F_00026d38)
PICTURE(F_00027fd0, 0, 0, 0) PICTURE(F_00028398, 1, 0, 0) PICTURE(F_000280dc, 0, 1, 0) PICTURE(F_00028230, 1, 1, 0)
PICTURE(F_0002761c, 0, 0, 1) PICTURE(F_00027870, 1, 0, 1) PICTURE(F_00027ad0, 0, 1, 1) PICTURE(F_00027d34, 1, 1, 1)
/* The mark under a person's player (x in EAX, colour in EBX) has another colour than their controller on Select Team, which
 * is red, yellow, green or blue (F_0002d47c in overrides.c): give it that one. */
static uint32_t mark(uint32_t colour) {
    static const uint32_t device[6] = {0x14e7fcu, 0x14e7f8u, 0x14e7e8u, 0x14e7f4u, 0x14e7e4u, 0x14e7ecu}, team[4] = {0x14e7e4u, 0x14e7f4u, 0x14e7e8u, 0x14e7ecu};      /* pads 1 to 4, both keyboards */
    int i, pads = 0; for (i = 1; i <= 4; i++) pads += (int)(RD32(G(0x138d44u)) >> i & 1);
    for (i = 0; i < 6; i++) if (colour == RD32(G(device[i]))) return RD32(G(team[(i < 4 ? i : pads + i - 4) & 3]));
    return colour;
}
void F_000235d0(void) { if (drawing) { R(0) -= (uint32_t)dx; if (own_colours) R(3) = mark(R(3)); } F_000235d0_orig(); }

/* the floor (0x263d4): each row of its picture starts somewhat further, for the perspective */
#define FLOOR RD32(G(0x138708u))
#define CAMX ((int32_t)RD32(G(0x138714u)))
#define CAMY ((int32_t)RD32(G(0x138718u)))
static int floor_x(int row) { return (CAMX - 15 - (int32_t)RD32(G(0x1390acu)) / 2 + 160) * row / (2 * (int32_t)RD32(G(0x13a520u))) + CAMX; }
static void floor_moved(void) {
    uint32_t b = FLOOR, px = RD32(b + 8), to = RD32(G(0x138704u)); int w = RD16(b), h = RD16(b + 2), r;
    for (r = 0; r < h; r++) {
        int y = CAMY + r, x = floor_x(r) + dx, n = 320, at = 0;
        if (y < 0 || y >= 200) continue;
        if (x < 0) { at = -x; n += x; x = 0; }
        if (x + n > w) n = w - x;
        if (n > 0) { memcpy(M + ((to + (uint32_t)(y * 320 + at)) & MEM_MASK), M + ((px + (uint32_t)(r * w + x)) & MEM_MASK), (size_t)n); touch(to + (uint32_t)(y * 320 + at), (uint32_t)n); }
    }
}
/* --- the memory as it was: a copy, kept up to date by what has been written since */
static uint8_t *copy;
#define EACH_WRITTEN(p) for (p = 0; p < MEM_SIZE >> 12; p++) if (!(p & 7) && !*(const uint64_t *)(touched + p)) p += 7; else if (touched[p] & 2)
static int keep(void) {
    uint32_t p;
    if (!copy) { if (!(copy = malloc(MEM_SIZE))) return 0; memcpy(copy, M, MEM_SIZE); for (p = 0; p < MEM_SIZE >> 12; p++) touched[p] &= 1; return 1; }
    EACH_WRITTEN(p) { memcpy(copy + p * 4096u, M + p * 4096u, 4096); touched[p] &= 1; }
    return 1;
}
static void put_back(void) { uint32_t p; EACH_WRITTEN(p) { memcpy(M + p * 4096u, copy + p * 4096u, 4096); touched[p] &= 1; } }

static uint8_t made[200 * WIDE_W], shown[64000]; static int have;        /* the wide picture, and the plain one it goes with */
static int only_court;                              /* 1 = nothing but the place itself */
static void part(int moved) {                       /* the court from `moved` pixels right of the screen's left edge */
    dx = moved; memset(M + (RD32(G(0x138704u)) & MEM_MASK), 0, 64000); touch(RD32(G(0x138704u)), 64000);
    if (!RD32(G(0x138738u))) { uint32_t s = RD32(G(0x138ec8u)); R(0) = s; R(2) = (uint32_t)-CAMX; R(3) = (uint32_t)(CAMY - (int)RD16(s + 2)); FN(F_0002718c, 0x1784e); }
    floor_moved();
    if (only_court) return;
    if (RD32(G(0x138738u))) FN(F_00025f38, 0x178a6); else { FN(F_00029438, 0x17892); FN(F_00025ffc, 0x1789f); }
    FN(F_00023af8, 0x178b7);
}
static int better_there(void) { return chars_there || courts_there; }
static void whole(uint8_t *to, int left, const uint8_t *b) {
    int y; part(left); for (y = 0; y < 200; y++) memcpy(to + y * ww, b + y * 320, 320);
    if (ww > 320) { part(left + ww - 320); for (y = 0; y < 200; y++) memcpy(to + y * ww + ww / 2, b + y * 320 + ww / 2 - (ww - 320), (size_t)(ww / 2)); }
}
/* what the game drew over the court: what a drawing of its own 320 pixels does not have */
static int overlay(uint8_t *over, const uint8_t *b) { int n = 0, i; part(0); for (i = 0; i < 64000; i++) n += over[i] = shown[i] != b[i]; return n; }
/* --- the court in its own colours: where a pixel is still the bare court's, the console's pixel of the same place */
static uint32_t court[200 * WIDE_W]; static uint8_t bare[200 * WIDE_W]; static int have_court;
static const Court *known_court(int floor, uint32_t at) {      /* the game loads one for a match and keeps it */
    static struct { uint32_t at, sum; uint8_t pal[768]; const Court *c; } k[2]; uint32_t px = RD32(at + 8), sum = 0; int w = RD16(at), h = RD16(at + 2), i; const uint8_t *pal = chars_pal();
    if (!pal || !w || !h || px > MEM_SIZE - 200000 || w * h > 200000) return NULL;
    for (i = 0; i < w * h; i += 97) sum = sum * 31 + M[px + (uint32_t)i];
    if (k[floor].at != at || k[floor].sum != sum || memcmp(k[floor].pal, pal, 768)) { k[floor].at = at; k[floor].sum = sum; memcpy(k[floor].pal, pal, 768); k[floor].c = courts_find(M + px, w, h, pal, floor); }
    return k[floor].c;
}
static void colour_court(int left) {
    const Court *b = known_court(0, RD32(G(0x138ec8u))), *f = known_court(1, FLOOR); int x, y, cy = CAMY, cx = CAMX + left, r, top;
    have_court = b || f; if (!have_court) return;
    memset(court, 0, sizeof court); top = cy - (int)RD16(RD32(G(0x138ec8u)) + 2);
    if (b) for (y = 0; y < 200; y++) { r = y - top; if (r < 0 || r >= b->h) continue; for (x = 0; x < ww; x++) if (cx + x >= 0 && cx + x < b->w) court[y * ww + x] = b->rgb[r * b->w + cx + x]; }
    for (y = cy < 0 ? 0 : cy; y < 200; y++) { int from; r = y - cy; if (r >= (int)RD16(FLOOR + 2)) break; from = floor_x(r) + left; for (x = 0; x < ww; x++) if (from + x >= 0 && from + x < (int)RD16(FLOOR)) court[y * ww + x] = f && r < f->h && from + x < f->w ? f->rgb[r * f->w + from + x] : 0; }
}
static void widen(void) {
    static uint8_t over[64000]; int n;
    int left, lo = -CAMX, hi, y, x, r, rows; const uint8_t *b; Cpu was = cpu; uint32_t s = RD32(G(0x138ec8u)); const void *regions; int changed, was_have = have;
    have = 0; ww = wide_on ? WIDE_W : 320; left = -(ww - 320) / 2;
    if (RD32(G(0x138738u)) || CAMX == -9999 || !FLOOR || !s || !RD32(G(0x13a520u)) || RD16(FLOOR) < ww) return;
    hi = (int)RD16(s) - ww - CAMX; rows = 199 - CAMY; if (rows >= (int)RD16(FLOOR + 2)) rows = RD16(FLOOR + 2) - 1;
    for (r = 0; r <= rows; r += rows > 0 ? rows : 1) { int x0 = floor_x(r); if (-x0 > lo) lo = -x0; if ((int)RD16(FLOOR) - ww - x0 < hi) hi = (int)RD16(FLOOR) - ww - x0; }
    if (left > hi) left = hi; if (left < lo) left = lo;       /* the court ends here: show more of the other side */
    if (left < -(ww - 320)) left = -(ww - 320); if (left > 0) left = 0;
    b = M + (RD32(G(0x138704u)) & MEM_MASK);
    if (was_have && !memcmp(shown, b, 64000)) { have = 1; return; }     /* the game draws the same picture many times over */
    memcpy(shown, b, 64000);
    if (!keep()) return;
    chars_palette();
    regions = snap_regions(); drawing = rt_no_time = 1;
    have_court = 0; better = 0; own_colours = 0; n = overlay(over, b); cpu = was; put_back(); own_colours = 1; left_now = left; whole(made, left, b);
    if (better_there() && enhance_use[0]) { cpu = was; put_back(); better = 1; ndone = 0; whole(made, left, b); better = 0;
        if (courts_there) { cpu = was; put_back(); only_court = 1; whole(bare, left, b); only_court = 0; cpu = was; put_back(); colour_court(left); } }
    drawing = rt_no_time = 0; put_back(); cpu = was; changed = snap_regions_back(regions);
    /* over the court: the players' faces go to the two corners, the rest stays in the middle */
    {
      for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) if (over[y * 320 + x]) { int at = y * ww + x + (y < 174 ? (ww - 320) / 2 : x < 160 ? 0 : ww - 320); made[at] = shown[y * 320 + x]; court[at] = 0; }
      if (rt_cfg.verbose) fprintf(stderr, "[wide] camera %d,%d from %d (%d to %d), %d pixels over the court; regions changed %x\n", CAMX, CAMY, left, lo, hi, n, (unsigned)changed);
      have = n < 32000; }
}
void F_00028698(void) { if ((wide_on || (better_there() && enhance_use[0])) && RD32(R(4)) == G(0x178e3u)) widen(); else if (RD32(R(4)) == G(0x178e3u)) have = 0; F_00028698_orig(); }

int wide_picture(uint32_t *out) {
    static uint8_t p[200 * WIDE_W], covered[200 * WIDE_W]; const uint8_t *full = chars_pal(); uint32_t pal[256]; const uint8_t *v = M + VGA_BASE; int i, x, y, same = 0;
    if (!have || vga_mode != 0x13) return 0;
    for (i = 0; i < 64000; i += 7) same += v[i] == shown[i];
    if (same < 64000 / 7 / 2) return 0;                      /* something else is on the screen */
    memcpy(p, made, (size_t)(200 * ww)); memset(covered, 0, sizeof covered);
    if (same < 64000 / 7 + 1) for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) if (v[y * 320 + x] != shown[y * 320 + x]) { int at = y * ww + x + (ww - 320) / 2; p[at] = v[y * 320 + x]; if (v[y * 320 + x] != shown[y * 320 + x]) covered[at] = 1; }
    for (i = 0; i < 256; i++) pal[i] = 0xff000000u | (uint32_t)(vga_dac[i * 3] * 255 / 63) << 16 | (uint32_t)(vga_dac[i * 3 + 1] * 255 / 63) << 8 | (uint32_t)(vga_dac[i * 3 + 2] * 255 / 63);
    if (have_court && full) {                               /* as light or dark as the game has it now */
        int now[3] = {0}, then[3] = {1, 1, 1}, k[3], c; for (i = 0; i < 768; i++) { now[i % 3] += vga_dac[i]; then[i % 3] += full[i]; }
        for (c = 0; c < 3; c++) { k[c] = now[c] * 256 / then[c]; if (k[c] > 250) k[c] = 256; }
        for (i = 0; i < 200 * ww; i++) { uint32_t v = court[i];
            if (!v || covered[i] || p[i] != bare[i]) out[i] = pal[p[i]];
            else out[i] = 0xff000000u | (v >> 16 & 255) * (uint32_t)k[0] >> 8 << 16 | ((v >> 8 & 255) * (uint32_t)k[1] >> 8) << 8 | (v & 255) * (uint32_t)k[2] >> 8; }
    } else
    for (i = 0; i < 200 * ww; i++) out[i] = pal[p[i]];
    return ww;
}
