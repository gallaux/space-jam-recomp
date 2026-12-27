/* What is in front of a match: the scoreboard, the shot clock, the pop-up signs and the faces in the corners, as the
 * consoles have them. The game draws its own; where that was, and what comes instead, is kept here. */
#include <stdlib.h>
#include <string.h>
#include "costumes.h"
#include "match.h"
#include "match_art.h"
#include "sprites.h"

#define BOARD_GREEN 0xff1b5c10u

enum { BOARD, LEFT_GUN, RIGHT_GUN, GUN_NUMBERS, SIGNS, FACES };

uint32_t front_colour[SCREEN_PIXELS];
uint8_t front_hidden[SCREEN_PIXELS], front_corner[SCREEN_PIXELS], front_on[SCREEN_PIXELS], front_is[SCREEN_PIXELS];
static int any;
static uint32_t sign_colour[SCREEN_PIXELS];
static uint8_t sign_on[SCREEN_PIXELS], sign_is[SCREEN_PIXELS];
static int sign_there;

void art_front_done(void) {
    if (any) {
        memset(front_colour, 0, sizeof front_colour);
        memset(front_hidden, 0, sizeof front_hidden);
        memset(front_corner, 0, sizeof front_corner);
        memset(front_on, 0, sizeof front_on);
    }
    any = 0;
}

/* what the picture e covers: for each row (at 12) where it starts and (at 16) its pixels: how many follow,
 * or, negative, how many are empty; 0 = end */
static void covers(uint32_t e, int x, int y, void (*pixel)(int at, uint8_t is)) {
    int r, h = (int)RD16(e + 2);
    uint32_t start = RD32(e + 12), data = RD32(e + 16);
    for (r = 0; r < h; r++) {
        int at = (int32_t)RD32(start + 4u * (uint32_t)r), n, i, left = 640;
        uint32_t d = RD32(data + 4u * (uint32_t)r);
        if (at == -1 || y + r < 0 || y + r >= 200) continue;
        while ((n = (int16_t)RD16(d)) != 0 && left-- > 0) {
            d += 2;
            if (n < 0) {
                at -= n;
                continue;
            }
            for (i = 0; i < n; i++, at++)
                if (x + at >= 0 && x + at < 320) pixel((y + r) * 320 + x + at, M[(d + (uint32_t)i) & MEM_MASK]);
            d += (uint32_t)n;
            if (x + at >= 320) break;
        }
    }
}

static void is_plain(int at, uint8_t is) {
    front_on[at] = front_corner[at] = 1;
    front_is[at] = is;
    front_colour[at] = 0;
    front_hidden[at] = 0;
}

static void is_hidden(int at, uint8_t is) {
    front_on[at] = front_corner[at] = 1;
    front_is[at] = is;
    front_colour[at] = 0;
    front_hidden[at] = 1;
}

static void is_sign(int at, uint8_t is) {
    sign_on[at] = 1;
    sign_is[at] = is;
}

static int entry(uint32_t list, uint32_t e) {
    uint32_t l = RD32(RD32(G(list)) + 16);
    int i;
    for (i = 0; i < 32; i++)
        if (RD32(l + 4u * (uint32_t)i) == e) return i;
    return -1;
}

static void place(uint32_t *to, const Sprite *s, int x, int y, int flip, int flag_from, int flag_to, int corner) {
    int i, j;
    for (j = 0; j < s->h; j++)
        for (i = 0; i < s->w; i++) {
            int X = x + i, Y = y + j;
            uint8_t c = s->px[j * s->w + (flip ? s->w - 1 - i : i)];
            const uint8_t *p = s->palette + 3 * c;
            if (!c || !ON_SCREEN(X, Y)) continue;
            to[Y * SCREEN_W + X] = X >= flag_from && X < flag_to && p[1] < 60 && p[2] < 60
                                       ? (canvas_colour(p, 0) & 0xffffff) | 0x80000000u
                                       : canvas_colour(p, 0);
            if (corner) front_corner[Y * SCREEN_W + X] = 1;
        }
}

void art_front(uint32_t e, int x, int y, uint32_t from) {
    static const uint32_t list[] = {0x138ef0u, 0x138ee4u, 0x138ee8u, 0x138ee0u, 0x138eecu};
    int kind = -1, frame, a = 0, b = 0;
    Sprite s = {0};
    switch (from) {
    case 0x29650: kind = BOARD; break;
    case 0x292e0: kind = LEFT_GUN; break;
    case 0x2939c: kind = RIGHT_GUN; break;
    case 0x29337:
    case 0x2935c:
    case 0x293e7:
    case 0x29410: kind = GUN_NUMBERS; break;
    case 0x298aa: kind = SIGNS; break;
    default:
        if (from < 0x29650 || from > 0x297e4) return;
    }
    if (kind == SIGNS) { /* the game draws one over and over, thousands of times a second, while it waits */
        static int was, was_x, was_y;
        int now = entry(list[SIGNS], e);
        if (sign_there && now == was && x == was_x && y == was_y) return;
        was = now;
        was_x = x;
        was_y = y;
        sign_there = 0;
    }
    if (kind < 0) {
        any = 1;
        covers(e, x, y, is_plain);
        return;
    }
    frame = kind == BOARD ? 0 : entry(list[kind], e);
    if (frame >= 0) s = sprites_twin(FILE_FRONT, kind, frame);
    if (!s.px) {
        any = 1;
        covers(e, x, y, is_plain);
        return;
    }
    if (kind == SIGNS) {
        memset(sign_on, 0, sizeof sign_on);
        memset(sign_colour, 0, sizeof sign_colour);
        covers(e, x, y, is_sign);
        place(sign_colour, &s, x + s.dx, y + s.dy, 0, 0, 0, 0);
        sign_there = 1;
        return;
    }
    if (kind == LEFT_GUN) {
        a = x + 33;
        b = 320;
    } else if (kind == RIGHT_GUN)
        b = x + (int)RD16(e) - 33; /* one sees through the flag */
    any = 1;
    covers(e, x, y, is_hidden);
    place(front_colour, &s, x + s.dx, y + s.dy, kind == RIGHT_GUN, a, b, 1);
}

static void head(const Cloth *c, uint32_t green, int x, int y, int w, int h) { /* before the board's green */
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) {
            int X = x + i, Y = y + j, u = i + (c->w - w) / 2, v = j + (c->h < h ? c->h - h : 0);
            uint8_t q = u >= 0 && u < c->w && v >= 0 && v < c->h ? c->px[v * c->w + u] : 0;
            if (!ON_SCREEN(X, Y)) continue;
            front_colour[Y * SCREEN_W + X] = q ? canvas_colour(c->pal, q) : green;
            front_corner[Y * SCREEN_W + X] = 1;
        }
}

void art_head(uint32_t e, int x, int y) {
    Cloth c;
    if (!costume_head(entry(0x138ef4u, e), &c)) return;
    any = 1;
    covers(e, x, y, is_hidden);
    head(&c, BOARD_GREEN, x, y, (int)RD16(e), (int)RD16(e + 2));
}

/* How many of the 20 lines beside this face are filled: its turbo. */
static int turbo_lines(int x) {
    const uint8_t *foot = M + TARGET + 195 * SCREEN_W + x - 6, colour = *foot;
    int n = 0;
    if (colour != (RD32(G(0x14e7e8u)) & 255) && colour != (RD32(G(0x14e7e4u)) & 255) &&
        colour != (RD32(G(0x14e7f4u)) & 255)) /* red, green, yellow */
        return 0;
    while (n < 20 && foot[-n * SCREEN_W] == colour) n++;
    return n;
}

/* Which of the PlayStation's pictures of it, 0 full to 29 empty: green, yellow and red at the same time as on DOS. */
static int turbo_picture(int lines) {
    const int number = 29 - (lines * 29 + 5) / 20;
    if (!lines) return 29;
    if (lines >= 14) return number > 8 ? 8 : number;
    if (lines >= 5) return number < 9 ? 9 : number > 21 ? 21 : number;
    return number < 22 ? 22 : number;
}

/* 33 x 34 with its corners cut, 3 thick. */
static void frame(int x, int y, uint32_t rgb) {
    enum { W = 33, H = 34, THICK = 3 };

    int i, j;
    for (j = 0; j < H; j++)
        for (i = 0; i < W; i++) {
            const int side = i < W - 1 - i ? i : W - 1 - i, end = j < H - 1 - j ? j : H - 1 - j;
            const int is_inside = side >= THICK && end >= THICK && side + end > 2 * THICK,
                      is_cut = side + end < THICK;
            if (is_inside || is_cut || !ON_SCREEN(x + i, y + j)) continue;
            front_colour[(y + j) * SCREEN_W + x + i] = rgb;
            front_corner[(y + j) * SCREEN_W + x + i] = 1;
        }
}

/* A face, and to its left how much turbo is left: 20 lines on DOS, 29 on the PlayStation. DOS leaves out each fifth
 * line of its face; the PlayStation's is whole, and starts higher. The frame has the colour of the mark under the
 * player. */
void art_portrait(uint32_t e, int x, int y, int device) {
    const int who = entry(0x138ef4u, e);
    const Sprite face = sprites_named("ca", who), turbo = sprites_named("tu", turbo_picture(turbo_lines(x)));
    const int top = 196 - face.h;
    const uint32_t mark = mark_colour(device);
    Cloth costume;
    int i, j;
    if (!face.px || face.h < 20 || !turbo.px) return;
    any = 1;
    for (j = y; j < SCREEN_H; j++)
        for (i = x - 9; i < x + 28; i++)
            if (ON_SCREEN(i, j)) {
                front_hidden[j * SCREEN_W + i] = 1;
                front_colour[j * SCREEN_W + i] = 0;
            }
    place(front_colour, &turbo, x - 11, 198 - turbo.h, 0, 0, 0, 1);
    place(front_colour, &face, x, top, 0, 0, 0, 1);
    if (costume_head(who, &costume)) head(&costume, BOARD_GREEN, x, top, 28, face.h);
    if (mark) frame(x - 3, top - 3, mark);
}

int art_sign(const uint8_t *v, const uint8_t **on, const uint32_t **colour) {
    int i, n = 0, same = 0;
    if (!sign_there) return 0;
    for (i = 0; i < SCREEN_PIXELS; i++)
        if (sign_on[i]) {
            n++;
            same += v[i] == sign_is[i];
        }
    *on = sign_on;
    *colour = sign_colour;
    return n > 100 && same * 10 > n * 7;
}
