/* The players on the player selection are the DOS version's, which have no shadow there. The Saturn's have it in the
 * picture: what is dark there, low, and further out than the outline around the DOS figure. Without that disc, the
 * figure itself laid flat. */
#include <stdlib.h>
#include <string.h>
#include "sprites.h"

#define MOST_W 420
#define MOST_H 260

int shadows_solid;

typedef uint8_t Map[MOST_H][MOST_W];

/* Both pictures, one on the other, with a border of nothing. */
typedef struct {
    const Drawn *dos;
    const Sprite *console;
    int left, top, w, h; /* from the DOS picture's corner */
    int feet;            /* its lowest line */
    int highest;         /* no shadow above this */
} Area;

int is_figure(const Drawn *d) { return d->file == FILE_FLUFF && d->set >= 5 && d->set <= 21; }

static int figure_at(const Drawn *d, int x, int y) {
    return x >= 0 && x < d->w && y >= 0 && y < d->h && d->px[y * d->w + x];
}

static void lay_flat(uint8_t *shade, const Drawn *d, int top, int feet) {
    int x, y;
    for (y = top; y <= feet; y++)
        for (x = 0; x < d->w; x++) {
            const int up = feet - y, X = x + up / 5, Y = feet + 2 - up / 9;
            if (figure_at(d, x, y) && ON_SCREEN(d->x + X, d->y + Y) && !figure_at(d, X, Y))
                shade[(d->y + Y) * 320 + d->x + X] = 1;
        }
}

/* Black, or white: some of Elmer's are, by mistake. */
static int is_shadow_colour(const uint8_t *c) {
    return (c[0] < 40 && c[1] < 40 && c[2] < 40) || (c[0] > 235 && c[1] > 235 && c[2] > 235);
}

static int touches_figure(const Drawn *d, int x, int y) {
    int i, j;
    for (j = -1; j <= 1; j++)
        for (i = -1; i <= 1; i++)
            if (figure_at(d, x + i, y + j)) return 1;
    return 0;
}

/* dark: could be shadow. sure: and is not the outline around the figure. */
static void find_dark(const Area *a, Map dark, Map sure) {
    const Sprite *s = a->console;
    int x, y;
    for (y = 0; y < a->h; y++)
        for (x = 0; x < a->w; x++) {
            const int X = x + a->left, Y = y + a->top, u = X - s->dx, v = Y - s->dy;
            const int c = u >= 0 && u < s->w && v >= 0 && v < s->h ? s->px[v * s->w + u] : 0;
            dark[y][x] = c && Y >= a->highest && !figure_at(a->dos, X, Y) && is_shadow_colour(s->palette + 3 * c);
            sure[y][x] = dark[y][x] && !touches_figure(a->dos, X, Y);
        }
}

static int neighbours(Map m, int x, int y) { return m[y][x - 1] + m[y][x + 1] + m[y - 1][x] + m[y + 1][x]; }

#define FOR_INSIDE(area)                \
    for (y = 1; y < (area)->h - 1; y++) \
        for (x = 1; x < (area)->w - 1; x++)

static void drop_specks(const Area *a, Map m) {
    static Map was;
    int x, y;
    memcpy(was, m, sizeof was);
    FOR_INSIDE(a)
    if (m[y][x] && neighbours(was, x, y) < 2) m[y][x] = 0;
}

/* The connected patch at x, y, taken out of `left`: its places, how many, and its lowest line. */
static int take_patch(const Area *a, Map left, int x, int y, int *places, int *lowest) {
    static int stack[MOST_H * MOST_W];
    int depth = 0, n = 0, i, j;
    *lowest = 0;
    stack[depth++] = y * MOST_W + x;
    left[y][x] = 0;
    while (depth) {
        const int at = stack[--depth], u = at % MOST_W, v = at / MOST_W;
        places[n++] = at;
        if (v > *lowest) *lowest = v;
        for (j = v - 1; j <= v + 1; j++)
            for (i = u - 1; i <= u + 1; i++) {
                if (j < 1 || j >= a->h - 1 || i < 1 || i >= a->w - 1 || !left[j][i]) continue;
                left[j][i] = 0;
                stack[depth++] = j * MOST_W + i;
            }
    }
    return n;
}

/* Only what lies on the ground, not the outline of a hand that is elsewhere in the console's picture: the largest
 * patch down there, and those of a quarter of it or more. Its highest line, or -1: no shadow in that one. */
static int keep_ground(const Area *a, Map m) {
    static Map was, left;
    static int places[MOST_H * MOST_W];
    int largest = 0, highest = a->h, pass, x, y, i, n, lowest;
    memcpy(was, m, sizeof was);
    memset(m, 0, sizeof(Map));
    for (pass = 0; pass < 2; pass++) {
        memcpy(left, was, sizeof left);
        FOR_INSIDE(a) {
            if (!left[y][x]) continue;
            n = take_patch(a, left, x, y, places, &lowest);
            if (lowest + a->top < a->feet - 5) continue;
            if (!pass) {
                if (n > largest) largest = n;
                continue;
            }
            if (n * 4 < largest) continue;
            for (i = 0; i < n; i++) {
                m[places[i] / MOST_W][places[i] % MOST_W] = 1;
                if (places[i] / MOST_W < highest) highest = places[i] / MOST_W;
            }
        }
    }
    return largest < 12 ? -1 : highest;
}

static void grow_to_figure(const Area *a, Map m, Map dark) {
    static Map was;
    int i, x, y;
    for (i = 0; i < 3; i++) {
        memcpy(was, m, sizeof was);
        FOR_INSIDE(a)
        if (dark[y][x] && neighbours(was, x, y)) m[y][x] = 1;
    }
}

/* Where the legs stand differently the floor shone through: what is closed in on three sides is closed. */
static void close_gaps(const Area *a, Map m) {
    static const int8_t sides[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    static Map was;
    int i, k, x, y;
    for (i = 0; i < 4; i++) {
        memcpy(was, m, sizeof was);
        FOR_INSIDE(a) {
            const int X = x + a->left, Y = y + a->top;
            int closed = 0;
            if (was[y][x] || Y < a->highest || figure_at(a->dos, X, Y) || !neighbours(was, x, y)) continue;
            for (k = 0; k < 4; k++)
                closed +=
                    was[y + sides[k][1]][x + sides[k][0]] || figure_at(a->dos, X + sides[k][0], Y + sides[k][1]);
            if (closed >= 3) m[y][x] = 1;
        }
    }
}

static int with_border(int from, int to, int other_from, int other_to, int *start) {
    *start = (other_from < from ? other_from : from) - 2;
    return (other_to > to ? other_to : to) + 2 - *start;
}

void add_player_shadow(uint8_t *shade, const Drawn *d, const Sprite *console) {
    static Map dark, shadow;
    Area a = {d, console};
    int first = d->h, x, y, highest;
    a.feet = -1;
    for (y = 0; y < d->h; y++)
        for (x = 0; x < d->w; x++)
            if (d->px[y * d->w + x]) {
                if (y < first) first = y;
                a.feet = y;
            }
    if (a.feet < 0 || (d->set == 5 && d->frame < 20)) return; /* Bugs in his hole has none */
    if (!console->px) {
        lay_flat(shade, d, first, a.feet);
        return;
    }
    a.w = with_border(0, d->w, console->dx, console->dx + console->w, &a.left);
    a.h = with_border(0, d->h, console->dy, console->dy + console->h, &a.top);
    if (a.w > MOST_W || a.h > MOST_H) return;
    a.highest = first + (a.feet - first + 1) * 3 / 5;
    find_dark(&a, dark, shadow);
    drop_specks(&a, shadow);
    if ((highest = keep_ground(&a, shadow)) < 0) {
        lay_flat(shade, d, a.highest, a.feet);
        return;
    }
    for (y = 0; y < highest && y < a.h; y++) memset(dark[y], 0, sizeof dark[y]);
    if (highest + a.top > a.highest) a.highest = highest + a.top;
    grow_to_figure(&a, shadow, dark);
    close_gaps(&a, shadow);
    FOR_INSIDE(&a) {
        const int X = d->x + x + a.left, Y = d->y + y + a.top;
        if (shadow[y][x] && ON_SCREEN(X, Y)) shade[Y * 320 + X] = 1;
    }
}
