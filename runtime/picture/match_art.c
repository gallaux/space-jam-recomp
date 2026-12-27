/* The consoles' ball and crowd, the referee's shadow, and the players in costumes, in place of what the game draws.
 */
#include <stdlib.h>
#include <string.h>
#include "costumes.h"
#include "match.h"
#include "match_art.h"
#include "sprites.h"

#define PICTURE_LINE RD32(G(0xb5838u)) /* how long the lines of the game's unpacked pictures are */

#define REFEREE 36 /* sets of main.csf. In a match the game has the players' at 0 to 11, then these */
#define BALL    37
#define CROWD   38
int art_wanted, art_costumes;
static const uint8_t *colours;
static unsigned version;

void art_palette(const uint8_t *pal, unsigned number) {
    colours = pal;
    version = number;
}

/* --- in the court. A picture goes into the game's 256 colours with the nearest of them, and its true colours
 * are kept beside: where the pixel is still the same at the end, nothing was drawn over it. */
static uint32_t tint[SCREEN_PIXELS];
static uint8_t tinted[SCREEN_PIXELS], shaded[SCREEN_PIXELS], shade_on[SCREEN_PIXELS];

void art_part(void) {
    memset(tint, 0, sizeof tint);
    memset(shade_on, 0, sizeof shade_on);
}

uint32_t art_colour(int at, uint8_t now) { return tint[at] && tinted[at] == now ? tint[at] : 0; }

int art_shade(int at, uint8_t now) { return shade_on[at] && shaded[at] == now; }

static const uint8_t *nearest(const uint8_t *pal) {
    static struct {
        const uint8_t *pal;
        unsigned version;
        uint8_t to[256];
    } known[24];

    static int turn;
    int i, j, k = 0;
    for (i = 0; i < 24; i++)
        if (known[i].pal == pal && known[i].version == version) return known[i].to;
    k = turn++ % 24;
    known[k].pal = pal;
    known[k].version = version;
    for (i = 0; i < 256; i++) {
        long best = 1L << 30;
        for (j = 1; j < 255; j++) {
            long r = pal[3 * i] - colours[3 * j] * 255 / 63, g = pal[3 * i + 1] - colours[3 * j + 1] * 255 / 63,
                 b = pal[3 * i + 2] - colours[3 * j + 2] * 255 / 63, d = 3 * r * r + 4 * g * g + 2 * b * b;
            if (d < best) {
                best = d;
                known[k].to[i] = (uint8_t)j;
            }
        }
    }
    return known[k].to;
}

static int which(uint32_t e, int *frame) {
    *frame = (int)RD32(e - 12) - 1;
    if (*frame < 0) *frame = 0;
    return (int)RD32(e - 8) + REFEREE - 12;
} /* 0x238f8 keeps the unpacked pictures: time, picture, set, 4 bytes, then e */

int art_no_shadow(uint32_t e) {
    int f;
    return art_wanted && which(e, &f) == REFEREE;
}

/* The referee's shadow. The consoles have one in the pictures where he walks: dots, below his feet. Elsewhere, and
 * without the PlayStation disc: an oval. */
#define EDGE 16
#define SIDE 128

typedef uint8_t ShadowMap[SIDE][SIDE]; /* his picture, and EDGE around it */

static int has_pixel(const Sprite *s, int x, int y) {
    return x >= 0 && y >= 0 && x < s->w && y < s->h && s->px[y * s->w + x];
}

/* Dark, nothing beside it, something at a corner: one of the dots. */
static int is_dot(const Sprite *s, int x, int y) {
    const uint8_t *c = s->palette + 3 * (has_pixel(s, x, y) ? s->px[y * s->w + x] : 0);
    return has_pixel(s, x, y) && c[0] + c[1] + c[2] < 60 && !has_pixel(s, x - 1, y) && !has_pixel(s, x + 1, y) &&
           (has_pixel(s, x - 1, y - 1) || has_pixel(s, x + 1, y - 1) || has_pixel(s, x - 1, y + 1) ||
            has_pixel(s, x + 1, y + 1));
}

static int shadow_of_console(const Sprite *s, ShadowMap dark) { /* 0: it has none */
    static ShadowMap dots;
    int x, y, n = 0;
    if (!s->px || s->dx <= -EDGE || s->dy <= -EDGE || s->dx + s->w >= SIDE - EDGE || s->dy + s->h >= SIDE - EDGE)
        return 0;
    memset(dots, 0, sizeof dots);
    for (y = s->h / 2; y < s->h; y++)
        for (x = 0; x < s->w; x++)
            if (is_dot(s, x, y)) {
                dots[EDGE + s->dy + y][EDGE + s->dx + x] = 1;
                n++;
            }
    if (n <= 12) return 0;
    for (y = 1; y < SIDE - 1; y++)
        for (x = 1; x < SIDE - 1; x++)
            dark[y][x] = dots[y][x] || dots[y][x - 1] + dots[y][x + 1] + dots[y - 1][x] + dots[y + 1][x] > 1;
    return 1;
}

static int shadow_of_feet(uint32_t px, uint32_t line, int w, int h, ShadowMap dark) {
    enum { HALF_H = 4 };

    int x, y, low = -1, from = w, to = -1, middle_x, middle_y, half_w;
#define HIS(x, y) M[(px + (uint32_t)(y) * line + (uint32_t)(x)) & MEM_MASK]
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            if (HIS(x, y)) low = y;
    for (y = low < 5 ? 0 : low - 5; y <= low; y++)
        for (x = 0; x < w; x++)
            if (HIS(x, y)) {
                if (x < from) from = x;
                if (x > to) to = x;
            }
#undef HIS
    if (to < from) return 0;
    middle_x = EDGE + (from + to) / 2 + 2;
    middle_y = EDGE + low;
    half_w = (to - from) / 2 + 3;
    for (y = -HALF_H; y <= HALF_H; y++)
        for (x = -half_w; x <= half_w; x++)
            if (x * x * HALF_H * HALF_H + y * y * half_w * half_w <= half_w * half_w * HALF_H * HALF_H &&
                middle_x + x >= 0 && middle_x + x < SIDE)
                dark[middle_y + y][middle_x + x] = 1;
    return 1;
}

static void referee(uint32_t e, int x, int y, int xs, int ys, int frame, int turned) {
    static ShadowMap dark;
    const int w = (int)RD16(e), h = (int)RD16(e + 2);
    const uint32_t px = RD32(e + 8), line = PICTURE_LINE, out = TARGET;
    const Sprite s = sprites_twin(FILE_MAIN, REFEREE, frame);
    int i, j;
    if (w > SIDE - 2 * EDGE || h > SIDE - 2 * EDGE || px < 0x1000 || line < 1 || line > 640) return;
    memset(dark, 0, sizeof dark);
    if (!shadow_of_console(&s, dark) && !shadow_of_feet(px, line, w, h, dark)) return;
    for (j = 0; j < SIDE * ys / 256; j++)
        for (i = 0; i < SIDE * xs / 256; i++) {
            const int X = x - EDGE * xs / 256 + i, Y = y - EDGE * ys / 256 + j, at = Y * SCREEN_W + X;
            int from = i * 256 / xs;
            if (turned) from = 2 * EDGE + w - 1 - from < 0 ? 0 : 2 * EDGE + w - 1 - from;
            if (!dark[j * 256 / ys][from] || !ON_SCREEN(X, Y)) continue;
            shade_on[at] = 1;
            shaded[at] = M[out + (uint32_t)at];
        }
}

/* Once the match is on he only stands there, and on DOS always looks to the right. On the PlayStation he
 * looks to where the ball is. */
static struct {
    uint32_t e;
    int x, y, xs, ys;
} turned;

static int ball_is_left(void) {
    static int left;
    int k, him = 0, ball = 0, found = 0;
    for (k = 0; k < 16; k++) {
        uint32_t o = G(0x150678u) + 0x133u * (uint32_t)k;
        int id = (int)RD32(o + 2), type = (int16_t)RD16(o + 0x82), at = (int16_t)RD16(o + 0x1c);
        if (id == 12 && type == 3) {
            him = at;
            found |= 1;
        }
        if (id == 13 && type == 2) {
            ball = at;
            found |= 2;
        }
    }
    if (found == 3 && abs(ball - him) > 15) left = ball < him;
    return found == 3 && left;
}

int art_turned(uint32_t e, int x, int y, int xs, int ys) {
    int frame;
    if (!art_wanted || which(e, &frame) != REFEREE || frame || !ball_is_left()) return 0;
    turned.e = e;
    turned.x = x - 3 * xs / 256;
    turned.y = y;
    turned.xs = xs;
    turned.ys = ys;
    referee(e, turned.x, y, xs, ys, 0, 1);
    return 1;
}

void art_draw_turned(void) {
    int i, j, w = (int)RD16(turned.e), h = (int)RD16(turned.e + 2);
    uint32_t px = RD32(turned.e + 8), row = PICTURE_LINE, out = TARGET;
    for (j = 0; j < h * turned.ys / 256; j++)
        for (i = 0; i < w * turned.xs / 256; i++) {
            int X = turned.x + i, Y = turned.y + j;
            uint8_t c;
            if (!ON_SCREEN(X, Y)) continue;
            c = M[(px + (uint32_t)(j * 256 / turned.ys) * row + (uint32_t)(w - 1 - i * 256 / turned.xs)) & MEM_MASK];
            if (c) M[out + (uint32_t)(Y * SCREEN_W + X)] = c;
        }
}

int art_sprite(uint32_t e, int x, int y, int xs, int ys) {
    int frame, set, i, j;
    const uint8_t *to;
    Sprite s;
    const uint32_t out = TARGET;
    if (!art_wanted || !colours) return 0;
    set = which(e, &frame);
    if (set == REFEREE) referee(e, x, y, xs, ys, frame, 0);
    if (set != BALL && set != CROWD) return 0;
    s = sprites_twin(FILE_MAIN, set, frame);
    if (!s.px) return 0;
    to = nearest(s.palette);
    x += s.dx * xs / 256;
    y += s.dy * ys / 256;
    for (j = 0; j < s.h * ys / 256; j++)
        for (i = 0; i < s.w * xs / 256; i++) {
            int X = x + i, Y = y + j, at = Y * SCREEN_W + X;
            uint8_t c;
            if (!ON_SCREEN(X, Y) || !(c = s.px[j * 256 / ys * s.w + i * 256 / xs])) continue;
            M[out + (uint32_t)at] = tinted[at] = to[c];
            tint[at] = canvas_colour(s.palette, c);
        }
    for (j = y < 0 ? 0 : y; j < y + s.h && j < 200; j++) touch(out + (uint32_t)(j * 320), 320);
    return 1;
}

/* --- a player in a costume, in place of the picture e */
static struct {
    Cloth c;
    int x, y, s, flip;
} worn_;

static int wears(uint32_t e, int *dx, int *dy) {
    int frame, who;
    if (!art_costumes || !colours) return 0;
    which(e, &frame);
    who = costume_player((int)RD32(e - 8));
    return who >= 0 && costume_pose(who, frame, &worn_.c, dx, dy);
}

int art_costume(uint32_t e, int x, int y, int s, int flip) {
    int dx, dy;
    if (s < 17 || !wears(e, &dx, &dy)) return 0;
    if (flip) dx = (int)RD16(e) - dx - worn_.c.w;
    worn_.x = x + dx * s / 256;
    worn_.y = y + dy * s / 256;
    worn_.s = s;
    worn_.flip = flip;
    return 1;
}

/* The game draws a player's picture out of a list: how many, then at 4 where they are, 12 bytes each: set,
 * picture, x, y from the feet. */
int art_ball_moved(uint32_t e, uint32_t player, int *dx, int *dy) {
    uint32_t l, p;
    int i, n, frame, mine = -1, bx = 0, by = 0, x, y, k;
    if (!art_costumes || RD32(e - 8) != BALL - REFEREE + 12 || player < 0x1000 || player > MEM_SIZE - 64) return 0;
    l = RD32(player + 8);
    if (l < 0x1000 || l > MEM_SIZE - 64) return 0;
    n = RD16(l);
    p = RD32(l + 4);
    if (n < 2 || n > 4 || p < 0x1000 || p > MEM_SIZE - 64) return 0;
    for (i = 0; i < n; i++, p += 12) {
        int set = RD16(p);
        if (set == BALL - REFEREE + 12) {
            bx = (int16_t)RD16(p + 4);
            by = (int16_t)RD16(p + 6);
        } else if ((k = costume_player(set)) >= 0) {
            mine = k;
            frame = RD16(p + 2) - 1;
        }
    }
    if (mine < 0 || !(k = costume_ball(mine, frame, &x, &y))) return 0;
    *dx = x - bx;
    *dy = y - by;
    return k;
}

void art_draw_costume(void) {
    const Cloth *c = &worn_.c;
    const uint8_t *to = nearest(c->pal);
    int i, j, w = c->w * worn_.s / 256, h = c->h * worn_.s / 256;
    const uint32_t out = TARGET;
    for (j = 0; j < h; j++) {
        int Y = worn_.y + j;
        if (Y < 0 || Y >= 200) continue;
        for (i = 0; i < w; i++) {
            int X = worn_.x + i, at = Y * SCREEN_W + X, u = i * 256 / worn_.s;
            uint8_t q;
            if (X < 0 || X >= 320 || !(q = c->px[j * 256 / worn_.s * c->w + (worn_.flip ? c->w - 1 - u : u)]))
                continue;
            M[out + (uint32_t)at] = tinted[at] = to[q];
            tint[at] = canvas_colour(c->pal, q);
        }
        touch(out + (uint32_t)(Y * 320), 320);
    }
}

/* as 0x280dc draws one: every fourth row, leaning away from the middle of the screen, and what is below gets
 * darker by the game's own table */
int art_costume_shadow(uint32_t e, int x, int y, int s, int flip) {
    int dx, dy, i, j, w, h = (int)RD16(e + 2) * s / 256, lean = (x + (int)RD16(e) * s / 512 - 160) / 5;
    const Cloth *c = &worn_.c;
    const uint32_t out = TARGET;
    if (s < 17 || h < 4 || !wears(e, &dx, &dy)) return 0;
    if (flip) dx = (int)RD16(e) - dx - c->w;
    w = c->w * s / 256;
    for (j = 0; j < c->h * s / 1024; j++) {
        int row = dy * s / 1024 + j, Y = y + row, X = x + dx * s / 256 - (h / 4 - row) * lean / (h / 2),
            r = j * 1024 / s;
        if (Y < 0 || Y >= 200 || r >= c->h) continue;
        for (i = 0; i < w; i++) {
            int u = i * 256 / s;
            uint8_t *p = M + out + (uint32_t)(Y * SCREEN_W + X + i);
            if (X + i >= 0 && X + i < 320 && c->px[r * c->w + (flip ? c->w - 1 - u : u)]) *p = M[G(0x14e844u) + *p];
        }
        touch(out + (uint32_t)(Y * 320), 320);
    }
    return 1;
}
