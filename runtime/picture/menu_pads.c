/* The DOS version's controllers have a red, yellow, green or violet outline, in this order in each size (pictures 26
 * to 41 of set 0, 0 to 3 of set 27). The players' colours are others: cyan, for which violet stands, then red, yellow
 * and green (player_colour). */
#include <stddef.h>
#include "rt.h"
#include "sprites.h"

#define COLOURS 4

static int outline_of(const Drawn *d) { /* 0 to 3, or -1: no controller */
    if (drawn_is(d, FILE_FLUFF, 0) && d->frame >= 26 && d->frame < 42) return (d->frame - 26) % COLOURS;
    if (drawn_is(d, FILE_FLUFF, PADS_CORNER_SET) && d->frame < COLOURS) return d->frame;
    return -1;
}

static int player_of(const Drawn *d, const uint8_t *screen) { /* 1 to 4, if it is one and is what the screen shows */
    const int outline = outline_of(d);
    int all = 0, same = 0, x, y;
    if (outline < 0) return 0;
    for (y = 0; y < d->h; y += 2)
        for (x = y / 2 % 3; x < d->w; x += 3) {
            const int X = d->x + x, Y = d->y + y;
            const uint8_t c = d->px[y * d->w + x];
            if (!c || !ON_SCREEN(X, Y)) continue;
            all++;
            same += screen[Y * 320 + X] == c;
        }
    return all > 20 && same * 10 > all * 7 ? 1 + (outline + 1) % COLOURS : 0;
}

static const DrawnList *shown(const uint8_t *screen) {
    int back, i;
    for (back = 0; back < 2; back++) {
        const DrawnList *list = sprites_drawn(back);
        for (i = 0; i < list->n; i++)
            if (player_of(&list->all[i], screen)) return list;
    }
    return NULL;
}

int pads_seen(const uint8_t *screen) { return shown(screen) != NULL; }

static int is_empty(const Drawn *d, int x, int y) {
    return x < 0 || x >= d->w || y < 0 || y >= d->h || !d->px[y * d->w + x];
}

static int is_edge(const Drawn *d, int x, int y) {
    return !is_empty(d, x, y) &&
           (is_empty(d, x - 1, y) || is_empty(d, x + 1, y) || is_empty(d, x, y - 1) || is_empty(d, x, y + 1));
}

static int is_outline(const Drawn *d, int x, int y) { /* two pixels wide */
    return is_edge(d, x, y) || is_edge(d, x - 1, y) || is_edge(d, x + 1, y) || is_edge(d, x, y - 1) ||
           is_edge(d, x, y + 1);
}

static int brightest(uint32_t rgb, int *least) {
    int most = 0, shift;
    *least = 255;
    for (shift = 0; shift < 24; shift += 8) {
        const int c = (int)(rgb >> shift & 255);
        if (c > most) most = c;
        if (c < *least) *least = c;
    }
    return most;
}

void pads_paint(const Canvas *canvas) {
    static uint8_t full[256]; /* how light each colour has been: less is a fade */
    const DrawnList *list = shown(canvas->screen);
    int i, k, x, y;
    for (i = 0; list && i < list->n; i++) {
        const Drawn *d = &list->all[i];
        const int player = player_of(d, canvas->screen);
        if (!player) continue;
        for (y = 0; y < d->h; y++)
            for (x = 0; x < d->w; x++) {
                const int X = d->x + x, Y = d->y + y;
                const uint8_t c = d->px[y * d->w + x];
                uint32_t rgb = 0xff000000u;
                int most, least;
                if (!c || !ON_SCREEN(X, Y) || canvas->screen[Y * 320 + X] != c || !is_outline(d, x, y)) continue;
                most = brightest(canvas->palette[c], &least);
                if ((most - least) * 5 < most * 2) continue; /* its grey */
                if (most > full[c]) full[c] = (uint8_t)most;
                for (k = 0; k < 3; k++)
                    rgb |= (uint32_t)(player_colour[player][k] * (full[c] ? most * 256 / full[c] : 0) >> 8)
                           << (16 - 8 * k);
                canvas_put(canvas, Y * 320 + X, rgb);
            }
    }
}
