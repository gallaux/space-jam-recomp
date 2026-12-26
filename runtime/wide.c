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
#include "input.h"
#include "snap.h"
#include "wide.h"
#include "courts.h"
#include "enhance.h"
#include "match_art.h"
#include "sprites.h"
#include "costumes.h"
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
/* a player in a costume */
static int dressed(uint32_t e, int x, int y, int size, int flip, int s) { if (!art_costume(e, x, y, size, flip)) return 0; if (outlines_on && s > 80 && a_player()) outlined(art_draw_costume); else art_draw_costume(); return 1; }
static int ball(int scaled, int flip) {             /* the ball in the hands of somebody in a costume; 1 = not to be drawn */
    int dx, dy, k, s = scaled ? (int32_t)R(1) : 256; if (!art_costumes || !(k = art_ball_moved(R(0), R(5), &dx, &dy))) return 0;
    if (k == 2) return 1;
    R(2) += (uint32_t)((flip ? -dx : dx) * s / 256); R(3) += (uint32_t)(dy * s / 256); return 0;
}
#define PICTURE(f, scaled) void f(void) { \
    int s = scaled ? (int)RD32(G(0xb5830u)) : 256; if (drawing) R(2) += (uint32_t)(small_one(s, (int32_t)R(2)) - dx); \
    if (ball(scaled, 1)) { RET(scaled ? 12 : 0); return; } \
    if (art_costumes) { int xs = 256, x = (int32_t)R(2), y = (int32_t)R(3); if (scaled) { xs = (int32_t)R(1); x -= ((int)RD16(R(0)) + (int32_t)RD32(R(4) + 8)) * xs / 256; y += (int32_t)RD32(R(4) + 12) * xs / 256; } \
        if (dressed(R(0), x, y, xs, 1, s)) { RET(scaled ? 12 : 0); return; } } \
    if (drawing && own_colours && outlines_on && s > 80 && a_player()) outlined(f##_orig); else f##_orig(); }
/* the ones that draw a picture as it is, or larger and smaller: here the ball and the crowd may be a console's. EDX, EBX = where; ECX and the
 * first word on the stack = how wide and high, of 256; the next two: how much further, before that */
#define PLAIN(f, scaled) static void f##_game(void) { f##_orig(); } \
void f(void) { \
    int s = scaled ? (int)RD32(G(0xb5830u)) : 256, xs = 256, ys = 256, x, y; if (drawing) R(2) += (uint32_t)(small_one(s, (int32_t)R(2)) - dx); \
    if (!drawing && xs == 256 && !scaled) ship_drawn(R(0), (int32_t)R(2), (int32_t)R(3)); \
    if (ball(scaled, 0)) { RET(scaled ? 12 : 0); return; } \
    if (art_wanted || art_costumes) { x = (int32_t)R(2); y = (int32_t)R(3); if (scaled) { xs = (int32_t)R(1); ys = (int32_t)RD32(R(4) + 4); x += (int32_t)RD32(R(4) + 8) * xs / 256; y += (int32_t)RD32(R(4) + 12) * ys / 256; } \
        if (dressed(R(0), x, y, xs, 0, s)) { RET(scaled ? 12 : 0); return; } \
        if (xs > 16 && ys > 16 && art_turned(R(0), x, y, xs, ys)) { if (outlines_on) outlined(art_draw_turned); else art_draw_turned(); RET(scaled ? 12 : 0); return; } \
        if (xs > 16 && ys > 16 && art_sprite(R(0), x, y, xs, ys)) { RET(scaled ? 12 : 0); return; } } \
    if (drawing && own_colours && outlines_on && s > 80 && a_player()) outlined(f##_game); else f##_orig(); }
#define SHADOW(f, scaled, flip, n) void f(void) { int s = scaled ? (int)RD32(G(0xb5830u)) : 256; if (drawing && art_no_shadow(R(0))) { RET(n); return; } if (drawing) R(2) += (uint32_t)(small_one(s, (int32_t)R(2)) - dx); \
    if (art_costumes) { int xs = 256, x = (int32_t)R(2), y = (int32_t)R(3); if (scaled) { xs = (int32_t)R(1); x += (flip ? -((int)RD16(R(0)) + (int32_t)RD32(R(4) + 8)) : (int32_t)RD32(R(4) + 8)) * xs / 256; y += (int32_t)RD32(R(4) + 12) * xs / 256; } \
        if (art_costume_shadow(R(0), x, y, xs, flip)) { RET(n); return; } } \
    f##_orig(); }
MOVED(F_0002718c) MOVED(F_00026be8) MOVED(F_00026d38)
PLAIN(F_00027fd0, 0) PICTURE(F_00028398, 0) SHADOW(F_000280dc, 0, 0, 0) SHADOW(F_00028230, 0, 1, 0)
PLAIN(F_0002761c, 1) PICTURE(F_00027870, 1) SHADOW(F_00027ad0, 1, 0, 12) SHADOW(F_00027d34, 1, 1, 12)
/* The mark under a person's player (x in EAX, colour in EBX) has another colour than their controller on Select Team, which
 * is cyan, red, yellow or green (F_0002d47c in overrides.c): give it that one. */
const uint8_t player_colour[5][3] = {{0}, {65, 180, 164}, {238, 90, 90}, {238, 246, 49}, {57, 246, 65}};
static int player_of(uint32_t colour) {             /* 1 to 4 */
    static const uint32_t device[6] = {0x14e7fcu, 0x14e7f8u, 0x14e7e8u, 0x14e7f4u, 0x14e7e4u, 0x14e7ecu};       /* pads 1 to 4, both keyboards */
    int i;
    for (i = 0; i < 6; i++) if (colour == RD32(G(device[i]))) return 1 + (player_number(i < 4 ? i + 1 : i + 2) & 3);
    return 0;
}
static uint32_t mark(uint32_t colour) { static const uint32_t own[4] = {0x14e7fcu, 0x14e7e4u, 0x14e7f4u, 0x14e7e8u}; int p = player_of(colour); return p ? RD32(G(own[p - 1])) : colour; }
/* What one sees through, as on the PlayStation: the shot clock's flag, and the mark under the player who has the ball. The game's
 * picture has 256 colours, so these pixels are put aside while it draws, and mixed in at the end. */
static uint8_t glass[200 * WIDE_W], glass_set[200 * WIDE_W];     /* a colour over the wide picture's pixel, and how much of it, of 256 */
static uint32_t glass_rgb[200 * WIDE_W];            /* that colour exactly, or 0 */
static uint8_t marked[64000];                       /* a mark is drawn there, by this player: its exact colour comes at the end */
static uint8_t under[64000], filled[64000], fill[64000];          /* the picture being drawn: what is below a mark's inside, and its colour */
static uint8_t flag[64000], flag_set[64000]; static int flags;    /* the game's own picture: the flag */
/* The DOS game marks a person's player with a diamond. The PlayStation has an oval of 36 x 21, empty, or full for the one with the ball. */
static void oval(int cx, int cy, uint8_t colour, int full, int player) {
    static const uint8_t half[11] = {18, 18, 18, 17, 17, 16, 15, 14, 12, 9, 6}; uint32_t to = RD32(G(0x138704u)) & MEM_MASK; int j, i;
    for (j = -10; j <= 10; j++) { int w = half[abs(j)], in = abs(j) == 10 ? 0 : half[abs(j) + 1] - 1, y = cy + j; if (y < 0 || y >= 200) continue; if (in > w - 2) in = w - 2;
        for (i = -w; i < w; i++) { int x = cx + i, at = y * 320 + x, edge = i < -in || i >= in; if (x < 0 || x >= 320 || (!edge && !full)) continue;
            if (!edge && !filled[at]) { under[at] = M[to + (uint32_t)at]; filled[at] = 1; } else if (edge) filled[at] = 0;
            fill[at] = M[to + (uint32_t)at] = colour; marked[at] = (uint8_t)player; } }
    for (j = cy - 10; j <= cy + 10; j++) if (j >= 0 && j < 200) touch(to + (uint32_t)(j * 320), 320);
}
static uint32_t colour_of(int player) { const uint8_t *c = player_colour[player]; return 0xff000000u | (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2]; }
uint32_t mark_colour(int device) {
    static const uint32_t at[7] = {0x14e7fcu, 0x14e7f8u, 0x14e7e8u, 0x14e7f4u, 0, 0x14e7e4u, 0x14e7ecu}; int p;
    if (device < 1 || device > 7 || device == 5) return 0;
    p = player_of(RD32(G(at[device - 1]))); return p ? colour_of(p) : 0;
}
void F_000235d0(void) {
    int player = drawing && own_colours ? player_of(R(3)) : 0;
    if (drawing) { R(0) -= (uint32_t)dx; if (own_colours) R(3) = mark(R(3)); }
    if (drawing && own_colours && enhance_use[0]) {
        int x = (int32_t)R(0) + 3, y = (int32_t)R(2) - 1; uint32_t from = RD32(R(4)) - G(0);
        if (x >= -14 && x < 334) {                  /* else at the edge, an arrow */
            int ball = from > 0x24a00u && from < 0x24d00u && RD16(G(0x14e834u)) == 1 && RD16(G(0x151818u)) == (RD16(G(0x150678u) + RD32(R(4) + 4 + 0x1d4)) & 255);      /* the last one with the ball, and whether they have it now; the player's number is first in their record, and where that is, in the caller's memory */
            oval(x, y > 192 ? 192 : y, (uint8_t)R(3), ball, player); R(0) = 0; RET(0); return;
        }
    }
    if ((int32_t)R(2) > 195) R(2) = 195;           /* further down the game draws the lower half of the arrow only */
    if (player && enhance_use[0]) {                 /* the arrow at the edge: what it changes there is its own */
        static uint8_t was[64000]; uint32_t to = RD32(G(0x138704u)) & MEM_MASK; int y = (int32_t)R(2), at, end, c = (int)(R(3) & 255); y = y < 24 ? 0 : y > 176 ? 152 : y - 24; at = y * 320; end = at + 48 * 320;
        memcpy(was + at, M + to + at, (size_t)(end - at)); F_000235d0_orig(); for (; at < end; at++) if (M[to + (uint32_t)at] == c && was[at] != c) { marked[at] = (uint8_t)player; fill[at] = (uint8_t)c; filled[at] = 0; } return;
    }
    F_000235d0_orig();
}
/* a picture in front of the match; from 0x2939c it is the ray gun with the shot clock's flag: the gun is its right 33 pixels */
void F_00026918(void) {
    uint32_t e = R(0), to = RD32(G(0x138704u)) & MEM_MASK; int x0 = (int32_t)R(2), y0 = (int32_t)R(3), w = RD16(e) - 33, h = RD16(e + 2), x, y, mine = !drawing && enhance_use[0], is = RD32(R(4)) == G(0x2939cu) && mine; uint32_t from = RD32(R(4)) - G(0);
    static uint8_t was[64000]; if (is) memcpy(was, M + to, 64000);
    F_00026918_orig();
    if (mine) art_front(e, x0, y0, from);
    if (!drawing && from == 0x298aau) for (x = 0; x < 8; x++) rt_poll();      /* a sign: the game draws it and copies the screen again and again until its time is over. Fewer times will do */
    if (is) for (y = y0 < 0 ? 0 : y0; y < y0 + h && y < 200; y++) for (x = x0 < 0 ? 0 : x0; x < x0 + w && x < 320; x++) {
        int at = y * 320 + x, c = M[to + (uint32_t)at], r = vga_dac[c * 3], g = vga_dac[c * 3 + 1], b = vga_dac[c * 3 + 2];
        if (c != was[at] && g < 12 && b < 12 && (r > 24 || r < 8)) { flag[at] = (uint8_t)c; flag_set[at] = 1; flags = 1; }
    }
}

void F_00026a7c(void) {                             /* a face. The caller has the player's record, and in it the device they play with */
    uint32_t e = R(0), from = RD32(R(4)) - G(0), who = from == 0x290e2u ? RD32(R(4) + 4 + 0x30) : from == 0x2925du ? RD32(R(4) + 4 + 0x2c) : 0; int x = (int32_t)R(2), y = (int32_t)R(3), device = who > 0x1000 && who < MEM_SIZE - 0x200 ? (int)RD16(who + 0xcc) : 0;
    F_00026a7c_orig(); if (!drawing && enhance_use[0]) art_portrait(e, x, y, device); if (!drawing && !(enhance_use[0] && sprites_there)) art_head(e, x, y);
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

static uint32_t art[200 * WIDE_W], front[200 * WIDE_W]; static uint8_t dim[200 * WIDE_W];       /* the consoles' colours over a pixel of the wide picture: in the match, and in front of it; a shadow there */
static uint8_t made[200 * WIDE_W], shown[64000]; static int have;        /* the wide picture, and the plain one it goes with */
static int only_court;                              /* 1 = nothing but the place itself */
static const Court *known_court(int floor, uint32_t at); static const uint8_t *full_palette(void);
static void part(int moved) {                       /* the court from `moved` pixels right of the screen's left edge */
    memset(filled, 0, sizeof filled); memset(marked, 0, sizeof marked); memset(soft_on, 0, sizeof soft_on); art_part(); dx = moved; memset(M + (RD32(G(0x138704u)) & MEM_MASK), 0, 64000); touch(RD32(G(0x138704u)), 64000);
    if (!RD32(G(0x138738u))) { uint32_t s = RD32(G(0x138ec8u)); R(0) = s; R(2) = (uint32_t)-CAMX; R(3) = (uint32_t)(CAMY - (int)RD16(s + 2)); FN(F_0002718c, 0x1784e);
        if (own_colours && enhance_use[0] && courts_there) {    /* where the console's court has something instead of black: a number of its own, or black parts of people there would be taken for it */
            const Court *c = known_court(0, s); const uint8_t *pal = full_palette(); int x, y, i, near_ = 0, best = 999; uint32_t to = RD32(G(0x138704u)) & MEM_MASK; int top = CAMY - (int)RD16(s + 2);
            if (c && c->filled && pal) { for (i = 1; i < 255; i++) { int d = abs(pal[3 * i] - 9) + abs(pal[3 * i + 1] - 9) + abs(pal[3 * i + 2] - 9); if (d < best) { best = d; near_ = i; } }
                for (y = top + c->filled; y < top + c->filled_to; y++) if (y >= 0 && y < 200) for (x = 0; x < 320; x++) { uint8_t *p = M + to + (uint32_t)(y * 320 + x); if (pal[3 * *p] + pal[3 * *p + 1] + pal[3 * *p + 2] < 6) *p = (uint8_t)near_; } }
        } }
    floor_moved();
    if (only_court) return;
    if (RD32(G(0x138738u))) FN(F_00025f38, 0x178a6); else { FN(F_00029438, 0x17892); FN(F_00025ffc, 0x1789f); }
    FN(F_00023af8, 0x178b7);
}
static void half_of(uint8_t *to, int x0, int x1, int moved, const uint8_t *b) {      /* the wide picture's columns x0 to x1, out of the part that begins at `moved` */
    int x, y; part(moved);
    for (y = 0; y < 200; y++) for (x = x0; x < x1; x++) { int at = y * 320 + x - x0 + (x0 ? x0 - (ww - 320) : 0), o = y * ww + x;
        to[o] = b[at]; if (to == made && filled[at] && b[at] == fill[at]) { to[o] = under[at]; glass[o] = fill[at]; glass_set[o] = 128; glass_rgb[o] = marked[at] && enhance_use[0] ? colour_of(marked[at]) : 0; }
        if (to == made) { art[o] = art_colour(at, b[at]); dim[o] = (uint8_t)art_shade(at, b[at]); if (marked[at] && !filled[at] && b[at] == fill[at] && enhance_use[0]) { art[o] = colour_of(marked[at]); dim[o] = 0; } }
        if (to == made && soft_on[at] && b[at] == soft[at]) { glass[o] = darkest; glass_set[o] = SOFT; glass_rgb[o] = 0; } }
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
static uint8_t seen[768], settled_pal[768]; static int still, settled; static unsigned palettes;                 /* the palette when it last stood still: not in a fade */
static void watch_palette(void) {
    if (memcmp(seen, vga_dac, 768)) { memcpy(seen, vga_dac, 768); still = 0; return; }
    if (++still >= 8) { int i, sum, low = 999; if (!settled || memcmp(settled_pal, seen, 768)) { palettes++; memcpy(settled_pal, seen, 768); } settled = 1; for (i = 1; i < 255; i++) if ((sum = seen[i * 3] + seen[i * 3 + 1] + seen[i * 3 + 2]) < low) { low = sum; darkest = (uint8_t)i; } }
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
#define IN_FRONT(x, y) ((y) * ww + (x) + ((y) < 174 && !front_corner[(y) * 320 + (x)] ? (ww - 320) / 2 : (x) < 160 ? 0 : ww - 320))
static void widen_(void) {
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
    art_palette(full_palette(), palettes); art_wanted = enhance_use[0]; art_costumes = costumes_worn(); whole(made, left, b); art_wanted = art_costumes = 0;
    if (courts_there && enhance_use[0]) { cpu = was; put_back(); only_court = 1; whole(bare, left, b); only_court = 0; cpu = was; put_back(); colour_court(left); }
    drawing = rt_no_time = 0; put_back(); cpu = was; changed = snap_regions_back(regions);
    /* over the court: the faces, the scoreboard and the shot clock go to the sides, the rest stays in the middle */
    {
      memset(front, 0, sizeof front);
      for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) if (front_colour[y * 320 + x]) front[IN_FRONT(x, y)] = front_colour[y * 320 + x];
      for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) if (over[y * 320 + x] && !front_hidden[y * 320 + x]) { int at = IN_FRONT(x, y); if (flags && flag_set[y * 320 + x] && flag[y * 320 + x] == shown[y * 320 + x]) { glass[at] = shown[y * 320 + x]; glass_set[at] = 128; glass_rgb[at] = 0; continue; } glass_set[at] = 0; made[at] = shown[y * 320 + x]; court[at] = 0; art[at] = 0; dim[at] = 0; }
      if (rt_cfg.verbose) fprintf(stderr, "[wide] camera %d,%d from %d (%d to %d), %d pixels over the court; regions changed %x\n", CAMX, CAMY, left, lo, hi, n, (unsigned)changed);
      have = n < 32000; if (flags) memset(flag_set, 0, sizeof flag_set); flags = 0; }
}
static void widen(void) { widen_(); art_front_done(); }
void F_00028698(void) { if ((wide_on || enhance_use[0] || outlines_on || costumes_worn()) && RD32(R(4)) == G(0x178e3u)) widen(); else if (RD32(R(4)) == G(0x178e3u)) have = 0; F_00028698_orig(); }

/* When the game pauses it makes room for its menu's colours: every pixel gets another number, and the palette is a darker one. What each number
 * became is seen by comparing the screen with the picture as it was; k: how much darker it is. 0 = nothing of the kind. */
static uint8_t unsure[256]; static int menu[4];      /* for colours that are rare in the picture; where the menu's panel is: left, right, top, bottom */
#define IN_MENU(x, y, more) ((x) >= menu[0] - (more) && (x) <= menu[1] + (more) && (y) >= menu[2] - (more) && (y) <= menu[3] + (more))
#define YELLOW(a) (vga_dac[3 * (a)] > 26 && vga_dac[3 * (a) + 1] > 26 && vga_dac[3 * (a) + 2] < 9 && abs(vga_dac[3 * (a)] - vga_dac[3 * (a) + 1]) < 9)      /* the menu's pointer */
#define BY_POINTER(x, y) ((x) >= menu[0] - 44 && (x) < menu[0] + 24 && (y) >= menu[2] - 6 && (y) < menu[3] + 6)
static int renumbered(const uint8_t *v, const uint8_t *full, uint8_t *to, int *k) {
    static int votes[256][256], much[256], row[200], col[320]; int i, a, b, c, d, x, y, panel = 0, moved = 0; int64_t now[3] = {0}, then[3] = {1, 1, 1};
    if (!full || !memcmp(full, vga_dac, 768)) return 0;
    memset(much, 0, sizeof much); memset(row, 0, sizeof row); memset(col, 0, sizeof col); menu[0] = 320; menu[1] = -1; menu[2] = 200; menu[3] = -1;
    for (y = 60; y < 190; y++) for (x = 60; x < 260; x++) much[v[y * 320 + x]]++;
    for (a = 1; a < 256; a++) if (much[a] > much[panel]) panel = a;
    for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) if (v[y * 320 + x] == panel) { row[y]++; col[x]++; }
    for (x = 0; x < 320; x++) if (col[x] > 40) { if (x < menu[0]) menu[0] = x; menu[1] = x; }
    for (y = 0; y < 200; y++) if (row[y] > 40) { if (y < menu[2]) menu[2] = y; menu[3] = y; }
    memset(votes, 0, sizeof votes); for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) { int at = y * 320 + x; if (!IN_MENU(x, y, 12) && !YELLOW(v[at])) votes[front_on[at] ? front_is[at] : shown[at]][v[at]]++; }       /* the scoreboard comes down when it pauses, after the picture was put together: match_art.c knows where */
    for (a = 0; a < 256; a++) {
        int all = 0, most = 0; for (b = 0; b < 256; b++) { all += votes[a][b]; if (votes[a][b] > votes[a][most]) most = b; }
        to[a] = (uint8_t)a; unsure[a] = !all || votes[a][most] * 2 < all; if (unsure[a]) continue;
        to[a] = (uint8_t)most; moved += most != a; for (c = 0; c < 3; c++) { now[c] += (int64_t)vga_dac[3 * most + c] * all; then[c] += (int64_t)full[3 * a + c] * all; }
    }
    if (moved < 4 && (menu[1] - menu[0] < 150 || menu[3] - menu[2] < 70)) return 0;      /* only darker, and no menu */
    for (c = 0; c < 3; c++) { k[c] = (int)(now[c] * 256 / then[c]); if (k[c] > 256) k[c] = 256; }
    for (a = 0; a < 256; a++) if (unsure[a]) {
        int best = 1 << 30; for (b = 0; b < 256; b++) { for (c = d = 0; c < 3; c++) { int e = vga_dac[3 * b + c] - full[3 * a + c] * k[c] / 256; d += e * e; } if (d < best) { best = d; to[a] = (uint8_t)b; } }
    }
    for (i = 0; i < 12 && menu[1] > 0; i++) {       /* the panel has a border */
        int n[4] = {0}; for (y = menu[2]; y <= menu[3]; y++) { int at = y * 320; x = menu[0] - 1; n[0] += x >= 0 && v[at + x] != to[shown[at + x]]; x = menu[1] + 1; n[1] += x < 320 && v[at + x] != to[shown[at + x]]; }
        for (x = menu[0]; x <= menu[1]; x++) { y = menu[2] - 1; n[2] += y >= 0 && v[y * 320 + x] != to[shown[y * 320 + x]]; y = menu[3] + 1; n[3] += y < 200 && v[y * 320 + x] != to[shown[y * 320 + x]]; }
        if (n[0] * 3 > (menu[3] - menu[2]) * 2) menu[0]--; if (n[1] * 3 > (menu[3] - menu[2]) * 2) menu[1]++; if (n[2] * 3 > (menu[1] - menu[0]) * 2) menu[2]--; if (n[3] * 3 > (menu[1] - menu[0]) * 2) menu[3]++;
    }
    return 1;
}
/* The menu's pointer is the ray gun, all in yellow on DOS, in its colours on the PlayStation. The yellow one is found and taken out (behind it is the match, or
 * the menu, which looks the same further on), and the other is put with the end of its barrel where the yellow one's was. */
static struct { const uint8_t *px, *pal; int w, h, x, y, tip; } gun;       /* x, y: where the end of the barrel goes; tip: its row in px */
static void take_pointer(const uint8_t *v, const uint8_t *to, uint8_t *p, uint8_t *covered) {
    static uint16_t below[200][40], todo[64000]; static uint8_t part_of[64000]; static int kept_at[2]; uint8_t gap_plain;
    int i, x, y, n = 0, x0 = 320, x1 = -1, y0 = 200, y1 = -1, sum = 0, many = 0, gap, off = (ww - 320) / 2;
    gun.px = sprites_picture("pt", 0, &gun.w, &gun.h, &gun.pal); if (!gun.px || menu[1] < 0) { gun.px = NULL; return; }
    /* the largest piece in yellow: a player who stands beside the menu may have some too */
    memset(part_of, 0, sizeof part_of); for (y = menu[2] < 6 ? 0 : menu[2] - 6; y < 200 && y < menu[3] + 6; y++) for (x = menu[0] < 44 ? 0 : menu[0] - 44; x < menu[0] + 24; x++) { int at = y * 320 + x; part_of[at] = v[at] != to[shown[at]] && YELLOW(v[at]); }
    for (i = 0; i < 64000; i++) if (part_of[i] == 1) {
        int a = 0, b = 1, X0 = 320, X1 = -1, Y0 = 200, Y1 = -1; todo[0] = (uint16_t)i; part_of[i] = 2;
        while (a < b) { int at = todo[a++], u, w_; x = at % 320; y = at / 320; if (x < X0) X0 = x; if (x > X1) X1 = x; if (y < Y0) Y0 = y; if (y > Y1) Y1 = y;
            for (w_ = -1; w_ <= 1; w_++) for (u = -1; u <= 1; u++) if (x + u >= 0 && x + u < 320 && y + w_ >= 0 && y + w_ < 200 && part_of[at + w_ * 320 + u] == 1) { part_of[at + w_ * 320 + u] = 2; todo[b++] = (uint16_t)(at + w_ * 320 + u); } }
        if (b > n && Y1 - Y0 <= 45) { n = b; x0 = X0; x1 = X1; y0 = Y0; y1 = Y1; }
    }
    if (rt_cfg.verbose) fprintf(stderr, "[wide] the menu's pointer: %d pixels, %d to %d, %d to %d; menu %d to %d, %d to %d\n", n, x0, x1, y0, y1, menu[0], menu[1], menu[2], menu[3]);
    if (n < 150) { gun.px = NULL; return; }
    for (y = y0; y <= y1; y++) for (x = x1 - 2; x <= x1; x++) if (YELLOW(v[y * 320 + x])) { sum += y; many++; }
    gun.x = x1; gun.y = (sum + many / 2) / many;
    for (sum = many = 0, x = gun.w - 1; x >= 0 && !many; x--) for (y = 0; y < gun.h; y++) if (gun.px[y * gun.w + x]) { sum += y; many++; }
    if (!many) { gun.px = NULL; return; }
    gun.tip = sum / many; gun.x -= x + 1 + 8;           /* from now on: where its left edge goes */
    x0 = x0 < 3 ? 0 : x0 - 3; x1 += 2; y0 = y0 < 3 ? 0 : y0 - 3; y1 = y1 > 196 ? 199 : y1 + 3; gap = menu[2] + 37; if (gap >= y0 && gap <= y1) gap = menu[2] + 73;
    gap_plain = v[gap * 320 + menu[0] + 13];
    if (kept_at[0] != menu[0] || kept_at[1] != menu[2]) { memset(below, 0, sizeof below); kept_at[0] = menu[0]; kept_at[1] = menu[2]; }
    for (y = menu[2]; y <= menu[3] && y < 200; y++) if (y < y0 || y > y1) for (x = 13; x < 40; x++) below[y][x] = (uint16_t)(v[y * 320 + menu[0] + x] + 1);        /* the letters, wherever the pointer is not */
    for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++) {
        int o = y * ww + x + off; if (!IN_MENU(x, y, 0)) { covered[o] = 0; p[o] = made[o]; } else if (x < menu[0] + 13) { int in = x - menu[0], d = y - menu[2], u = menu[3] - y; p[o] = v[(d < 9 && in >= d) || (u < 9 && in >= u) ? y * 320 + x + 60 : gap * 320 + x]; }
        else if (x - menu[0] < 40) p[o] = y - menu[2] < 10 || menu[3] - y < 10 ? v[y * 320 + x + 60] : below[y][x - menu[0]] && kept_at[0] == menu[0] && kept_at[1] == menu[2] ? below[y][x - menu[0]] - 1u : gap_plain;     /* the end of its barrel is over the first letter: as it was without */      /* its frame meets at an angle */
    }
}
static void put_pointer(uint32_t *out) {            /* 240 lines there, 200 here */
    int x, y, k; for (y = 0; y < 200; y++) for (x = 0; x < gun.w; x++) {
        float from = (float)(y - gun.y) * 1.2f + (float)gun.tip - 0.1f, end = from + 1.2f, all = 0, c[3] = {0}; int X = gun.x + x + (ww - 320) / 2, r; if (end <= 0 || from >= (float)gun.h || X < 0 || X >= ww) continue;
        for (r = from < 0 ? 0 : (int)from; r < gun.h && (float)r < end; r++) { float part_ = ((float)(r + 1) < end ? (float)(r + 1) : end) - ((float)r > from ? (float)r : from); const uint8_t *q; if (part_ <= 0 || !gun.px[r * gun.w + x]) continue; q = gun.pal + 3 * gun.px[r * gun.w + x]; all += part_; for (k = 0; k < 3; k++) c[k] += part_ * (float)q[k]; }
        if (all > 0) { uint32_t was = out[y * ww + X], q = 0xff000000u; for (k = 0; k < 3; k++) q |= (uint32_t)((c[k] + (1.2f - all > 0 ? 1.2f - all : 0) * (float)(was >> (16 - 8 * k) & 255)) / (all > 1.2f ? all : 1.2f)) << (16 - 8 * k); out[y * ww + X] = q; }
    }
}
int wide_picture(uint32_t *out) {
    static uint8_t p[200 * WIDE_W], covered[200 * WIDE_W]; const uint8_t *full = full_palette(); uint32_t pal[256]; const uint8_t *v = M + VGA_BASE; int i, x, y, same = 0, k[3] = {256, 256, 256}, sign, other; uint8_t to[256]; const uint8_t *sign_on; const uint32_t *sign_colour;
    if (!have || vga_mode != 0x13) return 0;
    for (i = 0; i < 256; i++) to[i] = (uint8_t)i;
    other = input_can_pause() && memcmp(v, shown, 64000) && renumbered(v, full, to, k);      /* not after the match: "Good Job" and the credits are no pause menu */
    for (i = 0; i < 64000; i += 7) same += v[i] == to[shown[i]];
    if (same < 64000 / 7 / 2) return 0;                      /* something else is on the screen */
    sign = enhance_use[0] && art_sign(v, &sign_on, &sign_colour);
    memcpy(p, made, (size_t)(200 * ww)); memset(covered, 0, sizeof covered);
    if (same < 64000 / 7 + 1) for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) if (other && IN_MENU(x, y, 0) ? 1 : other && front_on[y * 320 + x] ? 0 : v[y * 320 + x] != to[shown[y * 320 + x]] && !(other && unsure[shown[y * 320 + x]] && !(BY_POINTER(x, y) && YELLOW(v[y * 320 + x]))) && !(sign && sign_on[y * 320 + x])) { int at = y * ww + x + (ww - 320) / 2; p[at] = v[y * 320 + x]; covered[at] = 1; }
    if (other && rt_cfg.verbose) { int n = 0; for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) n += covered[y * ww + x + (ww - 320) / 2] && !IN_MENU(x, y, 0) && !BY_POINTER(x, y) && !front_corner[y * 320 + x]; fprintf(stderr, "[wide] paused: %d pixels not accounted for\n", n); }
    if (other) for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) if (front_on[y * 320 + x] && !front_hidden[y * 320 + x] && (ww > 320 || !IN_MENU(x, y, 0))) { int at = IN_FRONT(x, y); p[at] = to[front_is[y * 320 + x]]; covered[at] = 1; }
    gun.px = NULL; if (other && enhance_use[0]) take_pointer(v, to, p, covered);
    for (i = 0; i < 256; i++) pal[i] = 0xff000000u | (uint32_t)(vga_dac[i * 3] * 255 / 63) << 16 | (uint32_t)(vga_dac[i * 3 + 1] * 255 / 63) << 8 | (uint32_t)(vga_dac[i * 3 + 2] * 255 / 63);
    if (!full) { int c; for (c = 0; c < 3; c++) { int n = 0; for (i = 0; i < 256; i++) n += vga_dac[3 * i + c]; k[c] = n > 5120 ? 256 : n / 20; } }      /* the first fade: about */
    if (full && !other) {                                   /* as light or dark as the game has it now */
        int now[3] = {0}, then[3] = {1, 1, 1}, c; for (i = 0; i < 768; i++) { now[i % 3] += vga_dac[i]; then[i % 3] += full[i]; }
        for (c = 0; c < 3; c++) { k[c] = now[c] * 256 / then[c]; if (k[c] > 250) k[c] = 256; }
    }
    if (have_court && full) {
        for (i = 0; i < 200 * ww; i++) { uint32_t v = court[i];
            if (!v || covered[i] || p[i] != bare[i]) out[i] = pal[covered[i] ? p[i] : to[p[i]]];
            else out[i] = 0xff000000u | (v >> 16 & 255) * (uint32_t)k[0] >> 8 << 16 | ((v >> 8 & 255) * (uint32_t)k[1] >> 8) << 8 | (v & 255) * (uint32_t)k[2] >> 8; }
    } else
    for (i = 0; i < 200 * ww; i++) out[i] = pal[covered[i] ? p[i] : to[p[i]]];
#define LIT(v) (0xff000000u | (v >> 16 & 255) * (uint32_t)k[0] >> 8 << 16 | ((v >> 8 & 255) * (uint32_t)k[1] >> 8) << 8 | (v & 255) * (uint32_t)k[2] >> 8)
    for (i = 0; i < 200 * ww; i++) if (!covered[i]) {
        if (art[i]) out[i] = LIT(art[i]);
        if (dim[i]) { uint32_t a = out[i]; out[i] = shadows_solid ? 0xff0a0a0au : 0xff000000u | (a >> 16 & 255) * SHADOW_LEFT / 100 << 16 | (a >> 8 & 255) * SHADOW_LEFT / 100 << 8 | (a & 255) * SHADOW_LEFT / 100; }
    }
    for (i = 0; i < 200 * ww; i++) if (glass_set[i] && !covered[i]) { uint32_t a = out[i], b = glass_rgb[i] ? LIT(glass_rgb[i]) : pal[to[glass[i]]], n = glass_set[i], m = 256 - n; out[i] = 0xff000000u | (((a & 0xff00ffu) * m + (b & 0xff00ffu) * n) >> 8 & 0xff00ffu) | (((a & 0xff00u) * m + (b & 0xff00u) * n) >> 8 & 0xff00u); }
    for (i = 0; i < 200 * ww; i++) if (front[i] && !covered[i]) { uint32_t a = out[i], b = LIT(front[i]); out[i] = front[i] >> 24 == 255 ? b : 0xff000000u | (((a & 0xfefefeu) >> 1) + ((b & 0xfefefeu) >> 1)); }
    if (other) for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) if (front_colour[y * 320 + x] && (ww > 320 || !IN_MENU(x, y, 0))) out[IN_FRONT(x, y)] = LIT(front_colour[y * 320 + x]);
    if (sign) for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) if (sign_colour[y * 320 + x]) out[y * ww + x + (ww - 320) / 2] = LIT(sign_colour[y * 320 + x]);
    if (other && enhance_use[0] && menu[1] > 0) for (y = menu[2]; y <= menu[3]; y++) for (x = menu[0]; x <= menu[1]; x++) if (x >= 0 && x < 320 && y >= 0 && y < 200) {     /* the panel: purple, as our own menu, instead of green */
        static const int purple[3] = {52, 24, 82}; uint32_t *o = &out[y * ww + x + (ww - 320) / 2]; int c[3] = {(int)(*o >> 16 & 255), (int)(*o >> 8 & 255), (int)(*o & 255)}, i_, in = x > menu[0] + 7 && x < menu[1] - 7 && y > menu[2] + 8 && y < menu[3] - 8, white = c[2] < 26 ? 0 : c[2] > 214 ? 256 : (c[2] - 26) * 256 / 188;
        if (c[0] > 90 && c[2] < 60) continue;       /* the pointer */
        if (!in && !(c[1] > c[0] + 3 && c[1] > c[2] + 3) && c[0] + c[1] + c[2] > 40) continue;
        *o = 0xff000000u; for (i_ = 0; i_ < 3; i_++) { int q = in && (c[1] <= 64 || c[0] > 60) ? (purple[i_] * (256 - white) + 222 * white) / 256 : purple[i_] * c[1] / 54; *o |= (uint32_t)(q > 255 ? 255 : q) << (16 - 8 * i_); }
    }
    if (gun.px) put_pointer(out);
    return ww;
}
