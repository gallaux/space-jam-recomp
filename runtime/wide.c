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
#include "courts.h"
#include "enhance.h"
#define FN(f, back) do { PUSH32(G(back)); f(); } while (0)
int wide_on;
static int dx, drawing;

/* A person whose player is out of sight sees them small (scale 80) next to an arrow at the edge: here, the wide picture's edge. */
static int own_colours, ww = WIDE_W, left_now;      /* own_colours: 0 = draw exactly as the game does; ww: how wide, WIDE_W or 320 */
static int small_one(int scale, int x) { return own_colours && scale == 80 ? left_now + (x < 160 ? 0 : ww - 320) : 0; }
/* everything drawn takes its x in EDX and y in EBX, the marks under and beside players their x in EAX */
#define MOVED(f) void f(void) { if (drawing) R(2) -= (uint32_t)dx; f##_orig(); }
/* A dark line around the players, as on the PlayStation; the DOS version's drawings have it in places only. Each is drawn over two different
 * backgrounds: what is the same on both is the player. */
int outlines_on; static uint8_t darkest;            /* 1 = black, 2 = what is behind shows through */
static uint8_t soft[64000], soft_on[64000];         /* the picture being drawn: where such a see-through line is, and on what */
#define SOFT 140                                    /* of 256 */
static int a_player(void) {
    static const uint32_t calls[] = {0x253e8, 0x2541f, 0x254aa, 0x254da, 0x258e0, 0x25914, 0x259bb, 0x259ec}; uint32_t from = RD32(R(4)) - G(0); int i;
    for (i = 0; i < 8; i++) if (from == calls[i]) return 1;
    return 0;
}
static void outlined(void (*draw)(void)) {
    static uint8_t under_[64000], once[64000]; uint8_t *to = M + (RD32(G(0x138704u)) & MEM_MASK); Cpu was = cpu; int x, y, at;
    memcpy(under_, to, 64000); memset(to, 0, 64000); draw(); memcpy(once, to, 64000); cpu = was; memset(to, 255, 64000); draw();
#define ITS(at) (once[at] == to[at])
    for (y = 0; y < 200; y++) for (x = 0, at = y * 320; x < 320; x++, at++) {
        if (ITS(at)) { under_[at] = once[at]; soft_on[at] = 0; }
        else if ((x > 0 && ITS(at - 1)) || (x < 319 && ITS(at + 1)) || (y > 0 && ITS(at - 320)) || (y < 199 && ITS(at + 320))) { if (outlines_on == 2) { soft[at] = under_[at]; soft_on[at] = 1; } else under_[at] = darkest; }
    }
#undef ITS
    memcpy(to, under_, 64000);
}
#define PICTURE(f, scaled) void f(void) { \
    int s = scaled ? (int)RD32(G(0xb5830u)) : 256; if (drawing) R(2) += (uint32_t)(small_one(s, (int32_t)R(2)) - dx); \
    if (drawing && own_colours && outlines_on && s > 80 && a_player()) outlined(f##_orig); else f##_orig(); }
MOVED(F_0002718c) MOVED(F_00026be8) MOVED(F_00026d38)
PICTURE(F_00027fd0, 0) PICTURE(F_00028398, 0) PICTURE(F_000280dc, 0) PICTURE(F_00028230, 0)
PICTURE(F_0002761c, 1) PICTURE(F_00027870, 1) PICTURE(F_00027ad0, 1) PICTURE(F_00027d34, 1)
/* The mark under a person's player (x in EAX, colour in EBX) has another colour than their controller on Select Team, which
 * is red, yellow, green or blue (F_0002d47c in overrides.c): give it that one. */
static uint32_t mark(uint32_t colour) {
    static const uint32_t device[6] = {0x14e7fcu, 0x14e7f8u, 0x14e7e8u, 0x14e7f4u, 0x14e7e4u, 0x14e7ecu}, team[4] = {0x14e7e4u, 0x14e7f4u, 0x14e7e8u, 0x14e7ecu};      /* pads 1 to 4, both keyboards */
    int i, pads = 0; for (i = 1; i <= 4; i++) pads += (int)(RD32(G(0x138d44u)) >> i & 1);
    for (i = 0; i < 6; i++) if (colour == RD32(G(device[i]))) return RD32(G(team[(i < 4 ? i : pads + i - 4) & 3]));
    return colour;
}
/* What one sees through, as on the PlayStation: the shot clock's flag, and the mark under the player who has the ball. The game's
 * picture has 256 colours, so these pixels are put aside while it draws, and mixed in at the end. */
static uint8_t glass[200 * WIDE_W], glass_set[200 * WIDE_W];     /* a colour over the wide picture's pixel, and how much of it, of 256 */
static uint8_t under[64000], filled[64000], fill[64000];          /* the picture being drawn: what is below a mark's inside, and its colour */
static uint8_t flag[64000], flag_set[64000]; static int flags;    /* the game's own picture: the flag */
/* The DOS game marks a person's player with a diamond. The PlayStation has an oval of 36 x 21, empty, or full for the one with the ball. */
static void oval(int cx, int cy, uint8_t colour, int full) {
    static const uint8_t half[11] = {18, 18, 18, 17, 17, 16, 15, 14, 12, 9, 6}; uint32_t to = RD32(G(0x138704u)) & MEM_MASK; int j, i;
    for (j = -10; j <= 10; j++) { int w = half[abs(j)], in = abs(j) == 10 ? 0 : half[abs(j) + 1] - 1, y = cy + j; if (y < 0 || y >= 200) continue; if (in > w - 2) in = w - 2;
        for (i = -w; i < w; i++) { int x = cx + i, at = y * 320 + x, edge = i < -in || i >= in; if (x < 0 || x >= 320 || (!edge && !full)) continue;
            if (!edge && !filled[at]) { under[at] = M[to + (uint32_t)at]; filled[at] = 1; } else if (edge) filled[at] = 0;
            fill[at] = M[to + (uint32_t)at] = colour; } }
    for (j = cy - 10; j <= cy + 10; j++) if (j >= 0 && j < 200) touch(to + (uint32_t)(j * 320), 320);
}
void F_000235d0(void) {
    if (drawing) { R(0) -= (uint32_t)dx; if (own_colours) R(3) = mark(R(3)); }
    if (drawing && own_colours && enhance_use[0]) {
        int x = (int32_t)R(0) + 3, y = (int32_t)R(2) - 1; uint32_t from = RD32(R(4)) - G(0);
        if (x >= -14 && x < 334) {                  /* else at the edge, an arrow */
            int ball = from > 0x24a00u && from < 0x24d00u && RD16(G(0x14e834u)) == 1 && RD16(G(0x151818u)) == (RD16(G(0x150678u) + RD32(R(4) + 4 + 0x1d4)) & 255);      /* the last one with the ball, and whether they have it now; the player's number is first in their record, and where that is, in the caller's memory */
            oval(x, y > 192 ? 192 : y, (uint8_t)R(3), ball); R(0) = 0; RET(0); return;
        }
    }
    F_000235d0_orig();
}
/* a picture in front of the match; from 0x2939c it is the ray gun with the shot clock's flag: the gun is its right 44 pixels */
void F_00026918(void) {
    uint32_t e = R(0), to = RD32(G(0x138704u)) & MEM_MASK; int x0 = (int32_t)R(2), y0 = (int32_t)R(3), w = RD16(e) - 44, h = RD16(e + 2), x, y, is = RD32(R(4)) == G(0x2939cu) && !drawing && enhance_use[0];
    static uint8_t was[64000]; if (is) memcpy(was, M + to, 64000);
    F_00026918_orig();
    if (is) for (y = y0 < 0 ? 0 : y0; y < y0 + h && y < 200; y++) for (x = x0 < 0 ? 0 : x0; x < x0 + w && x < 320; x++) {
        int at = y * 320 + x, c = M[to + (uint32_t)at], r = vga_dac[c * 3], g = vga_dac[c * 3 + 1], b = vga_dac[c * 3 + 2];
        if (c != was[at] && g < 12 && b < 12 && (r > 24 || r < 8)) { flag[at] = (uint8_t)c; flag_set[at] = 1; flags = 1; }
    }
}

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
    memset(filled, 0, sizeof filled); memset(soft_on, 0, sizeof soft_on); dx = moved; memset(M + (RD32(G(0x138704u)) & MEM_MASK), 0, 64000); touch(RD32(G(0x138704u)), 64000);
    if (!RD32(G(0x138738u))) { uint32_t s = RD32(G(0x138ec8u)); R(0) = s; R(2) = (uint32_t)-CAMX; R(3) = (uint32_t)(CAMY - (int)RD16(s + 2)); FN(F_0002718c, 0x1784e); }
    floor_moved();
    if (only_court) return;
    if (RD32(G(0x138738u))) FN(F_00025f38, 0x178a6); else { FN(F_00029438, 0x17892); FN(F_00025ffc, 0x1789f); }
    FN(F_00023af8, 0x178b7);
}
static void half_of(uint8_t *to, int x0, int x1, int moved, const uint8_t *b) {      /* the wide picture's columns x0 to x1, out of the part that begins at `moved` */
    int x, y; part(moved);
    for (y = 0; y < 200; y++) for (x = x0; x < x1; x++) { int at = y * 320 + x - x0 + (x0 ? x0 - (ww - 320) : 0), o = y * ww + x;
        to[o] = b[at]; if (to == made && filled[at] && b[at] == fill[at]) { to[o] = under[at]; glass[o] = fill[at]; glass_set[o] = 128; }
        if (to == made && soft_on[at] && b[at] == soft[at]) { glass[o] = darkest; glass_set[o] = SOFT; } }
}
static void whole(uint8_t *to, int left, const uint8_t *b) {
    if (to == made) memset(glass_set, 0, sizeof glass_set);
    if (ww == 320) { half_of(to, 0, 320, left, b); return; }
    half_of(to, 0, ww / 2, left, b); half_of(to, ww / 2, ww, left + ww - 320, b);
}
/* what the game drew over the court: what a drawing of its own 320 pixels does not have */
static int overlay(uint8_t *over, const uint8_t *b) { int n = 0, i; part(0); for (i = 0; i < 64000; i++) n += over[i] = shown[i] != b[i]; return n; }
/* --- the court in its own colours: where a pixel is still the bare court's, the console's pixel of the same place */
static uint32_t court[200 * WIDE_W]; static uint8_t bare[200 * WIDE_W]; static int have_court;
static uint8_t seen[768], settled_pal[768]; static int still, settled;                 /* the palette when it last stood still: not in a fade */
static void watch_palette(void) {
    if (memcmp(seen, vga_dac, 768)) { memcpy(seen, vga_dac, 768); still = 0; return; }
    if (++still >= 8) { int i, sum, low = 999; memcpy(settled_pal, seen, 768); settled = 1; for (i = 1; i < 255; i++) if ((sum = seen[i * 3] + seen[i * 3 + 1] + seen[i * 3 + 2]) < low) { low = sum; darkest = (uint8_t)i; } }
}
static const uint8_t *full_palette(void) { return settled ? settled_pal : NULL; }
static const Court *known_court(int floor, uint32_t at) {      /* the game loads one for a match and keeps it */
    static struct { uint32_t at, sum; uint8_t pal[768]; const Court *c; } k[2]; uint32_t px = RD32(at + 8), sum = 0; int w = RD16(at), h = RD16(at + 2), i; const uint8_t *pal = full_palette();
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
    watch_palette();
    regions = snap_regions(); drawing = rt_no_time = 1;
    have_court = 0; own_colours = 0; n = overlay(over, b); cpu = was; put_back(); own_colours = 1; left_now = left;
    whole(made, left, b);
    if (courts_there && enhance_use[0]) { cpu = was; put_back(); only_court = 1; whole(bare, left, b); only_court = 0; cpu = was; put_back(); colour_court(left); }
    drawing = rt_no_time = 0; put_back(); cpu = was; changed = snap_regions_back(regions);
    /* over the court: the players' faces go to the two corners, the rest stays in the middle */
    {
      for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) if (over[y * 320 + x]) { int at = y * ww + x + (y < 174 ? (ww - 320) / 2 : x < 160 ? 0 : ww - 320); if (flags && flag_set[y * 320 + x] && flag[y * 320 + x] == shown[y * 320 + x]) { glass[at] = shown[y * 320 + x]; glass_set[at] = 128; continue; } glass_set[at] = 0; made[at] = shown[y * 320 + x]; court[at] = 0; }
      if (rt_cfg.verbose) fprintf(stderr, "[wide] camera %d,%d from %d (%d to %d), %d pixels over the court; regions changed %x\n", CAMX, CAMY, left, lo, hi, n, (unsigned)changed);
      have = n < 32000; if (flags) memset(flag_set, 0, sizeof flag_set); flags = 0; }
}
void F_00028698(void) { if ((wide_on || enhance_use[0] || outlines_on) && RD32(R(4)) == G(0x178e3u)) widen(); else if (RD32(R(4)) == G(0x178e3u)) have = 0; F_00028698_orig(); }

int wide_picture(uint32_t *out) {
    static uint8_t p[200 * WIDE_W], covered[200 * WIDE_W]; const uint8_t *full = full_palette(); uint32_t pal[256]; const uint8_t *v = M + VGA_BASE; int i, x, y, same = 0;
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
    for (i = 0; i < 200 * ww; i++) if (glass_set[i] && !covered[i]) { uint32_t a = out[i], b = pal[glass[i]], n = glass_set[i], m = 256 - n; out[i] = 0xff000000u | (((a & 0xff00ffu) * m + (b & 0xff00ffu) * n) >> 8 & 0xff00ffu) | (((a & 0xff00u) * m + (b & 0xff00u) * n) >> 8 & 0xff00u); }
    return ww;
}
