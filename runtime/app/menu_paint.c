/* Painting the settings menu (menu_paint.h). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu_paint.h"
#include "settings.h"

/* ------------------------------------------------------------------ the window */
static uint32_t *out;
static int out_w, out_h;
static float X0, Y0, U; /* the television's corner, and how large one of its units is */

void paint_on(uint32_t *rgba, int w, int h) {
    out = rgba;
    out_w = w;
    out_h = h;
    U = (float)h / BOARD_H;
    if ((float)w / BOARD_W < U) U = (float)w / BOARD_W;
    X0 = floorf(((float)w - BOARD_W * U) / 2);
    Y0 = floorf(((float)h - BOARD_H * U) / 2);
    menu_art_load();
}

int paint_inside(const Area *a, float x, float y) {
    const float u = (x - X0) / U, v = (y - Y0) / U;
    return U > 0 && u >= a->x && u < a->x + a->w && v >= a->y && v < a->y + a->h;
}

/* ------------------------------------------------------------------ the words' pixels
 * What is written goes on a layer of large pixels first, those of the main menu. From there onto the picture; with a
 * filter as that would show it: bent as its screen is, with its lines and dots (glass.c finds out how). */
static const Glass *glass;

void menu_glass(const Glass *g) { glass = g; }

void paint_through_glass(float *x, float *y) {
    const int16_t *from;
    if (!glass || *x < 0 || *y < 0 || *x >= (float)glass->W || *y >= (float)glass->H) return;
    from = glass->from + 2 * ((size_t)*y * (size_t)glass->W + (size_t)*x);
    *x += (float)from[0] / 16;
    *y += (float)from[1] / 16;
}

static uint32_t cells[MENU_FINE_PIXELS * MENU_FINE_PIXELS * 3 / 4];

static struct {
    uint32_t *out;
    int w, h;
    float X0, Y0, U;
} window; /* while the words are written: where they will go */

void paint_words_begin(int across) {
    window.out = out;
    window.w = out_w;
    window.h = out_h;
    window.X0 = X0;
    window.Y0 = Y0;
    window.U = U;
    out = cells;
    out_w = across;
    out_h = across * 3 / 4;
    X0 = Y0 = 0;
    U = (float)across / BOARD_W;
    memset(cells, 0, (size_t)(out_w * out_h) * sizeof *cells);
}

/* Of the window, each pixel's cell: a layer as large as it is. NULL: no memory. */
static uint32_t *enlarge(int across, int down, int left, int top, int w, int h) {
    static uint32_t *layer;
    static size_t room;
    const size_t n = (size_t)out_w * (size_t)out_h;
    int x, y;
    if (room < n) {
        free(layer);
        layer = malloc(n * sizeof *layer);
        room = layer ? n : 0;
    }
    if (!layer) return NULL;
    memset(layer, 0, n * sizeof *layer);
    for (y = top < 0 ? 0 : top; y < top + h && y < out_h; y++)
        for (x = left < 0 ? 0 : left; x < left + w && x < out_w; x++)
            layer[(size_t)y * (size_t)out_w + (size_t)x] =
                cells[(y - top) * down / h * across + (x - left) * across / w];
    return layer;
}

static void put_on_picture(const uint32_t *words) {
    int i, k;
    for (i = 0; i < out_w * out_h; i++) {
        const uint32_t c = words[i], was = out[i], rest = 255 - (c >> 24);
        if (!c) continue;
        out[i] = 0xff000000u;
        for (k = 0; k < 24; k += 8) {
            const uint32_t v = (was >> k & 255) * rest / 255 + (c >> k & 255);
            out[i] |= (v > 255 ? 255 : v) << k;
        }
    }
}

/* Four pixels of the layer around X, Y (in 1/16), by how near they are: times 256. */
static void add_sample(const uint32_t *from, int X, int Y, int sum[4]) {
    const uint32_t *p = from + (size_t)(Y >> 4) * (size_t)out_w + (X >> 4), *q = p + out_w;
    const int a = X & 15, b = Y & 15;
    int k;
    for (k = 0; k < 4; k++) {
        const int shift = 8 * k;
        sum[k] += ((int)(p[0] >> shift & 255) * (16 - a) + (int)(p[1] >> shift & 255) * a) * (16 - b) +
                  ((int)(q[0] >> shift & 255) * (16 - a) + (int)(q[1] >> shift & 255) * a) * b;
    }
}

static int is_empty(const uint32_t *from, int left, int right, int Y) {
    const uint32_t *p = from + (size_t)(Y >> 4) * (size_t)out_w, *q = p + out_w;
    left >>= 4;
    right = (right >> 4) + 1;
    return !(p[left] | p[right] | q[left] | q[right]);
}

static void put_through_glass(const uint32_t *words) {
    const int soft = glass->w * 16 / glass->lines_w / 5; /* a little softer sideways */
    int x, y, k;
    for (y = glass->y < 0 ? 0 : glass->y; y < glass->y + glass->h && y < out_h; y++)
        for (x = glass->x < 0 ? 0 : glass->x; x < glass->x + glass->w && x < out_w; x++) {
            const size_t at = (size_t)y * (size_t)out_w + (size_t)x;
            const int X = x * 16 + glass->from[2 * at], Y = y * 16 + glass->from[2 * at + 1];
            const uint32_t was = out[at], light = glass->light[at];
            int sum[4] = {0};
            if (X < 32 || Y < 16 || X >= (out_w - 3) * 16 || Y >= (out_h - 2) * 16) continue;
            if (is_empty(words, X - soft, X + soft, Y)) continue;
            add_sample(words, X - soft, Y, sum);
            add_sample(words, X + soft, Y, sum);
            out[at] = 0xff000000u;
            for (k = 0; k < 24; k += 8) {
                const int v = (int)(was >> k & 255) * (512 * 255 - sum[3]) / (512 * 255) +
                              sum[k / 8] / 512 * (int)(light >> k & 255) / GLASS_LIGHT;
                out[at] |= (uint32_t)(v > 255 ? 255 : v < 0 ? 0 : v) << k;
            }
        }
}

void paint_words_end(void) {
    const int across = out_w, down = out_h;
    const uint32_t *words;
    out = window.out;
    out_w = window.w;
    out_h = window.h;
    X0 = window.X0;
    Y0 = window.Y0;
    U = window.U;
    words = enlarge(across, down, (int)X0, (int)Y0, (int)(BOARD_W * U + 0.5f), (int)(BOARD_H * U + 0.5f));
    if (!words) return;
    if (glass && glass->W == out_w && glass->H == out_h)
        put_through_glass(words);
    else
        put_on_picture(words);
}

static void blend(int x, int y, const float *rgb, float opacity) {
    uint32_t *o, was;
    if (x < 0 || y < 0 || x >= out_w || y >= out_h || opacity <= 0) return;
    if (opacity > 1) opacity = 1;
    o = out + y * out_w + x;
    was = *o;
#define MIXED(shift, c) ((uint32_t)((float)(was >> (shift) & 255) * (1 - opacity) + (c) * opacity + 0.5f) << (shift))
    *o = MIXED(24, 255) | MIXED(16, rgb[2]) | MIXED(8, rgb[1]) | MIXED(0, rgb[0]);
#undef MIXED
}

/* ------------------------------------------------------------------ words */
#define SPACE 0.5f /* of a capital's height */

const Ink INK_LIT = {{255, 199, 0}, {255, 247, 154}, {247, 146, 0}, 0},
          INK_DIM = {{158, 125, 16}, {178, 146, 52}, {142, 101, 12}, 0},
          INK_HELP = {{220, 232, 208}, {244, 250, 236}, {176, 198, 170}, 0},
          INK_BUTTON_LIT = {{255, 199, 0}, {255, 247, 154}, {247, 121, 0}, 1},
          INK_BUTTON_DIM = {{174, 121, 16}, {178, 146, 52}, {154, 81, 20}, 1};

static float whole_pixels(float units) { return floorf(units * U + 0.5f) / U; }

/* To the next letter. */
static float glyph_width(const Glyph *g, float size) { return whole_pixels((g ? g->w : SPACE) * size); }

float text_width(const char *s, float size) { return text_width_of(s, size, 0); }

float text_width_of(const char *s, float size, int small) {
    float w = 0;
    for (; *s; s++) w += glyph_width(menu_glyph(*s, small), size);
    return w;
}

typedef struct {
    float distance, light;
} GlyphPixel;

static GlyphPixel glyph_at(const Glyph *g, float x, float y) { /* in its pixels */
    const int i = (int)floorf(x -= 0.5f), j = (int)floorf(y -= 0.5f), at = j * g->fine_w + i;
    const float a = x - (float)i, b = y - (float)j;
    GlyphPixel p = {GLYPH_EDGE, 0};
    if (i < 0 || j < 0 || i >= g->fine_w - 1 || j >= g->fine_h - 1) return p;
#define BETWEEN(v) \
    ((v[at] * (1 - a) + v[at + 1] * a) * (1 - b) + (v[at + g->fine_w] * (1 - a) + v[at + g->fine_w + 1] * a) * b)
    p.distance = BETWEEN(g->distance);
    p.light = BETWEEN(g->light);
#undef BETWEEN
    return p;
}

/* left, foot: in the window; size: of a capital, there */
static void paint_glyph(const Glyph *g, float left, float foot, float size, const Ink *ink) {
    const float fine = GLYPH_FINE / size, x0 = left - GLYPH_EDGE / fine,
                y0 = foot - (GLYPH_FINE + 3 * GLYPH_EDGE) / fine;
    const int right = (int)(x0 + (float)g->fine_w / fine) + 1, bottom = (int)(y0 + (float)g->fine_h / fine) + 1;
    int i, j, k;
    for (j = (int)y0; j < bottom; j++)
        for (i = (int)x0; i < right; i++) {
            const GlyphPixel p = glyph_at(g, ((float)i + 0.5f - x0) * fine, ((float)j + 0.5f - y0) * fine);
            const float inside = 0.5f - p.distance / fine, *edge = p.light > 0 ? ink->light : ink->shade;
            float rgb[3];
            if (inside <= 0) continue;
            for (k = 0; k < 3; k++) rgb[k] = ink->body[k] + (edge[k] - ink->body[k]) * fabsf(p.light);
            blend(i, j, rgb, inside);
        }
}

/* Every letter begins at a whole pixel, and stands on one: the same ones always look the same. */
void text(float x, float y, float size, const Ink *ink, const char *s) {
    x = whole_pixels(x);
    y = whole_pixels(y);
    for (; *s; s++) {
        const Glyph *g = menu_glyph(*s, ink->small);
        if (g) paint_glyph(g, X0 + x * U, Y0 + y * U, size * U, ink);
        x += glyph_width(g, size);
    }
}

void text_middle(float x, float y, float size, const Ink *ink, const char *s) {
    text(x - text_width_of(s, size, ink->small) / 2, y, size, ink, s);
}

int text_wrapped(const TextBlock *b, const Ink *ink, const char *s) {
    char line[200];
    int lines = 0;
    for (; *s && lines < b->most; lines++) {
        const float y = b->y + b->step * (float)lines;
        int fits = 0, i;
        for (i = 0;; i++) {
            if (s[i] && s[i] != ' ') continue;
            snprintf(line, sizeof line, "%.*s", i, s);
            if (fits && text_width(line, b->size) > b->w) break;
            fits = i;
            if (!s[i]) break;
        }
        snprintf(line, sizeof line, "%.*s", fits, s);
        if (ink && b->centred)
            text_middle(b->x, y, b->size, ink, line);
        else if (ink)
            text(b->x, y, b->size, ink, line);
        s += fits;
        while (*s == ' ') s++;
    }
    return lines;
}

void paint_box(float x, float y, float w, float h, const float *rgb, float opacity) {
    const int right = (int)(X0 + (x + w) * U), bottom = (int)(Y0 + (y + h) * U);
    int i, j;
    for (j = (int)(Y0 + y * U); j < bottom; j++)
        for (i = (int)(X0 + x * U); i < right; i++) blend(i, j, rgb, opacity);
}

/* ------------------------------------------------------------------ pictures, larger and smaller */
static float cubic(float t) {
    t = fabsf(t);
    if (t < 1) return 1.5f * t * t * t - 2.5f * t * t + 1;
    return t < 2 ? -0.5f * t * t * t + 2.5f * t * t - 4 * t + 2 : 0;
}

static int clamped(int i, int n) { return i < 0 ? 0 : i >= n ? n - 1 : i; }

/* The colour at u, v, and how opaque it is, 0 to 1. channels: 4 = with alpha, and nothing beyond the edges. */
static void sample_smooth(const Image *im, int channels, float u, float v, float to[4]) {
    const int i = (int)floorf(u -= 0.5f), j = (int)floorf(v -= 0.5f);
    int x, y, c;
    for (c = 0; c < 4; c++) to[c] = 0;
    for (y = j - 1; y < j + 3; y++)
        for (x = i - 1; x < i + 3; x++) {
            const uint8_t *q = im->px + (clamped(y, im->h) * im->w + clamped(x, im->w)) * channels;
            const float near_it = cubic(v - (float)y) * cubic(u - (float)x);
            float part = near_it;
            if (channels == 4) {
                if (x < 0 || y < 0 || x >= im->w || y >= im->h) continue;
                part *= (float)q[3] / 255;
            }
            for (c = 0; c < 3; c++) to[c] += part * (float)q[c];
            to[3] += part;
        }
    if (to[3] <= 0.001f) return;
    for (c = 0; c < 3; c++) {
        to[c] /= to[3];
        to[c] = to[c] < 0 ? 0 : to[c] > 255 ? 255 : to[c];
    }
}

void paint_gun(float x, float y, float room) {
    const Image *gun = &menu_gun;
    const float w = gun->h > gun->w ? room * 0.68f : room; /* the PlayStation's stands higher */
    float k, h;
    int i, j, left, top;
    if (!gun->px) return;
    x += room / 15 * sinf((float)SDL_GetTicks() / 160.0f);
    k = (float)gun->w / (w * U);
    h = (float)gun->h / k;
    left = (int)(X0 + x * U - w * U / 2);
    top = (int)(Y0 + y * U - h / 2);
    for (j = 0; j < (int)h; j++)
        for (i = 0; i < (int)(w * U); i++) {
            float c[4];
            sample_smooth(gun, 4, ((float)i + 0.5f) * k, ((float)j + 0.5f) * k, c);
            blend(left + i, top + j, c, (c[3] - 0.35f) * 3.3f);
        }
}

/* ------------------------------------------------------------------ the television */
/* The whole window with the board drawn as the game's picture is, filter and all (screen.c). */
static const uint32_t *filtered;

void menu_television(const uint32_t *rgba) { filtered = rgba; }

/* 320 x 240, and its place in the window; NULL: there is none like the main menu's. */
const uint32_t *menu_board(int w, int h, int *x, int *y, int *bw, int *bh) {
    static uint32_t px[320 * 240];
    const Image *b = &menu_board_image;
    uint32_t none;
    int i;
    paint_on(&none, w, h);
    if (!b->px || b->h != 240) return NULL;
    for (i = 0; i < 320 * 240; i++)
        px[i] = 0xff000000u | (uint32_t)b->px[i * 3] << 16 | (uint32_t)b->px[i * 3 + 1] << 8 | b->px[i * 3 + 2];
    *bw = (int)(BOARD_W * U + 0.5f);
    *bh = (int)(BOARD_H * U + 0.5f);
    *x = (int)X0;
    *y = (int)Y0;
    return px;
}

static float limited(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

/* A console's board: clean pixels, as the main menu. scale: of the window for one of its. */
static void board_pixel(float u, float v, float scale, float rgb[3]) {
    const Image *b = &menu_board_image;
    const int i = (int)floorf(u -= 0.5f), j = (int)floorf(v -= 0.5f);
    const float a = limited((u - (float)i - 0.5f) * scale + 0.5f), c = limited((v - (float)j - 0.5f) * scale + 0.5f);
    const int left = clamped(i, b->w), right = clamped(i + 1, b->w), top = clamped(j, b->h) * b->w,
              low = clamped(j + 1, b->h) * b->w;
    int k;
#define PX(at) ((float)b->px[(at) * 3 + k])
    for (k = 0; k < 3; k++)
        rgb[k] = (PX(top + left) * (1 - a) + PX(top + right) * a) * (1 - c) +
                 (PX(low + left) * (1 - a) + PX(low + right) * a) * c;
#undef PX
}

/* The DOS version's: smoothed. u, v: of 320 x 200. */
static void dos_board_pixel(float u, float v, float rgb[3]) {
    static const float taps[5][3] = {
        {0, 0, .36f}, {.45f, 0, .16f}, {-.45f, 0, .16f}, {0, .45f, .16f}, {0, -.45f, .16f}};
    static const float darker[3] = {0.72f, 0.80f, 0.74f};
    const Image *b = &menu_board_image;
    float c[4];
    int i, k;
    rgb[0] = rgb[1] = rgb[2] = 0;
    for (i = 0; i < 5; i++) {
        sample_smooth(b, 3, (u + taps[i][0]) * (float)b->w / 320, (v + taps[i][1]) * (float)b->h / 200, c);
        for (k = 0; k < 3; k++) rgb[k] += c[k] * taps[i][2];
    }
    if (rgb[1] > rgb[0] + 12 && rgb[1] > rgb[2] + 6 && v < 152 && u > 40 && u < 280) /* the glass: it is written on */
        for (k = 0; k < 3; k++) rgb[k] *= darker[k];
}

/* The three buttons, where the board has none: rounded, with a light on top. x, y: on the television. */
static void button_pixel(float x, float y, float rgb[3]) {
    enum { HALF_W = 187, HALF_H = 69, ROUND = 46, RIM = 7 };

    int i, k;
    for (i = 0; i < 3; i++) {
        const float X = x - menu_button_x[i], Y = y - (float)MENU_BUTTON_Y;
        const float a = fabsf(X) - (HALF_W - ROUND), b = fabsf(Y) - (HALF_H - ROUND);
        const float d = (a > 0 && b > 0 ? sqrtf(a * a + b * b) : a > b ? a : b) - ROUND; /* from its edge */
        const float inside = limited(0.5f - d * U), rim = limited(0.5f - (d - RIM) * U);
        const float down = (Y + HALF_H) / (2 * HALF_H), body[3] = {60 - 28 * down, 18 - 10 * down, 92 - 38 * down};
        float shine = 1 - fabsf(d + 11) / 5;
        if (d > RIM + 2) continue;
        if (shine < 0 || (Y > -20 && X > -150)) shine = 0;
        shine *= Y < -20 ? 0.55f : 0.35f;
        shine *= X < 0 ? 1 : limited(1 - X / 120);
        for (k = 0; k < 3; k++) {
            const float metal = (d < 3 ? 60 : 205 - 90 * down) - (k == 1 ? 8.0f : 0);
            const float plastic = body[k] + shine * ((k == 1 ? 120.0f : 210.0f) - body[k]);
            rgb[k] = rgb[k] * (1 - rim) + metal * rim;
            rgb[k] = rgb[k] * (1 - inside) + plastic * inside;
        }
    }
}

static void make_television(uint32_t *tv, int w, int h, int left, int top) {
    const Image *b = &menu_board_image;
    int x, y;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            const float u = ((float)x + 0.5f) * 320 / (float)w, v = ((float)y + 0.5f) / (float)h;
            const int needs_button = !menu_board_buttons && y > h * 4 / 5;
            float rgb[3] = {0, 40, 20};
            if (filtered) {
                const uint32_t c = filtered[clamped(top + y, out_h) * out_w + clamped(left + x, out_w)];
                rgb[0] = (float)(c & 255);
                rgb[1] = (float)(c >> 8 & 255);
                rgb[2] = (float)(c >> 16 & 255);
            } else if (b->px && b->h == 240)
                board_pixel(u, v * 240, (float)w / 320, rgb);
            else if (b->px)
                dos_board_pixel(u, v * 200, rgb);
            if (needs_button) button_pixel((float)x / U, (float)y / U, rgb);
            tv[y * w + x] = 0xff000000u | (uint32_t)rgb[2] << 16 | (uint32_t)rgb[1] << 8 | (uint32_t)rgb[0];
        }
}

void paint_television(void) { /* and black beside it */
    static uint32_t *tv;
    static int tv_w, tv_h, was_filtered;
    const int w = (int)(BOARD_W * U + 0.5f), h = (int)(BOARD_H * U + 0.5f), left = (int)X0, top = (int)Y0;
    int y, x;
    if (tv_w != w || tv_h != h || filtered || was_filtered) {
        was_filtered = filtered != NULL;
        free(tv);
        tv = malloc(sizeof *tv * (size_t)(w * h));
        tv_w = tv ? w : 0;
        tv_h = h;
        if (!tv) return;
        make_television(tv, w, h, left, top);
    }
    for (y = 0; y < out_h; y++)
        for (x = 0; x < out_w; x++) {
            const int u = x - left, v = y - top;
            out[y * out_w + x] = u >= 0 && u < w && v >= 0 && v < h ? tv[v * w + u] : 0xff000000u;
        }
}

/* ------------------------------------------------------------------ */
void paint_sample(const uint32_t *from, float x, float y, float w, float h) {
    static const float steel[3] = {190, 178, 184};
    const int pw = (int)(w * U), ph = (int)(h * U), left = (int)(X0 + x * U), top = (int)(Y0 + y * U);
    int i, j;
    if (pw <= 8 || ph <= 8) return;
    paint_box(x - 5, y - 5, w + 10, h + 10, steel, 0.9f);
    for (j = 0; j < ph; j++)
        for (i = 0; i < pw; i++) {
            const int u = (out_w - pw) / 2 + i, v = (out_h - ph) / 2 + j;
            if (left + i < out_w && top + j < out_h && u >= 0 && v >= 0)
                out[(top + j) * out_w + left + i] = from[v * out_w + u];
        }
}

void paint_fade(const uint32_t *from, uint32_t part) {
    const uint32_t rest = 256 - part;
    int i;
    for (i = 0; i < out_w * out_h; i++) {
        const uint32_t a = out[i], b = from[i];
        out[i] = 0xff000000u | (((a & 0xff00ffu) * part + (b & 0xff00ffu) * rest) >> 8 & 0xff00ffu) |
                 (((a & 0xff00u) * part + (b & 0xff00u) * rest) >> 8 & 0xff00u);
    }
}

/* A line at the top of the picture. */
void menu_say(uint32_t *rgba, int w, int h, const char *s) {
    static const float back[3] = {24, 8, 40};
    float width;
    paint_on(rgba, w, h);
    width = text_width(s, 28);
    paint_words_begin(MENU_PIXELS);
    paint_box(BOARD_W / 2 - width / 2 - 22, 44, width + 44, 50, back, 0.8f);
    text_middle(BOARD_W / 2, 84, 28, &INK_LIT, s);
    paint_words_end();
}
