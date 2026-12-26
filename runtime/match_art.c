#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "recomp_sj.h"
#include "rt.h"
#include "sprites.h"
#include "match_art.h"
#include "costumes.h"
#define MAIN 4                                      /* files of sprites.inc: main.csf, and what is in front of a match */
#define FRONT 8
enum {BOARD, LEFT_GUN, RIGHT_GUN, GUN_NUMBERS, SIGNS, FACES};
#define REFEREE 36                                  /* sets of main.csf. In a match the game has the players' at 0 to 11, then these */
#define BALL 37
#define CROWD 38
int art_wanted, art_costumes;
static const uint8_t *colours; static unsigned version;
void art_palette(const uint8_t *pal, unsigned number) { colours = pal; version = number; }

/* --- in the court. A picture goes into the game's 256 colours with the nearest of them, and its true colours are kept beside: where the
 * pixel is still the same at the end, nothing was drawn over it. */
static uint32_t tint[64000]; static uint8_t tinted[64000], shaded_[64000], shade_on[64000];
void art_part(void) { memset(tint, 0, sizeof tint); memset(shade_on, 0, sizeof shade_on); }
uint32_t art_colour(int at, uint8_t now) { return tint[at] && tinted[at] == now ? tint[at] : 0; }
int art_shade(int at, uint8_t now) { return shade_on[at] && shaded_[at] == now; }
static const uint8_t *nearest(const uint8_t *pal) {
    static struct { const uint8_t *pal; unsigned version; uint8_t to[256]; } known[24]; static int turn; int i, j, k = 0;
    for (i = 0; i < 24; i++) if (known[i].pal == pal && known[i].version == version) return known[i].to;
    k = turn++ % 24; known[k].pal = pal; known[k].version = version;
    for (i = 0; i < 256; i++) { long best = 1L << 30; for (j = 1; j < 255; j++) { long r = pal[3 * i] - colours[3 * j] * 255 / 63, g = pal[3 * i + 1] - colours[3 * j + 1] * 255 / 63, b = pal[3 * i + 2] - colours[3 * j + 2] * 255 / 63, d = 3 * r * r + 4 * g * g + 2 * b * b; if (d < best) { best = d; known[k].to[i] = (uint8_t)j; } } }
    return known[k].to;
}
static uint32_t rgb(const uint8_t *c) { return 0xff000000u | (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2]; }
static int which(uint32_t e, int *frame) { *frame = (int)RD32(e - 12) - 1; if (*frame < 0) *frame = 0; return (int)RD32(e - 8) + REFEREE - 12; }       /* 0x238f8 keeps the unpacked pictures: time, picture, set, 4 bytes, then e */
int art_no_shadow(uint32_t e) { int f; return art_wanted && which(e, &f) == REFEREE; }

/* The referee's shadow. The consoles have one in the pictures where he walks: dots, below his feet. Elsewhere, and without the PlayStation disc: an oval. */
#define EDGE 16
#define SIDE 128
static void referee(uint32_t e, int x, int y, int xs, int ys, int frame, int turned) {
    static uint8_t dot[SIDE][SIDE], dark[SIDE][SIDE]; int w = (int)RD16(e), h = (int)RD16(e + 2), i, j, n = 0, sw, sh, dx, dy, low = -1, from = 999, to = -1; const uint8_t *pal, *s; uint32_t px = RD32(e + 8), row = RD32(G(0xb5838u)), out = RD32(G(0x138704u)) & MEM_MASK;
    memset(dot, 0, sizeof dot); memset(dark, 0, sizeof dark); if (w > SIDE - 2 * EDGE || h > SIDE - 2 * EDGE || px < 0x1000 || row < 1 || row > 640) return;
    s = sprites_twin(MAIN, REFEREE, frame, &sw, &sh, &dx, &dy, &pal);
    if (s && dx > -EDGE && dy > -EDGE && dx + sw < SIDE - EDGE && dy + sh < SIDE - EDGE) {
#define ON(I, J) ((I) >= 0 && (J) >= 0 && (I) < sw && (J) < sh && s[(J) * sw + (I)])
        for (j = sh / 2; j < sh; j++) for (i = 0; i < sw; i++) if (ON(i, j)) { const uint8_t *c = pal + 3 * s[j * sw + i]; if (c[0] + c[1] + c[2] < 60 && !ON(i - 1, j) && !ON(i + 1, j) && (ON(i - 1, j - 1) || ON(i + 1, j - 1) || ON(i - 1, j + 1) || ON(i + 1, j + 1))) { dot[EDGE + dy + j][EDGE + dx + i] = 1; n++; } }
        if (n > 12) for (j = 1; j < SIDE - 1; j++) for (i = 1; i < SIDE - 1; i++) dark[j][i] = dot[j][i] || dot[j][i - 1] + dot[j][i + 1] + dot[j - 1][i] + dot[j + 1][i] > 1;
    }
    if (n <= 12) {
#define HIS(I, J) M[(px + (uint32_t)(J) * row + (uint32_t)(I)) & MEM_MASK]
        for (j = h - 1; j >= 0 && low < 0; j--) for (i = 0; i < w; i++) if (HIS(i, j)) { low = j; break; }
        for (j = low - 5; j <= low; j++) if (j >= 0) for (i = 0; i < w; i++) if (HIS(i, j)) { if (i < from) from = i; if (i > to) to = i; }
        if (to < from) return;
        { int cx = EDGE + (from + to) / 2 + 2, cy = EDGE + low, rx = (to - from) / 2 + 3, ry = 4; for (j = -ry; j <= ry; j++) for (i = -rx; i <= rx; i++) if (i * i * ry * ry + j * j * rx * rx <= rx * rx * ry * ry && cx + i >= 0 && cx + i < SIDE) dark[cy + j][cx + i] = 1; }
    }
    for (j = 0; j < SIDE * ys / 256; j++) for (i = 0; i < SIDE * xs / 256; i++) if (dark[j * 256 / ys][turned ? 2 * EDGE + w - 1 - i * 256 / xs < 0 ? 0 : 2 * EDGE + w - 1 - i * 256 / xs : i * 256 / xs]) {
        int X = x - EDGE * xs / 256 + i, Y = y - EDGE * ys / 256 + j; if (X >= 0 && X < 320 && Y >= 0 && Y < 200) { shade_on[Y * 320 + X] = 1; shaded_[Y * 320 + X] = M[out + (uint32_t)(Y * 320 + X)]; }
    }
}
/* Once the match is on he only stands there, and on DOS always looks to the right. On the PlayStation he looks to where the ball is. */
static struct { uint32_t e; int x, y, xs, ys; } turned;
static int ball_is_left(void) {
    static int left; int k, him = 0, ball = 0, found = 0; for (k = 0; k < 16; k++) { uint32_t o = G(0x150678u) + 0x133u * (uint32_t)k; int id = (int)RD32(o + 2), type = (int16_t)RD16(o + 0x82), at = (int16_t)RD16(o + 0x1c); if (id == 12 && type == 3) { him = at; found |= 1; } if (id == 13 && type == 2) { ball = at; found |= 2; } }
    if (found == 3 && abs(ball - him) > 15) left = ball < him;
    return found == 3 && left;
}
int art_turned(uint32_t e, int x, int y, int xs, int ys) {
    int frame; if (!art_wanted || which(e, &frame) != REFEREE || frame || !ball_is_left()) return 0;
    turned.e = e; turned.x = x - 3 * xs / 256; turned.y = y; turned.xs = xs; turned.ys = ys; referee(e, turned.x, y, xs, ys, 0, 1); return 1;
}
void art_draw_turned(void) {
    int i, j, w = (int)RD16(turned.e), h = (int)RD16(turned.e + 2); uint32_t px = RD32(turned.e + 8), row = RD32(G(0xb5838u)), out = RD32(G(0x138704u)) & MEM_MASK;
    for (j = 0; j < h * turned.ys / 256; j++) for (i = 0; i < w * turned.xs / 256; i++) {
        int X = turned.x + i, Y = turned.y + j; uint8_t c; if (X < 0 || X >= 320 || Y < 0 || Y >= 200) continue;
        c = M[(px + (uint32_t)(j * 256 / turned.ys) * row + (uint32_t)(w - 1 - i * 256 / turned.xs)) & MEM_MASK]; if (c) M[out + (uint32_t)(Y * 320 + X)] = c;
    }
}
int art_sprite(uint32_t e, int x, int y, int xs, int ys) {
    int frame, set, w, h, dx, dy, i, j; const uint8_t *pal, *s, *to; uint32_t out = RD32(G(0x138704u)) & MEM_MASK;
    if (!art_wanted || !colours) return 0;
    set = which(e, &frame); if (set == REFEREE) referee(e, x, y, xs, ys, frame, 0);
    if ((set != BALL && set != CROWD) || !(s = sprites_twin(MAIN, set, frame, &w, &h, &dx, &dy, &pal))) return 0;
    to = nearest(pal); x += dx * xs / 256; y += dy * ys / 256;
    for (j = 0; j < h * ys / 256; j++) for (i = 0; i < w * xs / 256; i++) {
        int X = x + i, Y = y + j, at = Y * 320 + X; uint8_t c; if (X < 0 || X >= 320 || Y < 0 || Y >= 200 || !(c = s[j * 256 / ys * w + i * 256 / xs])) continue;
        M[out + (uint32_t)at] = tinted[at] = to[c]; tint[at] = rgb(pal + 3 * c);
    }
    for (j = y < 0 ? 0 : y; j < y + h && j < 200; j++) touch(out + (uint32_t)(j * 320), 320);
    return 1;
}

/* --- a player in a costume, in place of the picture e */
static struct { Cloth c; int x, y, s, flip; } worn_;
static int wears(uint32_t e, int *dx, int *dy) { int frame, who; if (!art_costumes || !colours) return 0; which(e, &frame); who = costume_player((int)RD32(e - 8)); return who >= 0 && costume_pose(who, frame, &worn_.c, dx, dy); }
int art_costume(uint32_t e, int x, int y, int s, int flip) {
    int dx, dy; if (s < 17 || !wears(e, &dx, &dy)) return 0;
    if (flip) dx = (int)RD16(e) - dx - worn_.c.w;
    worn_.x = x + dx * s / 256; worn_.y = y + dy * s / 256; worn_.s = s; worn_.flip = flip; return 1;
}
/* The game draws a player's picture out of a list: how many, then at 4 where they are, 12 bytes each: set, picture, x, y from the feet. */
int art_ball_moved(uint32_t e, uint32_t player, int *dx, int *dy) {
    uint32_t l, p; int i, n, frame, mine = -1, bx = 0, by = 0, x, y, k; if (!art_costumes || RD32(e - 8) != BALL - REFEREE + 12 || player < 0x1000 || player > MEM_SIZE - 64) return 0;
    l = RD32(player + 8); if (l < 0x1000 || l > MEM_SIZE - 64) return 0;
    n = RD16(l); p = RD32(l + 4); if (n < 2 || n > 4 || p < 0x1000 || p > MEM_SIZE - 64) return 0;
    for (i = 0; i < n; i++, p += 12) { int set = RD16(p); if (set == BALL - REFEREE + 12) { bx = (int16_t)RD16(p + 4); by = (int16_t)RD16(p + 6); } else if ((k = costume_player(set)) >= 0) { mine = k; frame = RD16(p + 2) - 1; } }
    if (mine < 0 || !(k = costume_ball(mine, frame, &x, &y))) return 0;
    *dx = x - bx; *dy = y - by; return k;
}
void art_draw_costume(void) {
    const Cloth *c = &worn_.c; const uint8_t *to = nearest(c->pal); int i, j, w = c->w * worn_.s / 256, h = c->h * worn_.s / 256; uint32_t out = RD32(G(0x138704u)) & MEM_MASK;
    for (j = 0; j < h; j++) { int Y = worn_.y + j; if (Y < 0 || Y >= 200) continue;
        for (i = 0; i < w; i++) {
            int X = worn_.x + i, at = Y * 320 + X, u = i * 256 / worn_.s; uint8_t q; if (X < 0 || X >= 320 || !(q = c->px[j * 256 / worn_.s * c->w + (worn_.flip ? c->w - 1 - u : u)])) continue;
            M[out + (uint32_t)at] = tinted[at] = to[q]; tint[at] = rgb(c->pal + 3 * q);
        }
        touch(out + (uint32_t)(Y * 320), 320); }
}
/* as 0x280dc draws one: every fourth row, leaning away from the middle of the screen, and what is below gets darker by the game's own table */
int art_costume_shadow(uint32_t e, int x, int y, int s, int flip) {
    int dx, dy, i, j, w, h = (int)RD16(e + 2) * s / 256, lean = (x + (int)RD16(e) * s / 512 - 160) / 5; const Cloth *c = &worn_.c; uint32_t out = RD32(G(0x138704u)) & MEM_MASK;
    if (s < 17 || h < 4 || !wears(e, &dx, &dy)) return 0;
    if (flip) dx = (int)RD16(e) - dx - c->w;
    w = c->w * s / 256;
    for (j = 0; j < c->h * s / 1024; j++) {
        int row = dy * s / 1024 + j, Y = y + row, X = x + dx * s / 256 - (h / 4 - row) * lean / (h / 2), r = j * 1024 / s; if (Y < 0 || Y >= 200 || r >= c->h) continue;
        for (i = 0; i < w; i++) { int u = i * 256 / s; uint8_t *p = M + out + (uint32_t)(Y * 320 + X + i); if (X + i >= 0 && X + i < 320 && c->px[r * c->w + (flip ? c->w - 1 - u : u)]) *p = M[G(0x14e844u) + *p]; }
        touch(out + (uint32_t)(Y * 320), 320);
    }
    return 1;
}

/* --- in front of it */
uint32_t front_colour[64000]; uint8_t front_hidden[64000], front_corner[64000], front_on[64000], front_is[64000]; static int any;
static uint32_t sign_colour[64000]; static uint8_t sign_on[64000], sign_is[64000]; static int sign_there;
void art_front_done(void) { if (any) { memset(front_colour, 0, sizeof front_colour); memset(front_hidden, 0, sizeof front_hidden); memset(front_corner, 0, sizeof front_corner); memset(front_on, 0, sizeof front_on); } any = 0; }
/* what the picture e covers: for each row (at 12) where it starts and (at 16) its pixels: how many follow, or, negative, how many are empty; 0 = end */
static void covers(uint32_t e, int x, int y, void (*pixel)(int at, uint8_t is)) {
    int r, h = (int)RD16(e + 2); uint32_t start = RD32(e + 12), data = RD32(e + 16);
    for (r = 0; r < h; r++) {
        int at = (int32_t)RD32(start + 4u * (uint32_t)r), n, i, left = 640; uint32_t d = RD32(data + 4u * (uint32_t)r); if (at == -1 || y + r < 0 || y + r >= 200) continue;
        while ((n = (int16_t)RD16(d)) != 0 && left-- > 0) { d += 2; if (n < 0) { at -= n; continue; } for (i = 0; i < n; i++, at++) if (x + at >= 0 && x + at < 320) pixel((y + r) * 320 + x + at, M[(d + (uint32_t)i) & MEM_MASK]); d += (uint32_t)n; if (x + at >= 320) break; }
    }
}
static void is_plain(int at, uint8_t is) { front_on[at] = front_corner[at] = 1; front_is[at] = is; front_colour[at] = 0; front_hidden[at] = 0; }
static void is_hidden(int at, uint8_t is) { front_on[at] = front_corner[at] = 1; front_is[at] = is; front_colour[at] = 0; front_hidden[at] = 1; }
static void is_sign(int at, uint8_t is) { sign_on[at] = 1; sign_is[at] = is; }
static int entry(uint32_t list, uint32_t e) { uint32_t l = RD32(RD32(G(list)) + 16); int i; for (i = 0; i < 32; i++) if (RD32(l + 4u * (uint32_t)i) == e) return i; return -1; }
static void place(uint32_t *to, const uint8_t *s, int w, int h, const uint8_t *pal, int x, int y, int flip, int flag_from, int flag_to, int corner) {
    int i, j; for (j = 0; j < h; j++) for (i = 0; i < w; i++) {
        int X = x + i, Y = y + j; uint8_t c = s[j * w + (flip ? w - 1 - i : i)]; const uint8_t *p = pal + 3 * c; if (!c || X < 0 || X >= 320 || Y < 0 || Y >= 200) continue;
        to[Y * 320 + X] = X >= flag_from && X < flag_to && p[1] < 60 && p[2] < 60 ? (rgb(p) & 0xffffff) | 0x80000000u : rgb(p); if (corner) front_corner[Y * 320 + X] = 1;
    }
}
void art_front(uint32_t e, int x, int y, uint32_t from) {
    static const uint32_t list[] = {0x138ef0u, 0x138ee4u, 0x138ee8u, 0x138ee0u, 0x138eecu}; int kind = -1, frame, w, h, dx, dy, a = 0, b = 0; const uint8_t *s, *pal;
    switch (from) { case 0x29650: kind = BOARD; break; case 0x292e0: kind = LEFT_GUN; break; case 0x2939c: kind = RIGHT_GUN; break; case 0x29337: case 0x2935c: case 0x293e7: case 0x29410: kind = GUN_NUMBERS; break; case 0x298aa: kind = SIGNS; break; default: if (from < 0x29650 || from > 0x297e4) return; }
    if (kind == SIGNS) {                            /* the game draws one over and over, thousands of times a second, while it waits */
        static int was, was_x, was_y; int now = entry(list[SIGNS], e); if (sign_there && now == was && x == was_x && y == was_y) return;
        was = now; was_x = x; was_y = y; sign_there = 0;
    }
    if (kind < 0) { any = 1; covers(e, x, y, is_plain); return; }
    frame = kind == BOARD ? 0 : entry(list[kind], e); s = frame < 0 ? NULL : sprites_twin(FRONT, kind, frame, &w, &h, &dx, &dy, &pal);
    if (!s) { any = 1; covers(e, x, y, is_plain); return; }
    if (kind == SIGNS) { memset(sign_on, 0, sizeof sign_on); memset(sign_colour, 0, sizeof sign_colour); covers(e, x, y, is_sign); place(sign_colour, s, w, h, pal, x + dx, y + dy, 0, 0, 0, 0); sign_there = 1; return; }
    if (kind == LEFT_GUN) { a = x + 33; b = 320; } else if (kind == RIGHT_GUN) b = x + (int)RD16(e) - 33;        /* one sees through the flag */
    any = 1; covers(e, x, y, is_hidden); place(front_colour, s, w, h, pal, x + dx, y + dy, kind == RIGHT_GUN, a, b, 1);
}
static void head(const Cloth *c, uint32_t green, int x, int y, int w, int h) {      /* before the board's green */
    int i, j; for (j = 0; j < h; j++) for (i = 0; i < w; i++) {
        int X = x + i, Y = y + j, u = i + (c->w - w) / 2, v = j + (c->h < h ? c->h - h : 0); uint8_t q = u >= 0 && u < c->w && v >= 0 && v < c->h ? c->px[v * c->w + u] : 0; if (X < 0 || X >= 320 || Y < 0 || Y >= 200) continue;
        front_colour[Y * 320 + X] = q ? rgb(c->pal + 3 * q) : green; front_corner[Y * 320 + X] = 1; }
}
void art_head(uint32_t e, int x, int y) { Cloth c; if (!costume_head(entry(0x138ef4u, e), &c)) return; any = 1; covers(e, x, y, is_hidden); head(&c, 0xff1b5c10u, x, y, (int)RD16(e), (int)RD16(e + 2)); }
/* A face, and to its left how much turbo is left: 20 lines on DOS, 29 on the PlayStation. DOS leaves out each fifth line of its face; the PlayStation's is whole, and starts higher. */
void art_portrait(uint32_t e, int x, int y, int device) {
    int n = entry(0x138ef4u, e), w, h, bw, bh, i, j, turbo = 0, k; const uint8_t *s, *pal, *b, *bpal; uint32_t to = RD32(G(0x138704u)) & MEM_MASK; uint8_t c = M[to + 195u * 320u + (uint32_t)(x - 6)];
    if (n < 0 || !(s = sprites_picture("ca", n, &w, &h, &pal)) || h < 20) return;
    if (c == (RD32(G(0x14e7e8u)) & 255) || c == (RD32(G(0x14e7e4u)) & 255) || c == (RD32(G(0x14e7f4u)) & 255)) while (turbo < 20 && M[to + (uint32_t)(195 - turbo) * 320u + (uint32_t)(x - 6)] == c) turbo++;
    k = turbo ? 29 - (turbo * 29 + 5) / 20 : 29; if (turbo >= 14 && k > 8) k = 8; if (turbo >= 5 && turbo < 14) k = k < 9 ? 9 : k > 21 ? 21 : k; if (turbo && turbo < 5 && k < 22) k = 22;       /* green, yellow and red at the same time as on DOS */
    if (!(b = sprites_picture("tu", k, &bw, &bh, &bpal))) return;
    any = 1; for (j = y; j < 200; j++) for (i = x - 9; i < x + 28; i++) if (i >= 0 && i < 320) { front_hidden[j * 320 + i] = 1; front_colour[j * 320 + i] = 0; }
    place(front_colour, b, bw, bh, bpal, x - 11, 198 - bh, 0, 0, 0, 1); place(front_colour, s, w, h, pal, x, 196 - h, 0, 0, 0, 1);
    { Cloth c; if (costume_head(n, &c)) head(&c, 0xff1b5c10u, x, 196 - h, 28, h); }
    {   /* the frame, in the colour of the mark under them: 33 x 34 with its corners cut, 3 thick. */
        uint32_t c = mark_colour(device);
        if (c) for (j = 0; j < 34; j++) for (i = 0; i < 33; i++) {
            int a = i < 32 - i ? i : 32 - i, d = j < 33 - j ? j : 33 - j, X = x - 3 + i, Y = 193 - h + j; if ((a > 2 && d > 2 && a + d > 6) || a + d < 3 || X < 0 || X >= 320 || Y < 0 || Y >= 200) continue;
            front_colour[Y * 320 + X] = c; front_corner[Y * 320 + X] = 1;
        }
    }
}
int art_sign(const uint8_t *v, const uint8_t **on, const uint32_t **colour) {
    int i, n = 0, same = 0; if (!sign_there) return 0;
    for (i = 0; i < 64000; i++) if (sign_on[i]) { n++; same += v[i] == sign_is[i]; }
    *on = sign_on; *colour = sign_colour; return n > 100 && same * 10 > n * 7;
}
