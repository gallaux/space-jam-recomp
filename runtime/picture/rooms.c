/* The mini-games' places. The DOS version shows the same rooms in few colours, with figures in front, and scrolls the
 * large one. A pixel is the bare room's if it has the colour it has there most of the time, and that is near the
 * console's. */
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "consoles.h"
#include "enhance.h"

typedef struct {
    const char *best, *other;
    int first, last; /* the lines that the screen's top can be at */
    int w, h;
    uint32_t *px;
    uint8_t *usual, *times; /* the colour that the DOS version has at each place, and how sure that is */
} Room;

static Room rooms[] = {
    {"s:CN", "p:SHOOT", 20, 40, SCREEN_W, CONSOLE_H},
    {"p:LOCKER", NULL, 0, 120, 448, 320}, /* scrolls */
};
#define ROOMS       (int)(sizeof rooms / sizeof *rooms)
#define LOCKER_ROOM (&rooms[1])

void rooms_init(void) {
    Room *r;
    for (r = rooms; r < rooms + ROOMS; r++) {
        const size_t size = (size_t)(r->w * r->h);
        r->px = r->w > SCREEN_W ? load_psx_picture(r->best + 2, r->w, r->h) : load_screen(r->best);
        if (!r->px && r->other) r->px = load_screen(r->other);
        if (!r->px) continue;
        r->usual = calloc(1, size);
        r->times = calloc(1, size);
        if (r->usual && r->times) continue;
        free(r->px);
        r->px = NULL;
    }
}

uint32_t locker_room_pixel(int x, int y) {
    const Room *r = LOCKER_ROOM;
    return r->px && x >= 0 && x < r->w && y >= 0 && y < r->h ? r->px[y * r->w + x] & 0xffffff : 0;
}

static int near_colour(uint32_t a, uint32_t b) { return colour_distance(a, b) < 135; }

static int same_colour(uint32_t a, uint32_t b) { return colour_distance(a, b) < 85; }

/* ------------------------------------------------------------------ which room, and what part of it */
#define CLOSELY 389 /* one pixel in so many */
#define ROUGHLY 779

typedef struct {
    Room *room;
    int up, left, fits;
} View;

static int fit(const Room *r, const uint8_t *screen, int up, int left, int step) { /* of 1000 */
    int n = 0, all = 0, at;
    for (at = 173; at < SCREEN_PIXELS; at += step) {
        const int line = at / SCREEN_W + up;
        const uint32_t now = palette_now[screen[at]];
        uint32_t there;
        if (line >= r->h) continue;
        there = r->px[line * r->w + left + at % SCREEN_W];
        if (!(there >> 24)) continue;
        all++;
        n += near_colour(now, there) && (now & 0xffffff);
    }
    return all * step > 25000 ? n * 1000 / all : 0;
}

/* The best of these places. It keeps the last one unless another is better by more than chance. */
static void try_places(View *best, const View *last, Room *r, const uint8_t *screen, int up, int up_to, int left,
                       int left_to) {
    int u, l;
    for (u = up < r->first ? r->first : up; u <= up_to && u <= r->last; u++)
        for (l = left < 0 ? 0 : left; l <= left_to && l <= r->w - SCREEN_W; l++) {
            int n = fit(r, screen, u, l, CLOSELY);
            if (r == last->room && u == last->up && l == last->left) n += 15;
            if (n > best->fits) *best = (View){r, u, l, n};
        }
}

/* In the large room: roughly first, then around the best place. */
static void search_large_room(View *best, const View *last, Room *r, const uint8_t *screen) {
    int up, left, most = 0, u = 0, l = 0;
    for (up = 0; up <= r->last; up += 4)
        for (left = 0; left <= r->w - SCREEN_W; left += 4) {
            int n = fit(r, screen, up, left, ROUGHLY);
            if (n > most) {
                most = n;
                u = up;
                l = left;
            }
        }
    if (most > 450) try_places(best, last, r, screen, u - 3, u + 3, l - 3, l + 3);
}

static int find_view(View *view, const uint8_t *screen) {
    static View last;
    static int pictures;
    View best = {NULL, 0, 0, 0};
    Room *r;
    if (last.room) { /* where it was, or a little further */
        const int far = last.room->w > SCREEN_W ? 8 : 0;
        try_places(&best, &last, last.room, screen, last.up - 8, last.up + 8, last.left - far, last.left + far);
    }
    if (best.fits < 640) {
        best = last = (View){NULL, 0, 0, 0};
        pictures++;
        for (r = rooms; r < rooms + ROOMS; r++) {
            if (!r->px) continue;
            if (r->w == SCREEN_W)
                try_places(&best, &last, r, screen, r->first, r->last, 0, 0);
            else if (pictures % 8 == 0)
                search_large_room(&best, &last, r, screen);
        }
        if (best.fits < 740) return 0;
        memset(best.room->times, 0, (size_t)(best.room->w * best.room->h));
    }
    *view = last = best;
    return 1;
}

/* ------------------------------------------------------------------ the picture */
static void learn_usual(uint8_t *usual, uint8_t *times, uint8_t now) {
    if (*usual == now)
        *times += *times < 200;
    else if (*times)
        --*times;
    else {
        *usual = now;
        *times = 1;
    }
}

int room_picture(uint32_t *out, const uint8_t *screen) {
    View view;
    int x, y, row;
    if (!find_view(&view, screen)) return 0;
    enhance_what = "room";
    for (y = 0; y < SCREEN_H; y++) {
        const Room *r = view.room;
        const int line = y + view.up < r->h ? y + view.up : r->h - 1, at = line * r->w + view.left;
        const uint8_t *now = screen + y * SCREEN_W;
        for (x = 0; x < SCREEN_W; x++) {
            const uint32_t there = r->px[at + x], dos = palette_now[now[x]];
            uint8_t *usual = &r->usual[at + x], *times = &r->times[at + x];
            int bare;
            learn_usual(usual, times, now[x]);
            bare = *times < 4 || *usual == now[x] || !near_colour(palette_now[*usual], there);
            out[x] = there >> 24 && same_colour(dos, there) && bare ? there | 0xff000000u : dos;
        }
        for (row = 1; row < ENH_PER_DOS_LINE; row++) memcpy(out + row * ENH_W, out, ENH_W * sizeof *out);
        out += ENH_PER_DOS_LINE * ENH_W;
    }
    return 1;
}
