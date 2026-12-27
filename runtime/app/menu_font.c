/* The settings menu's letters: from their outlines (menu_font.inc) to distances, which are smooth at any size, and
 * the light on them. As in the game's pictures they lean a little, are wider at the top, and have a pale edge to the
 * upper left and an orange one to the lower right. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "menu_paint.h"

#include "menu_font.inc" /* outlines[] */

#define CAPITAL 20.0f      /* units of the outlines */
#define NARROW  (1 / 1.2f) /* they are in the DOS version's pixels, which are higher than wide */
#define LEAN    1.5f
#define TAPER   0.09f
#define THICKER 0.9f /* fine pixels */
#define GAP     2.2f

#define FINE (GLYPH_FINE / CAPITAL)

/* ------------------------------------------------------------------ the outline */
#define MOST_NUMBERS 24

typedef struct {
    char what; /* b o p */
    int take_away, n;
    float at[MOST_NUMBERS];
} Part;

static const char *read_part(const char *s, Part *p) { /* NULL: that was all */
    while (*s == ' ') s++;
    if (!*s) return NULL;
    p->take_away = *s >= 'A' && *s <= 'Z';
    p->what = (char)(*s++ | 0x20);
    for (p->n = 0; p->n < MOST_NUMBERS; p->n++) {
        char *end;
        const float v = strtof(s, &end);
        if (end == s) break;
        p->at[p->n] = v;
        s = end;
    }
    return s;
}

static int is_in_polygon(const float *p, int n, float x, float y) {
    int inside = 0, i, j;
    for (i = 0, j = n - 2; i < n; j = i, i += 2)
        if ((p[i + 1] > y) != (p[j + 1] > y) && x < (p[j] - p[i]) * (y - p[i + 1]) / (p[j + 1] - p[i + 1]) + p[i])
            inside = !inside;
    return inside;
}

static int is_in(const Part *p, float x, float y) {
    const float *a = p->at;
    if (p->what == 'p') return is_in_polygon(a, p->n, x, y);
    if (p->what == 'o') {
        const float u = (2 * x - a[0] - a[2]) / (a[2] - a[0]), v = (2 * y - a[1] - a[3]) / (a[3] - a[1]);
        return u * u + v * v <= 1;
    }
    return x >= a[0] && x < a[2] && y >= a[1] && y < a[3];
}

/* The place in the outline of a fine pixel, without the leaning. */
static void straight(float *x, float *y, float w) {
    float up;
    *y = (*y + 0.5f - 3 * GLYPH_EDGE) / FINE;
    up = (CAPITAL / 2 - *y) / (CAPITAL / 2);
    *x = (*x + 0.5f - GLYPH_EDGE) / FINE / NARROW - LEAN / 2 * up;
    *x = w / 2 + (*x - w / 2) / (1 + TAPER * up);
}

static void fill(uint8_t *inside, int w, int h, const char *shape, float letter_w) {
    Part p;
    int x, y;
    while ((shape = read_part(shape, &p)))
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++) {
                float u = (float)x, v = (float)y;
                straight(&u, &v, letter_w);
                if (is_in(&p, u, v)) inside[y * w + x] = !p.take_away;
            }
}

/* ------------------------------------------------------------------ distances */
/* For each pixel: how far it is to the nearest one that is (what = 1) or is not (0) inside. Right up to `reach`. */
static void find_distances(const uint8_t *inside, int w, int h, int what, float *column, float *to) {
    const int reach = GLYPH_EDGE;
    int x, y, i;
    for (x = 0; x < w; x++) { /* first straight up and down */
        float d = 1e3f;
        for (y = 0; y < h; y++) column[y * w + x] = d = inside[y * w + x] == what ? 0 : d + 1;
        d = 1e3f;
        for (y = h - 1; y >= 0; y--) {
            d = inside[y * w + x] == what ? 0 : d + 1;
            if (d < column[y * w + x]) column[y * w + x] = d;
        }
    }
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            float best = 1e6f;
            for (i = x < reach ? 0 : x - reach; i < w && i <= x + reach; i++) {
                const float up = column[y * w + i], d = (float)((i - x) * (i - x)) + up * up;
                if (d < best) best = d;
            }
            to[y * w + x] = sqrtf(best);
        }
}

static void soften(float *v, float *spare, int w, int h, int times) {
    int x, y;
    while (times--) {
        memcpy(spare, v, sizeof *v * (size_t)(w * h));
        for (y = 1; y < h - 1; y++)
            for (x = 1; x < w - 1; x++) {
                const float *q = spare + y * w + x;
                v[y * w + x] = (q[0] + q[-1] + q[1] + q[-w] + q[w] + q[-w - 1] + q[-w + 1] + q[w - 1] + q[w + 1]) / 9;
            }
    }
}

/* ------------------------------------------------------------------ the light, from the upper left */
static float between_0_and_1(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static void find_light(const float *distance, const float *slope, int w, int h, float *light) {
    int x, y;
    for (y = 1; y < h - 1; y++)
        for (x = 1; x < w - 1; x++) {
            const int at = y * w + x;
            const float right = (slope[at + 1] - slope[at - 1]) / 2, down = (slope[at + w] - slope[at - w]) / 2;
            const float facing = -(0.6f * right + 0.8f * down) / (sqrtf(right * right + down * down) + 0.12f);
            const float depth = -distance[at];
            const float pale = between_0_and_1(facing * 1.3f - 0.2f) * between_0_and_1(1 - fabsf(depth - 6) / 6);
            const float orange = between_0_and_1(-facing * 1.5f - 0.35f) * between_0_and_1(1 - (depth - 4) / 8);
            light[at] = pale - orange;
        }
}

/* ------------------------------------------------------------------ */
static int make(Glyph *g, const char *shape, float letter_w) {
    const int w = (int)(letter_w * NARROW * FINE) + 2 * GLYPH_EDGE,
              h = GLYPH_FINE + 5 * GLYPH_EDGE; /* 3 above, 2 below */
    const size_t n = (size_t)(w * h);
    uint8_t *inside = calloc(n, 1);
    float *all = calloc(n, 5 * sizeof *all);
    float *distance = all, *light = all + n, *slope = all + 2 * n, *spare = all + 3 * n, *other = all + 4 * n;
    size_t i;
    if (!inside || !all) {
        free(inside);
        free(all);
        return 0;
    }
    fill(inside, w, h, shape, letter_w);
    find_distances(inside, w, h, 1, spare, distance);
    find_distances(inside, w, h, 0, spare, other);
    for (i = 0; i < n; i++) distance[i] += (inside[i] ? 0.5f : -0.5f) - other[i] - THICKER;
    soften(distance, spare, w, h, 1);
    memcpy(slope, distance, n * sizeof *slope);
    soften(slope, spare, w, h, 3);
    find_light(distance, slope, w, h, light);
    free(inside);
    *g = (Glyph){(letter_w * NARROW + GAP) / CAPITAL, w, h, distance, light};
    return 1;
}

const Glyph *menu_glyph(int c, int small) { /* made when it is first needed */

    enum { LETTERS = sizeof outlines / sizeof *outlines };

    static Glyph glyphs[LETTERS];
    int i, pass;
    for (pass = 0; pass < 2; pass++) {
        const int is_small = c >= 'a' && c <= 'z';
        for (i = 0; i < LETTERS && (small || !is_small); i++)
            if (outlines[i].c == c)
                return glyphs[i].distance || make(&glyphs[i], outlines[i].shape, outlines[i].w) ? &glyphs[i] : NULL;
        if (is_small) c += 'A' - 'a';
    }
    return NULL;
}
