/* What a filter does to the picture, found by looking: a plain grey one tells its lines and dots, and white points
 * where everything moves to. That is its curve, as a polynomial of the third degree through them. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rt.h"
#include "app.h"
#include "video.h"

#define LINES  240
#define WIDEST 430
#define TERMS  10
#define PASSES 4 /* some filters look back at the pictures before */
/* the white points: 3 x 3 pixels, so far apart, from there */
#define APART         24
#define FIRST_X       13
#define FIRST_Y       12
#define ENOUGH_POINTS 40

static uint32_t px[WIDEST * LINES];

static const uint32_t *filtered(int w, SDL_Rect where, int *W, int *H) {
    int i;
    for (i = 0; i < PASSES; i++) video_draw(px, w, LINES, where, setting[S_SCALING], 1);
    return video_read(W, H);
}

static void draw_points(int w) {
    int x, y, i, j;
    for (i = 0; i < w * LINES; i++) px[i] = 0xff000000u;
    for (y = FIRST_Y; y < LINES - 4; y += APART)
        for (x = FIRST_X; x < w - 8; x += APART)
            for (j = -1; j < 2; j++)
                for (i = -1; i < 2; i++) px[(y + j) * w + x + i] = 0xffffffffu;
}

static void terms_of(double t[TERMS], double x, double y) {
    const double all[TERMS] = {1, x, y, x * x, x * y, y * y, x * x * x, x * x * y, x * y * y, y * y * y};
    memcpy(t, all, sizeof all);
}

/* The middle of the light within `half` pixels. 0: there is hardly any, the point is off the glass. */
static int middle_of_light(const uint32_t *image, int W, int H, double x, double y, double half, double *mx,
                           double *my) {
    double all = 0, sum_x = 0, sum_y = 0;
    int X, Y;
    for (Y = (int)(y - half); Y < y + half; Y++)
        for (X = (int)(x - half); X < x + half; X++) {
            uint32_t c;
            double light;
            if (X < 0 || Y < 0 || X >= W || Y >= H) continue;
            c = image[(size_t)Y * (size_t)W + (size_t)X];
            light = (double)((c & 255) + (c >> 8 & 255) + (c >> 16 & 255)) - 90;
            if (light <= 0) continue;
            all += light;
            sum_x += light * (X + 0.5);
            sum_y += light * (Y + 0.5);
        }
    if (all < 2000) return 0;
    *mx = sum_x / all;
    *my = sum_y / all;
    return 1;
}

/* Least squares: the normal equations, with two right sides, across and down. */
typedef double Equations[TERMS][TERMS + 2];

static void solve(Equations a) { /* Gauss and Jordan */
    int i, j, k;
    for (i = 0; i < TERMS; i++) {
        for (k = i, j = i + 1; j < TERMS; j++)
            if (fabs(a[j][i]) > fabs(a[k][i])) k = j;
        for (j = 0; j < TERMS + 2; j++) {
            double t = a[i][j];
            a[i][j] = a[k][j];
            a[k][j] = t;
        }
        if (fabs(a[i][i]) < 1e-12) {
            a[i][i] = 1;
            a[i][TERMS] = a[i][TERMS + 1] = 0;
            continue;
        }
        for (k = 0; k < TERMS; k++) {
            double f = a[k][i] / a[i][i];
            if (k == i) continue;
            for (j = i; j < TERMS + 2; j++) a[k][j] -= f * a[i][j];
        }
    }
}

static void fit_curve(Equations a, const uint32_t *image, int w, SDL_Rect r, int W, int H) {
    double worst = 0, t[TERMS];
    int x, y, i, j, n = 0;
    memset(a, 0, sizeof(Equations));
    for (y = FIRST_Y; y < LINES - 4; y += APART)
        for (x = FIRST_X; x < w - 8; x += APART) {
            const double from_x = r.x + (x + 0.5) * r.w / w, from_y = r.y + (y + 0.5) * r.h / LINES;
            double to_x, to_y, moved;
            if (!middle_of_light(image, W, H, from_x, from_y, 11.0 * r.w / w, &to_x, &to_y)) continue;
            terms_of(t, (to_x - r.x) / r.w - 0.5, (to_y - r.y) / r.h - 0.5);
            for (i = 0; i < TERMS; i++) {
                for (j = 0; j < TERMS; j++) a[i][j] += t[i] * t[j];
                a[i][TERMS] += t[i] * (from_x - to_x);
                a[i][TERMS + 1] += t[i] * (from_y - to_y);
            }
            n++;
            moved = fmax(fabs(from_x - to_x), fabs(from_y - to_y));
            if (moved > worst) worst = moved;
        }
    if (n < ENOUGH_POINTS) memset(a, 0, sizeof(Equations));
    solve(a);
    if (rt_cfg.verbose || script_frames)
        fprintf(stderr, "[filter] %d: %d points, moved by up to %.1f pixels\n", setting[S_FILTER], n, worst);
}

static int16_t sixteenths(double pixels) { return (int16_t)lrint(fmax(-32000, fmin(32000, pixels * 16))); }

static void apply_curve(Glass *g, Equations a) {
    int16_t *from = g->from;
    double t[TERMS];
    int x, y, i;
    for (y = 0; y < g->H; y++)
        for (x = 0; x < g->W; x++) {
            double across = 0, down = 0;
            terms_of(t, (x + 0.5 - g->x) / g->w - 0.5, (y + 0.5 - g->y) / g->h - 0.5);
            for (i = 0; i < TERMS; i++) {
                across += t[i] * a[i][TERMS] / a[i][i];
                down += t[i] * a[i][TERMS + 1] / a[i][i];
            }
            *from++ = sixteenths(across);
            *from++ = sixteenths(down);
        }
}

const Glass *glass_of(GlassMemory *memory, int w, SDL_Rect r, int W, int H) {
    const int key[7] = {W, H, setting[S_FILTER], w, r.x, r.w, r.h};
    const size_t size = (size_t)W * (size_t)H * 4;
    Glass *g = &memory->glass;
    Equations curve;
    int i;
    if (!setting[S_FILTER] || w > WIDEST) return NULL;
    if (!memcmp(memory->key, key, sizeof key)) return g->from ? g : NULL;
    memcpy(memory->key, key, sizeof key);
    free(g->from);
    free(g->light);
    *g = (Glass){r.x, r.y, r.w, r.h, W, H, w, malloc(size), malloc(size)};
    if (!g->from || !g->light) {
        free(g->from);
        g->from = NULL;
        return NULL;
    }
    for (i = 0; i < w * LINES; i++) px[i] = 0xff000000u | GLASS_LIGHT * 0x10101u;
    memcpy(g->light, filtered(w, r, &W, &H), size);
    draw_points(w);
    fit_curve(curve, filtered(w, r, &W, &H), w, r, W, H);
    apply_curve(g, curve);
    return g;
}
