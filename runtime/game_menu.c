/* The settings menu (F1), drawn as the game's own options screen: its television (ART/OPTBKG.BMP), its big letters and its ray
 * gun (pictures of SJ.DAT). The letters are kept as distances to their outline, so that they are smooth at any size. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "enhance.h"
#include "net.h"
#include "online_ui.h"
#include "rt.h"
#include "settings.h"
#include "sprites.h"

/* --- the disc's pictures */
typedef struct { int w, h; uint8_t *px; uint8_t pal[768]; } Pic;
static uint8_t *whole(const char *name, long *n) {
    char p[900]; FILE *f; uint8_t *b = NULL; snprintf(p, sizeof p, "%s/%s", rt_cfg.cd_dir, name); *n = 0;
    if (!(f = fopen(p, "rb"))) return NULL;
    fseek(f, 0, SEEK_END); *n = ftell(f); rewind(f); b = malloc((size_t)*n + 1); if (b && fread(b, 1, (size_t)*n, f) != (size_t)*n) { free(b); b = NULL; }
    fclose(f); return b;
}
static uint32_t be(const uint8_t *p, int n) { uint32_t v = 0; while (n--) v = v << 8 | *p++; return v; }
static int pbm(const uint8_t *b, const uint8_t *end, Pic *p) {      /* one "FORM PBM " */
    const uint8_t *q = b + 12, *stop = b + 8 + be(b + 4, 4); int packed = 0; memset(p, 0, sizeof *p); if (stop > end) return 0;
    while (q + 8 <= stop) {
        uint32_t n = be(q + 4, 4); const uint8_t *d = q + 8, *e = d + n; if (e > stop) break;
        if (!memcmp(q, "BMHD", 4)) { p->w = (int)be(d, 2); p->h = (int)be(d + 2, 2); packed = d[10]; } else if (!memcmp(q, "CMAP", 4)) memcpy(p->pal, d, n < 768 ? n : 768);
        else if (!memcmp(q, "BODY", 4) && p->w > 0 && p->h > 0 && !p->px) {
            size_t all = (size_t)p->w * (size_t)p->h, at = 0; if (!(p->px = calloc(all + 256, 1))) return 0;
            if (!packed) memcpy(p->px, d, n < all ? n : all);
            else while (d < e && at < all) { int c = *d++; if (c < 128) { while (c-- >= 0 && d < e && at < all) p->px[at++] = *d++; } else if (c > 128 && d < e) { for (c = 257 - c; c && at < all; c--) p->px[at++] = *d; d++; } }
        }
        q = e + (n & 1);
    }
    return p->px != NULL;
}

/* --- letters */
#define FINE 4                                      /* distances for each quarter of the original's pixels */
#define EDGE 4                                      /* pixels around, for the outline */
typedef struct { int w, h, W, H; float *d; float scale, up; } Glyph;
static Glyph glyph[128]; static uint8_t *gun, *board; static int gun_w, gun_h, board_w, board_h, board_buttons, ready;      /* board_buttons: the picture has the three buttons */
static uint8_t *twice(const uint8_t *s, int w, int h) {             /* Scale2x: rounds the steps of slanted edges */
    uint8_t *o = malloc((size_t)(w * h * 4)); int x, y;
#define AT(X, Y) ((X) < 0 || (Y) < 0 || (X) >= w || (Y) >= h ? 0 : s[(Y) * w + (X)])
    if (o) for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
        int c = AT(x, y), u = AT(x, y - 1), d = AT(x, y + 1), l = AT(x - 1, y), r = AT(x + 1, y), k = u != d && l != r; uint8_t *q = o + y * 2 * w * 2 + x * 2;
        q[0] = (uint8_t)(k && l == u ? l : c); q[1] = (uint8_t)(k && u == r ? r : c); q[2 * w] = (uint8_t)(k && l == d ? l : c); q[2 * w + 1] = (uint8_t)(k && d == r ? r : c);
    }
#undef AT
    return o;
}
static int alike(const uint8_t *a, const uint8_t *b) { return abs(a[0] - b[0]) * 3 + abs(a[1] - b[1]) * 4 + abs(a[2] - b[2]) * 2 < 110; }
static uint8_t *twice_rgb(const uint8_t *s, int w, int h) {         /* the same for a picture: colours count as one when they are close */
    uint8_t *o = malloc((size_t)(w * h * 12)); int x, y, k, i; if (!o) return NULL;
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
        const uint8_t *c = s + (y * w + x) * 3, *u = y ? c - 3 * w : c, *d = y < h - 1 ? c + 3 * w : c, *l = x ? c - 3 : c, *r = x < w - 1 ? c + 3 : c, *side[4][2] = {{u, l}, {u, r}, {d, l}, {d, r}}, *across[4][2] = {{d, r}, {d, l}, {u, r}, {u, l}};
        for (k = 0; k < 4; k++) { uint8_t *q = o + ((y * 2 + k / 2) * w * 2 + x * 2 + k % 2) * 3; int cut = alike(side[k][0], side[k][1]) && !alike(side[k][0], c) && !alike(side[k][0], across[k][0]) && !alike(side[k][1], across[k][1]); for (i = 0; i < 3; i++) q[i] = cut ? (uint8_t)((side[k][0][i] + side[k][1][i]) / 2) : c[i]; }
    }
    return o;
}
static void outline(const uint8_t *m, int W, int H, int inside, float *out) {      /* for each place: how far to the nearest one that is / is not inside */
    float *col = malloc(sizeof(float) * (size_t)(W * H)); int x, y, i; if (!col) return;
    for (x = 0; x < W; x++) { float d = 1e3f; for (y = 0; y < H; y++) { d = m[y * W + x] == inside ? 0 : d + 1; col[y * W + x] = d; } d = 1e3f; for (y = H - 1; y >= 0; y--) { d = m[y * W + x] == inside ? 0 : d + 1; if (d < col[y * W + x]) col[y * W + x] = d; } }
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) { float b = 1e6f; int far_ = EDGE * FINE + 2; for (i = x - far_ < 0 ? 0 : x - far_; i < W && i <= x + far_; i++) { float c = col[y * W + i], e = (float)((i - x) * (i - x)) + c * c; if (e < b) b = e; } out[y * W + x] = sqrtf(b); }
    free(col);
}
static void make_glyph(int c, int w, int h, const uint8_t *on, float scale, float up) {
    int W = (w + 2 * EDGE), H = (h + 2 * EDGE), x, y, pass; uint8_t *a = calloc((size_t)(W * H), 1), *b, *f; float *in, *ex, *t; Glyph *g = &glyph[c];
    if (!a) return;
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) a[(y + EDGE) * W + x + EDGE] = on[y * w + x] != 0;
    b = twice(a, W, H); f = b ? twice(b, W * 2, H * 2) : NULL; free(a); free(b); W *= FINE; H *= FINE;
    in = malloc(sizeof(float) * (size_t)(W * H)); ex = malloc(sizeof(float) * (size_t)(W * H)); t = malloc(sizeof(float) * (size_t)(W * H));
    if (f && in && ex && t) {
        outline(f, W, H, 1, in); outline(f, W, H, 0, ex);
        for (x = 0; x < W * H; x++) in[x] = (in[x] - ex[x] + (f[x] ? 0.5f : -0.5f)) / FINE;
        for (pass = 0; pass < 2; pass++) { memcpy(t, in, sizeof(float) * (size_t)(W * H)); for (y = 1; y < H - 1; y++) for (x = 1; x < W - 1; x++) { const float *q = t + y * W + x; in[y * W + x] = (4 * q[0] + 2 * (q[-1] + q[1] + q[-W] + q[W]) + q[-W - 1] + q[-W + 1] + q[W - 1] + q[W + 1]) / 16; } }
        g->w = w; g->h = h; g->W = W; g->H = H; g->d = in; g->scale = scale; g->up = up; in = NULL;
    }
    free(f); free(in); free(ex); free(t);
}
static void drawn(int c, int w, int h, float up, const char *s) { uint8_t on[400]; int i; for (i = 0; i < w * h; i++) on[i] = s[i] == '#'; make_glyph(c, w, h, on, 1, up); }
static void load(void) {
    static const char order[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789!%-=+:,.?"; long n; uint8_t *b = whole("SJ.DAT", &n), *q; int i = 0, x, y; Pic p;
    if (ready) return;
    ready = 1;
    if (b) for (q = b; q + 12 < b + n && i < 124;) {
        if (memcmp(q, "FORM", 4)) { q++; continue; }
        if (i == 32 && pbm(q, b + n, &p)) {         /* the ray gun: as red green blue alpha */
            gun_w = p.w; gun_h = p.h; gun = malloc((size_t)(p.w * p.h * 4)); if (gun) for (x = 0; x < p.w * p.h; x++) { memcpy(gun + 4 * x, p.pal + 3 * p.px[x], 3); gun[4 * x + 3] = p.px[x] ? 255 : 0; } free(p.px);
        } else if (i >= 78 && i < 78 + (int)sizeof order - 1 && pbm(q, b + n, &p)) {
            int c = order[i - 78]; if (p.w <= 32 && p.h <= 32) make_glyph(c, p.w, p.h, p.px, c >= '0' && c <= '9' ? 1.3f : 1, c == 'J' ? -3.0f : c == ',' ? -3.0f : c == '-' ? 5.0f : c == '=' ? 4.0f : c == '+' ? 3.0f : 0); free(p.px); }
        i++; q += 8 + be(q + 4, 4);
    }
    free(b);
    drawn('(', 5, 15, -1, "...##" "..##." ".##.." ".##.." "###.." "###.." "###.." "###.." "###.." "###.." "###.." ".##.." ".##.." "..##." "...##");
    drawn(')', 5, 15, -1, "##..." ".##.." "..##." "..##." "..###" "..###" "..###" "..###" "..###" "..###" "..###" "..##." "..##." ".##.." "##...");
    drawn('/', 8, 14, 0, "......##" "......##" ".....##." ".....##." "....##.." "....##.." "...##..." "...##..." "..##...." "..##...." ".##....." ".##....." "##......" "##......");
    drawn('\'', 3, 5, 9, "###" "###" ".##" ".##" "##.");
    drawn('<', 8, 12, 1, ".......#" ".....###" "....####" "..######" ".#######" "########" "########" ".#######" "..######" "....####" ".....###" ".......#");
    drawn('>', 8, 12, 1, "#......." "###....." "####...." "######.." "#######." "########" "########" "#######." "######.." "####...." "###....." "#.......");
    { int gw, gh; const uint8_t *pal, *g = sprites_picture("pt", 0, &gw, &gh, &pal); uint8_t *t; if (enhance_use[0] && g && (t = malloc((size_t)(gw * gh * 4)))) { for (x = 0; x < gw * gh; x++) { memcpy(t + 4 * x, pal + 3 * g[x], 3); t[4 * x + 3] = g[x] ? 255 : 0; } free(gun); gun = t; gun_w = gw; gun_h = gh; } }      /* the PlayStation's, as in the pause menu */
    {   uint32_t *whole_ = enhance_use[0] ? enhance_screen("p:TITLE") : NULL; if (!whole_ && enhance_use[0]) whole_ = enhance_screen("s:DG");       /* this very picture, painted finer */
        static uint32_t around[320 * 240]; int have = whole_ ? main_menu_frame(around) : 0;
        if (have) {                                 /* the main menu's television, and on its screen this one's green, which is one line higher there */
#define GREEN(c) ((int)((c) >> 8 & 255) > (int)((c) >> 16 & 255) + 12 && (int)((c) >> 8 & 255) > (int)((c) & 255) + 6)
            for (y = 22; y < 183; y++) {
                int from = y - 1 > 181 ? 181 : y - 1, a = 320, e = -1, side, d; for (x = 40; x < 285; x++) if (GREEN(whole_[from * 320 + x])) { if (x < a) a = x; e = x; } if (e - a < 40) continue;
                for (side = 0; side < 2; side++) {  /* where the metal ends: from there on it was the main menu's picture. The metal's shadow falls on the glass. */
                    int step = side ? -1 : 1, X = side ? e + 5 : a - 5, k_;
                    for (d = 0; d < 16; d++, X += step) { uint32_t c = around[y * 320 + X]; int p = (int)(c >> 16 & 255), q = (int)(c >> 8 & 255), t = (int)(c & 255), hi = p > q ? p : q, lo = p < q ? p : q; if (t > hi) hi = t; if (t < lo) lo = t; if (hi < 70 || hi - lo > 14) break; }
                    for (d = 0; side ? X >= 160 : X < 160; d++, X += step) {
                        uint32_t g = whole_[from * 320 + (X < a ? a : X > e ? e : X)]; int f = d == 0 ? 90 : d == 1 ? 170 : 256; if (y < 23 || y > 181) f = f * 5 / 8; around[y * 320 + X] = 0xff000000u; for (k_ = 0; k_ < 24; k_ += 8) around[y * 320 + X] |= (uint32_t)((int)(g >> k_ & 255) * f * (k_ == 8 ? 205 : 185) >> 16) << k_;      /* a little darker than it was: it is written on */
                    }
                } }
            memcpy(whole_, around, sizeof around); board_buttons = have == 2; }
        if (whole_ && (board = malloc(320 * 240 * 3))) { for (x = 0; x < 320 * 240; x++) { board[3 * x] = (uint8_t)(whole_[x] >> 16); board[3 * x + 1] = (uint8_t)(whole_[x] >> 8); board[3 * x + 2] = (uint8_t)whole_[x]; } board_w = 320; board_h = 240; }
        free(whole_); if (board) return; }
    if ((b = whole("ART/OPTBKG.BMP", &n)) && n >= 1078 + 64000 && (board = malloc(320 * 200 * 3))) for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) {
        const uint8_t *c = b + 54 + 4 * b[1078 + (199 - y) * 320 + x]; uint8_t *o = board + (y * 320 + x) * 3; uint32_t v; o[0] = c[2]; o[1] = c[1]; o[2] = c[0]; if (enhance_pixel("OPTBKG", x, y, &v)) { o[0] = (uint8_t)(v >> 16); o[1] = (uint8_t)(v >> 8); o[2] = (uint8_t)v; }
        if (y >= 166 && o[0] + o[1] + o[2] < 24) { o[0] = 74; o[1] = 66; o[2] = 70; }                 /* the holes for the three buttons */
    }
    if (board) { board_w = 320; board_h = 200; for (i = 0; i < 2; i++) { uint8_t *t = twice_rgb(board, board_w, board_h); if (!t) break; free(board); board = t; board_w *= 2; board_h *= 2; } }
    free(b);
}

/* --- drawing. Everything is placed on the television, 1280 x 960 */
static uint32_t *out; static int out_w, out_h; static float X0, Y0, U;
/* With a filter, what is written goes on a layer of its own first, and from there onto the picture as the filter would show it: bent as its screen is, with
 * its lines and dots (host_sdl.c finds out how). Through the filter itself, at 320 x 240, the small letters could not be read. */
static uint32_t *layer; static int layer_n; static const Glass *glass;
void menu_glass(const Glass *g) { glass = g; }
static uint32_t *layer_on(void) {
    size_t n = (size_t)out_w * (size_t)out_h; static uint32_t *mem; if (!glass || glass->W != out_w || glass->H != out_h) return NULL;
    if (layer_n < (int)n) { free(mem); mem = malloc(n * 4); layer_n = mem ? (int)n : 0; if (!mem) return NULL; }
    memset(mem, 0, n * 4); return mem;
}
static void layer_done(void) {
    const uint32_t *L = layer; int x, y, k, soft; if (!L) return;
    layer = NULL; soft = glass->w * 16 / glass->lines_w / 5;            /* and a little softer sideways */
    for (y = glass->y < 0 ? 0 : glass->y; y < glass->y + glass->h && y < out_h; y++) for (x = glass->x < 0 ? 0 : glass->x; x < glass->x + glass->w && x < out_w; x++) {
        size_t at_ = (size_t)y * (size_t)out_w + (size_t)x; const int16_t *f = glass->from + 2 * at_; int X = x * 16 + f[0], Y = y * 16 + f[1], tap, c[4] = {0, 0, 0, 0}; uint32_t m, o;
        if (X < 32 || Y < 16 || X >= (out_w - 3) * 16 || Y >= (out_h - 2) * 16) continue;
        if (!(L[(size_t)(Y >> 4) * (size_t)out_w + (size_t)((X - soft) >> 4)] | L[(size_t)((Y >> 4) + 1) * (size_t)out_w + (size_t)((X + soft) >> 4) + 1] | L[(size_t)((Y >> 4) + 1) * (size_t)out_w + (size_t)((X - soft) >> 4)] | L[(size_t)(Y >> 4) * (size_t)out_w + (size_t)((X + soft) >> 4) + 1])) continue;
        for (tap = -1; tap <= 1; tap += 2) {
            int u = X + tap * soft, a = u & 15, b = Y & 15; const uint32_t *p = L + (size_t)(Y >> 4) * (size_t)out_w + (u >> 4);
            for (k = 0; k < 4; k++) { int q = 8 * k; c[k] += ((int)(p[0] >> q & 255) * (16 - a) + (int)(p[1] >> q & 255) * a) * (16 - b) + ((int)(p[out_w] >> q & 255) * (16 - a) + (int)(p[out_w + 1] >> q & 255) * a) * b; }
        }
        m = glass->light[at_]; o = out[at_]; out[at_] = 0xff000000u;
        for (k = 0; k < 3; k++) { int q = 8 * k, v = (int)(o >> q & 255) * (512 * 255 - c[3]) / (512 * 255) + c[k] / 512 * (int)(m >> q & 255) / GLASS_LIGHT; out[at_] |= (uint32_t)(v > 255 ? 255 : v < 0 ? 0 : v) << q; }
    }
}
static void blend(int x, int y, const float *c, float a) {
    uint32_t *o, d; if (x < 0 || y < 0 || x >= out_w || y >= out_h || a <= 0) return;
    if (a > 1) a = 1;
    o = (layer ? layer : out) + y * out_w + x; d = *o; *o = (uint32_t)((float)(d >> 24) * (1 - a) + 255 * a + 0.5f) << 24 | (uint32_t)((float)(d & 255) * (1 - a) + c[0] * a + 0.5f) | (uint32_t)((float)(d >> 8 & 255) * (1 - a) + c[1] * a + 0.5f) << 8 | (uint32_t)((float)(d >> 16 & 255) * (1 - a) + c[2] * a + 0.5f) << 16;
}
typedef struct { float top[3], low[3]; float line; } Ink;           /* line: thickness of the dark outline, of 1000 of the size */
static const Ink GOLD = {{255, 246, 140}, {255, 176, 0}, 130}, AMBER = {{226, 158, 40}, {176, 98, 8}, 130}, GREY = {{128, 140, 126}, {96, 108, 98}, 110}, PALE = {{226, 240, 218}, {196, 220, 194}, 90}, LIME = {{214, 255, 130}, {110, 214, 40}, 130}, LILAC = {{214, 178, 244}, {160, 116, 206}, 120};
#define NARROW 0.84f
static const Glyph *of(int c) { if (c >= 'a' && c <= 'z') c -= 32; return c > 32 && c < 128 && glyph[c].d ? &glyph[c] : NULL; }
static float text_w(const char *s, float size) { float w = 0; for (; *s; s++) { const Glyph *g = of(*s); w += g ? ((float)g->w * g->scale + 1.2f) : 6; } return w * size / 14 * NARROW; }
static float sample(const Glyph *g, float x, float y) {             /* in the original's pixels, from its corner */
    float u = (x + EDGE) * FINE - 0.5f, v = (y + EDGE) * FINE - 0.5f; int i = (int)floorf(u), j = (int)floorf(v); const float *q; if (i < 0 || j < 0 || i >= g->W - 1 || j >= g->H - 1) return 9;
    u -= (float)i; v -= (float)j; q = g->d + j * g->W + i; return (q[0] * (1 - u) + q[1] * u) * (1 - v) + (q[g->W] * (1 - u) + q[g->W + 1] * u) * v;
}
/* size: the height of a capital; x, y: its left and its foot, on the television */
static void text(float x, float y, float size, const Ink *ink, const char *s) {
    static const float dark[3] = {14, 8, 4}; float k = size * U / 14, line = ink->line * size * U / 1000; x = X0 + x * U; y = Y0 + y * U;
    if (line < 1) line = 1;
    for (; *s; s++) {
        const Glyph *g = of(*s); float kx, ky, gx, gy; int i, j, pass; if (!g) { x += 6 * k * NARROW; continue; }
        kx = k * NARROW * g->scale; ky = k * g->scale; gx = x; gy = y - ((float)g->h + g->up / g->scale) * ky;
        for (pass = 0; pass < 2; pass++) for (j = (int)(gy - line * 3); j < (int)(gy + (float)g->h * ky + line * 3) + 1; j++) for (i = (int)(gx - line * 3); i < (int)(gx + (float)g->w * kx + line * 3) + 1; i++) {
            float px = ((float)i + 0.5f - gx) / kx, py = ((float)j + 0.5f - gy) / ky, d;
            if (!pass) { float e = sample(g, px - line / kx, py - line * 1.2f / ky) * ky; d = sample(g, px, py) * ky - line; e -= line * 0.5f; blend(i, j, dark, (0.5f - e) * 0.55f > 0.55f ? 0.55f : (0.5f - e) * 0.55f); blend(i, j, dark, 0.5f - d); }
            else { float t = py / (float)g->h, c[3]; int n; d = sample(g, px, py) * ky; if (d >= 0.5f) continue; if (t < 0) t = 0; if (t > 1) t = 1; for (n = 0; n < 3; n++) c[n] = ink->top[n] + (ink->low[n] - ink->top[n]) * t; blend(i, j, c, 0.5f - d); }
        }
        x += ((float)g->w * g->scale + 1.2f) * k * NARROW;
    }
}
static void text_mid(float x, float y, float size, const Ink *ink, const char *s) { text(x - text_w(s, size) / 2, y, size, ink, s); }
static int wrapped(float x, float y, float w, float size, float step, int most, const Ink *ink, const char *s) {
    char line[200]; int n = 0;
    while (*s && n < most) {
        int cut = 0, i; for (i = 0; ; i++) if (!s[i] || s[i] == ' ') { snprintf(line, sizeof line, "%.*s", i, s); if (cut && text_w(line, size) > w) break; cut = i; if (!s[i]) break; }
        snprintf(line, sizeof line, "%.*s", cut, s); if (ink) text(x, y + step * (float)n, size, ink, line); n++; s += cut; while (*s == ' ') s++;
    }
    return n;
}
static void box(float x, float y, float w, float h, const float *c, float a) {
    int i, j, x1 = (int)(X0 + (x + w) * U), y1 = (int)(Y0 + (y + h) * U); for (j = (int)(Y0 + y * U); j < y1; j++) for (i = (int)(X0 + x * U); i < x1; i++) blend(i, j, c, a);
}
/* a button of a controller, its left and middle at x, y: round, longer for a word */
static float button_w(const char *s) { float w = text_w(s, 13) + 18; return w < 30 ? 30 : w; }
static void pad_button(float x, float y, const char *s, const float *c) {
    static const float rim[3] = {14, 8, 14}; static const Ink white = {{255, 255, 255}, {236, 232, 240}, 70}; float w = button_w(s), r = 15; int i, j;
    for (j = (int)(Y0 + (y - r - 3) * U); j <= (int)(Y0 + (y + r + 5) * U); j++) for (i = (int)(X0 + (x - 3) * U); i <= (int)(X0 + (x + w + 3) * U); i++) {
        float u = ((float)i + 0.5f - X0) / U - x, v = ((float)j + 0.5f - Y0) / U - y, m = u < r ? u - r : u > w - r ? u - w + r : 0, d = sqrtf(m * m + v * v), e = sqrtf(m * m + (v - 2) * (v - 2)), l = 1.12f - v / r * 0.3f, k[3]; int n;
        if (d < r - 4 && v < -3) l += 0.22f;
        for (n = 0; n < 3; n++) { k[n] = c[n] * l; if (k[n] > 255) k[n] = 255; }
        blend(i, j, rim, (r + 1.5f - e) * U * 0.6f); blend(i, j, rim, (r + 0.5f - d) * U); blend(i, j, k, (r - 1.5f - d) * U);
    }
    text_mid(x + w / 2, y + 6.5f, 13, &white, s);
}
static float cubic(float t) { t = fabsf(t); return t < 1 ? 1.5f * t * t * t - 2.5f * t * t + 1 : t < 2 ? -0.5f * t * t * t + 2.5f * t * t - 4 * t + 2 : 0; }
static void smooth(const uint8_t *p, int n, int w, int h, float u, float v, float *o) {     /* n channels, at u, v */
    int i = (int)floorf(u -= 0.5f), j = (int)floorf(v -= 0.5f), a, b, c; for (c = 0; c < 4; c++) o[c] = 0;
    for (b = -1; b < 3; b++) { float fy = cubic(v - (float)(j + b)); for (a = -1; a < 3; a++) {
        int X = i + a, Y = j + b; float f = fy * cubic(u - (float)X), al; const uint8_t *q; if (n == 4 && (X < 0 || Y < 0 || X >= w || Y >= h)) { continue; }
        X = X < 0 ? 0 : X >= w ? w - 1 : X; Y = Y < 0 ? 0 : Y >= h ? h - 1 : Y; q = p + (Y * w + X) * n; al = n == 4 ? (float)q[3] / 255 : 1; for (c = 0; c < 3; c++) o[c] += f * al * (float)q[c]; o[3] += f * al; } }
    if (o[3] > 0.001f) for (c = 0; c < 3; c++) { o[c] /= o[3]; if (o[c] < 0) o[c] = 0; if (o[c] > 255) o[c] = 255; }
}
static void draw_gun(float x, float y, float w) {                   /* its middle */
    float k = (float)gun_w / (w * U), h = (float)gun_h / k; int i, j, x0 = (int)(X0 + x * U - w * U / 2), y0 = (int)(Y0 + y * U - h / 2); if (!gun) return;
    for (j = 0; j < (int)h; j++) for (i = 0; i < (int)(w * U); i++) { float c[4]; smooth(gun, 4, gun_w, gun_h, ((float)i + 0.5f) * k, ((float)j + 0.5f) * k, c); blend(x0 + i, y0 + j, c, (c[3] - 0.35f) * 3.3f); }
}
static void place(uint32_t *rgba, int w, int h);
static const uint32_t *shown_; /* the whole window with the board drawn as the game's picture is, filter and all (host_sdl.c) */
void menu_television(const uint32_t *rgba) { shown_ = rgba; }
const uint32_t *menu_board(int w, int h, int *x, int *y, int *bw, int *bh) {      /* 320 x 240, and its place in the window; NULL: there is none like the main menu's */
    static uint32_t px[320 * 240]; uint32_t none; int i; place(&none, w, h); if (!board || board_h != 240 || board_w != 320) return NULL;
    for (i = 0; i < 320 * 240; i++) px[i] = 0xff000000u | (uint32_t)board[i * 3] << 16 | (uint32_t)board[i * 3 + 1] << 8 | board[i * 3 + 2];
    *bw = (int)(1280 * U + 0.5f); *bh = (int)(960 * U + 0.5f); *x = (int)X0; *y = (int)Y0; return px;
}
static void television(void) {                      /* the television, and black beside it */
    static uint32_t *tv; static int tw, th; static const uint32_t *of_; int w = (int)(1280 * U + 0.5f), h = (int)(960 * U + 0.5f), x, y, x0 = (int)X0, y0 = (int)Y0;
    if (tw != w || th != h || shown_ || of_) {
        of_ = shown_; free(tv); tv = malloc(sizeof *tv * (size_t)(w * h)); tw = w; th = h; if (!tv) { tw = 0; return; }
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
            float c[4] = {0, 40, 20, 1}, u = ((float)x + 0.5f) * 320 / (float)w, v = ((float)y + 0.5f) * 200 / (float)h; int k;
            if (shown_) { uint32_t q = shown_[(y0 + y < out_h ? y0 + y : out_h - 1) * out_w + (x0 + x < out_w ? x0 + x : out_w - 1)]; c[0] = (float)(q & 255); c[1] = (float)(q >> 8 & 255); c[2] = (float)(q >> 16 & 255); if (board_buttons || y <= h * 4 / 5) { tv[y * w + x] = 0xff000000u | (q & 0xffffff); continue; } }
            else if (board_h == 240) {              /* clean pixels, as the main menu */
                float s = (float)w / 320, fu = u * (float)board_w / 320 - 0.5f, fv = v * 1.2f - 0.5f; int i = (int)floorf(fu), j = (int)floorf(fv), i1, j1; fu = (fu - (float)i - 0.5f) * s + 0.5f; fv = (fv - (float)j - 0.5f) * s + 0.5f; fu = fu < 0 ? 0 : fu > 1 ? 1 : fu; fv = fv < 0 ? 0 : fv > 1 ? 1 : fv;
                i1 = i + 1 > 319 ? 319 : i + 1; j1 = j + 1 > 239 ? 239 : j + 1; if (i < 0) i = 0; if (j < 0) j = 0;
                for (k = 0; k < 3; k++) c[k] = ((float)board[(j * 320 + i) * 3 + k] * (1 - fu) + (float)board[(j * 320 + i1) * 3 + k] * fu) * (1 - fv) + ((float)board[(j1 * 320 + i) * 3 + k] * (1 - fu) + (float)board[(j1 * 320 + i1) * 3 + k] * fu) * fv;
            } else if (board) { float a[4]; int n; c[0] = c[1] = c[2] = 0; for (n = 0; n < 5; n++) { static const float off[5][3] = {{0, 0, .36f}, {.45f, 0, .16f}, {-.45f, 0, .16f}, {0, .45f, .16f}, {0, -.45f, .16f}}; smooth(board, 3, board_w, board_h, (u + off[n][0]) * (float)board_w / 320, (v + off[n][1]) * (float)board_h / 200, a); for (k = 0; k < 3; k++) c[k] += a[k] * off[n][2]; } }
            if (board_h != 240 && c[1] > c[0] + 12 && c[1] > c[2] + 6 && v < 152 && u > 40 && u < 280) { c[0] *= 0.72f; c[1] *= 0.80f; c[2] *= 0.74f; }           /* the board, a little darker: it is written on */
            for (k = 0; k < 3 && y > h * 4 / 5 && !board_buttons; k++) { /* the buttons: rounded, with a light on top */
                static const float mid[3] = {216, 640, 1064}; float X = (float)x / U - mid[k], Y = (float)y / U - 885, a = fabsf(X) - (187 - 46), b = fabsf(Y) - (69 - 46), d = (a > 0 && b > 0 ? sqrtf(a * a + b * b) : a > b ? a : b) - 46, in, rim, up = (Y + 69) / 138, shine; int n; const float body[3] = {60 - 28 * up, 18 - 10 * up, 92 - 38 * up};
                if (d > 9) continue;
                in = 0.5f - d * U; in = in < 0 ? 0 : in > 1 ? 1 : in; rim = 0.5f - (d - 7) * U; rim = rim < 0 ? 0 : rim > 1 ? 1 : rim;
                shine = 1 - fabsf(d + 11) / 5; shine = shine < 0 || (Y > -20 && X > -150) ? 0 : shine * (Y < -20 ? 0.55f : 0.35f) * (X < 0 ? 1 : X < 120 ? 1 - X / 120 : 0);
                for (n = 0; n < 3; n++) { float metal = (d < 3 ? 60.0f : 205 - 90 * up) - (n == 1 ? 8.0f : 0), p = body[n] + shine * ((n == 1 ? 120.0f : 210.0f) - body[n]); c[n] = c[n] * (1 - rim) + metal * rim; c[n] = c[n] * (1 - in) + p * in; }
            }
            tv[y * w + x] = 0xff000000u | (uint32_t)c[2] << 16 | (uint32_t)c[1] << 8 | (uint32_t)c[0];
        }
    }
    for (y = 0; y < out_h; y++) for (x = 0; x < out_w; x++) { uint32_t *o = out + y * out_w + x; if (x >= x0 && x < x0 + w && y >= y0 && y < y0 + h) *o = tv[(y - y0) * w + x - x0]; else *o = 0xff000000u; }
}
static void place(uint32_t *rgba, int w, int h) {
    out = rgba; out_w = w; out_h = h; U = (float)h / 960; if ((float)w / 1280 < U) U = (float)w / 1280; X0 = floorf(((float)w - 1280 * U) / 2); Y0 = floorf(((float)h - 960 * U) / 2); load();
}
/* a line at the top of the picture */
void overlay_text(uint32_t *rgba, int w, int h, const char *s) {
    static const float back[3] = {24, 8, 40}; float n; place(rgba, w, h); n = text_w(s, 24); layer = layer_on(); box(640 - n / 2 - 22, 44, n + 44, 50, back, 0.8f); text_mid(640, 81, 24, &GOLD, s); layer_done();
}

/* --- what is on each page */
enum { R_BACK_TO_GAME, R_OPTION, R_PAGE, R_LEAVE, R_QUIT, R_SET, R_DEVICE, R_BIND, R_USUAL, R_RESET, R_MINI };
typedef struct { int kind, n; char title[50], value[50]; const char *say; float x, y, w, h; } Row;
static Row row[24]; static int rows, page_now, at[NPAGE], opened, device, waiting = -1, swallow; static char note[200]; static uint32_t since, held_since, held_step; static unsigned held_before;
static struct { float x, y, w, h; int what; } button[3];
int menu_still;                                     /* tests: no fading in */
static const char *const devices[] = {"Keyboard, player 1", "Keyboard, player 2", "Keyboard, player 3", "Keyboard, player 4", "Controller 1", "Controller 2", "Controller 3", "Controller 4"};
static const char *const act_name[NACT] = {"Up", "Right", "Down", "Left", "Pass / steal", "Shoot / jump", "Turbo", "Switch player"};
static const char *const btn_name[NBTN] = {"Pass / steal", "Shoot / jump", "Turbo", "Switch player", "Pause"};
static const char *const btn_usual[NBTN] = {"A", "B", "Y or triggers", "X", "Start"};
static const char *const mini_text[6] = {"Outscore the Monstar. Shoot from the circle for double points.", "Hit the moving targets with the balls.", "Race and shoot your way through space.", "Help Bugs find water in the lockers.", "Zap the essence of the players hiding in the lockers.", "Help Daffy find Mike's uniform, past the dog."};
static void button_text(char *o, size_t n, int code) {
    static const char *const names[] = {"A", "B", "X", "Y", "Select", "Guide", "Start", "Left stick click", "Right stick click", "Left shoulder", "Right shoulder", "D-pad up", "D-pad down", "D-pad left", "D-pad right"};
    if (code >= BIND_TRIGGER) snprintf(o, n, "%s", code - BIND_TRIGGER == SDL_CONTROLLER_AXIS_TRIGGERLEFT ? "Left trigger" : "Right trigger"); else if (code >= 1 && code <= 15) snprintf(o, n, "%s", names[code - 1]); else snprintf(o, n, "Button %d", code);
}
static Row *add(int kind, int n, const char *title, const char *say) { Row *r = &row[rows++]; memset(r, 0, sizeof *r); r->kind = kind; r->n = n; snprintf(r->title, sizeof r->title, "%s", title); r->say = say; return r; }
/* the game's own options */
static const char *const teams[] = {"2 on 2", "3 on 3", NULL}, *const off_on[] = {"Off", "On", NULL}, *const minutes[] = {"1", "2", "3", "4", "5", NULL}, *const levels[] = {"Easy", "Medium", "Hard", NULL}, *const tenths[] = {"Off", "10%", "20%", "30%", "40%", "50%", "60%", "70%", "80%", "90%", "100%", NULL};
static const struct { int page; const char *title, *text; const char *const *choices; } option[NOPTION] = {
    {P_GAME, "Game type", "Players on each side.", teams}, {P_GAME, "Mini-games", "Between the quarters of a match.", off_on}, {P_GAME, "Minutes", "How long a quarter lasts.", minutes}, {P_GAME, "Goal tending", "A ball on its way down may not be touched.", off_on},
    {P_GAME, "Difficulty", "How good the computer is.", levels}, {P_SOUND, "Announcer", "Talks during matches.", off_on}, {P_SOUND, "Music volume", "Without the sound effects.", tenths}, {P_SOUND, "Effects volume", "Without the music.", tenths}};
static const uint8_t option_default[NOPTION] = {[GAME_TYPE] = 1, [GAME_MINI] = 1, [GAME_MINUTES] = 3, [GAME_GOALTEND] = 1, [GAME_LEVEL] = 1, [GAME_SPEAKER] = 1, [GAME_MUSIC] = 50, [GAME_SFX] = 127};      /* the game's, when it has no SJ.CFG */
static int option_now(int o) { int v = game_option(o); return v < 0 ? -1 : o == GAME_MINUTES ? v - 1 : o >= GAME_MUSIC ? (v * 10 + 63) / 127 : v; }
static void options_on(int page) { int i, v; for (i = 0; i < NOPTION; i++) if (option[i].page == page && (v = option_now(i)) >= 0) snprintf(add(R_OPTION, i, option[i].title, option[i].text)->value, 50, "%s", option[i].choices[v]); }
static void settings_on(const uint8_t *s, size_t n) { for (; n--; s++) { const Feature *f = &feature[*s]; snprintf(add(R_SET, *s, f->title, f->text)->value, 50, "%s", f->choices ? f->choices[setting[*s]] : setting[*s] ? "On" : "Off"); } }
static void fill(void) {
    int i; rows = 0;
    if (page_now == P_MAIN) {
        add(R_BACK_TO_GAME, 0, "Back to the game", host_has_pad() ? "F1 or Select opens and closes this menu." : "F1 opens and closes this menu.");
        add(R_PAGE, P_GAME, "Match", "Players, minutes, difficulty, loading screen."); add(R_PAGE, P_DISPLAY, "Display", "Full screen, widescreen, old TV filters, upscaling."); add(R_PAGE, P_LOOKS, "Looks", "Costumes, courts, ships, outlines, shadows."); add(R_PAGE, P_VERSIONS, "Versions", "What comes from the PC, PlayStation or Saturn game."); add(R_PAGE, P_SOUND, "Sound", "Volumes, announcer, menu music."); add(R_PAGE, P_CONTROLS, "Controls", "Keys and controller buttons.");
        add(R_PAGE, P_CHEATS, "Cheats", "The game's own."); add(R_PAGE, P_MINI, "Mini-games", "Play one right now.");
        if (net_on()) add(R_LEAVE, 0, "Leave the online game", "The others play on without you.");
        add(R_QUIT, 0, "Quit Space Jam", "See you next time!");
    } else if (page_now == P_GAME) { options_on(P_GAME); if (!rows) add(R_BACK_TO_GAME, 0, "Not yet", "The game is still starting."); { static const uint8_t o[] = {S_LOADING}; settings_on(o, sizeof o); }
    } else if (page_now == P_CONTROLS) {
        static const char *const how = "Choose it, then press the new one. Esc leaves it as it is.";
        snprintf(add(R_DEVICE, 0, "Player", "Left and right: whose controls these are.")->value, 50, "%s", devices[device]);
        for (i = 0; i < (device < NKEYS ? NACT : NBTN); i++) {
            Row *r = add(R_BIND, i, device < NKEYS ? act_name[i] : btn_name[i], how);
            if (waiting == i) snprintf(r->value, sizeof r->value, SDL_GetTicks() / 350 & 1 ? "Press it now!" : "Press it now");
            else if (device < NKEYS) snprintf(r->value, sizeof r->value, "%s", SDL_GetScancodeName((SDL_Scancode)(key_bind[device][i] ? key_bind[device][i] : host_key_of(device, i))));
            else if (pad_bind[device - NKEYS][i]) button_text(r->value, sizeof r->value, pad_bind[device - NKEYS][i]); else snprintf(r->value, sizeof r->value, "%s", btn_usual[i]);
        }
        add(R_USUAL, 0, "Reset to defaults", "This player's keys or buttons, as they were at first.");
    } else if (page_now == P_MINI) for (i = 0; i < 6; i++) add(R_MINI, i, minigame_name[i], mini_text[i]);
    else if (page_now == P_DISPLAY) { static const uint8_t o[] = {S_FULLSCREEN, S_WIDE, S_FILTER, S_UPSCALE, S_SHAPE, S_SCALING, S_WHOLE, S_VSYNC}; settings_on(o, sizeof o); }
    else if (page_now == P_LOOKS) { static const uint8_t o[] = {S_COSTUMES, S_CHEAT + CHEAT_COURTS, S_SHIPS, S_OUTLINES, S_SHADOWS}; settings_on(o, sizeof o); }
    else if (page_now == P_VERSIONS) { static const uint8_t o[] = {S_PICTURES, S_MUSIC, S_SPEECH, S_PADS, S_LETTERS}; settings_on(o, sizeof o); }
    else if (page_now == P_SOUND) { static const uint8_t o[] = {S_VOLUME}, more[] = {S_SONG}; settings_on(o, sizeof o); options_on(P_SOUND); settings_on(more, sizeof more); }
    else for (i = S_CHEAT; i < NSETTING; i++) if (feature[i].page == page_now) { uint8_t o = (uint8_t)i; settings_on(&o, 1); }
    if (row[rows - 1].kind == R_SET || row[rows - 1].kind == R_OPTION) add(R_RESET, 0, "Reset to defaults", "Everything on this page, as it was at first.");
    if (at[page_now] >= rows) at[page_now] = rows - 1;
}
static int foot = -1;                                /* which of the three buttons below the arrows are on; -1: on the list */
static void go(int page) { page_now = page; foot = -1; waiting = -1; note[0] = 0; fill(); }
static void change(Row *r, int by) {
    int n = 0;
    if (r->kind == R_DEVICE) { device = (device + NKEYS + 4 + by) % (NKEYS + 4); host_menu_sound(0); }
    if (r->kind == R_OPTION) {
        int o = r->n, v = option_now(o); while (option[o].choices[n]) n++;
        if (net_on()) snprintf(note, sizeof note, "Online, everybody plays with the host's."); else { v = (v + n + by) % n; host_menu_sound(0); game_option_set(o, o == GAME_MINUTES ? v + 1 : o >= GAME_MUSIC ? v * 127 / 10 : v); }
    }
    if (r->kind == R_SET) { if (feature[r->n].choices) while (feature[r->n].choices[n]) n++; else n = 2; setting[r->n] = (setting[r->n] + n + by) % n; host_menu_sound(0); host_apply(r->n); }
    fill();
}
static void reset(void) {                           /* what is on this page */
    int i, theirs = 0; host_menu_sound(1);
    for (i = 0; i < rows; i++) { int n = row[i].n;
        if (row[i].kind == R_SET && setting[n] != setting_default[n]) { setting[n] = setting_default[n]; host_apply(n); }
        if (row[i].kind == R_OPTION && game_option(n) != option_default[n]) { if (net_on()) theirs = 1; else game_option_set(n, option_default[n]); }
    }
    snprintf(note, sizeof note, theirs ? "Done. Online, the host's options stay as they are." : "Done.");
}
static int choose(void) {
    Row *r = &row[at[page_now]]; int n = r->n;
    switch (r->kind) {
    case R_SET: case R_DEVICE: case R_OPTION: change(r, 1); return MENU_STAY;
    case R_BACK_TO_GAME: host_menu_sound(1); opened = 0; return MENU_STAY;
    case R_PAGE: host_menu_sound(1); if (page_now == P_MAIN) at[n] = 0; go(n); return MENU_STAY;
    case R_LEAVE: online_leave = 1; opened = 0; return MENU_STAY;
    case R_QUIT: return MENU_QUIT;
    case R_BIND: host_menu_sound(1); waiting = n; swallow = 1; break;
    case R_USUAL: host_menu_sound(1); if (device < NKEYS) memset(key_bind[device], 0, sizeof key_bind[0]); else memset(pad_bind[device - NKEYS], 0, sizeof pad_bind[0]); break;
    case R_RESET: reset(); break;
    case R_MINI:
        if (net_on()) { snprintf(note, sizeof note, "Online, mini-games are under Online Play, on the main menu."); return MENU_STAY; }
        host_menu_sound(1); minigame_wanted = 1 + n; host_to_menu(); opened = 0; break;
    }
    fill(); return MENU_STAY;
}
static int back(void) { host_menu_sound(1); if (page_now == P_MAIN) opened = 0; else go(P_MAIN); return MENU_STAY; }
int menu_is_open(void) { return opened; }
static int hot = -1;                                 /* which of the three buttons the mouse is on */
void menu_open(void) { opened = 1; page_now = P_MAIN; at[P_MAIN] = 0; waiting = -1; swallow = 1; hot = foot = -1; note[0] = 0; since = SDL_GetTicks(); held_before = 0; fill(); }
void menu_close(void) { opened = 0; waiting = -1; }
void menu_note(const char *t) { snprintf(note, sizeof note, "%s", t); }
/* the sections one after the other, as the first page lists them */
static int turn_page(int by) { int n = (page_now ? page_now - 1 + by + NPAGE - 1 : by > 0 ? 0 : NPAGE - 2) % (NPAGE - 1) + 1, f = foot; host_menu_sound(1); at[P_MAIN] = n; at[n] = 0; go(n); foot = f; return MENU_STAY; }
static int press(int b) { return b == 1 ? choose() : b ? turn_page(1) : back(); }
static int act(unsigned p) {
    int *a = &at[page_now]; note[0] = 0; hot = -1; if (p & (MENU_NEXT | MENU_LAST)) return turn_page(p & MENU_NEXT ? 1 : -1);
    if (foot >= 0) {                                /* the list goes on below, and round to its top */
        if (p & MENU_UP) { foot = -1; *a = rows - 1; host_menu_sound(0); } else if (p & MENU_DOWN) { foot = -1; *a = 0; host_menu_sound(0); }
        else if (p & (MENU_LEFT | MENU_RIGHT)) { foot = (foot + (p & MENU_LEFT ? 2 : 1)) % 3; host_menu_sound(0); }
        else if (p & MENU_CONFIRM) return press(foot);
        return p & MENU_BACK ? back() : MENU_STAY;
    }
    if (p & MENU_UP) { if (*a) --*a; else foot = 0; host_menu_sound(0); } else if (p & MENU_DOWN) { if (*a < rows - 1) ++*a; else foot = 0; host_menu_sound(0); }
    if (p & MENU_LEFT) change(&row[*a], -1); if (p & MENU_RIGHT) change(&row[*a], 1);
    if (p & MENU_CONFIRM) return choose();
    return p & MENU_BACK ? back() : MENU_STAY;
}
int menu_press(unsigned held) {
    unsigned p; uint32_t now = SDL_GetTicks();
    if (swallow) { if (held) return MENU_STAY; swallow = 0; held_before = 0; }
    if (waiting >= 0 || !opened) return MENU_STAY;
    p = held & ~held_before; if (held != held_before) { held_since = now; held_step = 380; } else if (now - held_since > held_step) { p = held & 15; held_since = now; held_step = 85; }       /* the arrows repeat */
    held_before = held; return p ? act(p) : MENU_STAY;
}
int menu_mouse(int what, float x, float y) {
    if (glass && x >= 0 && y >= 0 && x < (float)glass->W && y < (float)glass->H) { const int16_t *f = glass->from + 2 * ((size_t)y * (size_t)glass->W + (size_t)x); x += (float)f[0] / 16; y += (float)f[1] / 16; }      /* where it is on the bent screen */
    int i; Row *r; if (waiting >= 0) return MENU_STAY;
    if (what == MENU_MOUSE_MOVE) for (hot = -1, i = 0; i < 3; i++) if (x >= button[i].x && x < button[i].x + button[i].w && y >= button[i].y && y < button[i].y + button[i].h) { hot = i; foot = -1; }
    if (what == MENU_MOUSE_BACK) return back();
    if (what == MENU_MOUSE_WHEEL_UP) return foot = -1, at[page_now] ? act(MENU_UP) : MENU_STAY;
    if (what == MENU_MOUSE_WHEEL_DOWN) return foot = -1, at[page_now] < rows - 1 ? act(MENU_DOWN) : MENU_STAY;
    for (i = 0; i < 3; i++) if (what == MENU_MOUSE_CLICK && x >= button[i].x && x < button[i].x + button[i].w && y >= button[i].y && y < button[i].y + button[i].h) return press(i);
    for (i = 0; i < rows; i++) if ((r = &row[i])->h > 0 && x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h) {
        foot = -1; if (at[page_now] != i) { at[page_now] = i; note[0] = 0; host_menu_sound(0); }
        if (what == MENU_MOUSE_CLICK) { if ((r->kind == R_SET || r->kind == R_DEVICE || r->kind == R_OPTION) && x > r->x + r->w * 0.55f && x < r->x + r->w * 0.8f) { change(r, -1); return MENU_STAY; } return choose(); }
    }
    return MENU_STAY;
}
int menu_capturing(void) { return waiting < 0 || (swallow && device >= NKEYS) ? 0 : device < NKEYS ? 1 : 2; }
void menu_captured(int code) {
    int i, *b = device < NKEYS ? key_bind[device] : pad_bind[device - NKEYS], n = device < NKEYS ? NACT : NBTN; if (waiting < 0) return;
    if (code) {
        for (i = 0; i < n; i++) if (b[i] == code) b[i] = 0;                                 /* one key, one action */
        if (device < NKEYS) { int d; for (d = 0; d < NKEYS; d++) for (i = 0; i < NACT; i++) if (d != device && key_bind[d][i] == code) key_bind[d][i] = 0; }
        b[waiting] = code; host_menu_sound(1);
    }
    waiting = -1; swallow = 1; fill();
}

void menu_draw(uint32_t *rgba, int w, int h) {
    static const char *const title[NPAGE] = {"Options", "Match", "Display", "Looks", "Versions", "Sound", "Controls", "Cheats", "Mini-games"}; static const float black[3] = {0, 0, 0}, amber[3] = {214, 140, 30}, steel[3] = {190, 178, 184};
    static uint32_t *game; static int game_n; float left = 292, right = 1056, top = 176, step, size, y, end, cy = board_buttons ? 864 : 885; int lines = 1, i, first = 0, shown, big = page_now == P_MAIN || page_now == P_MINI, iw, ih, look = page_now == P_DISPLAY; uint32_t t = SDL_GetTicks() - since;
    place(rgba, w, h); fill();
    if (game_n < w * h) { free(game); game = malloc(sizeof *game * (size_t)(w * h)); game_n = game ? w * h : 0; if (!game_n) return; }
    memcpy(game, rgba, sizeof *game * (size_t)(w * h)); iw = (int)(250 * U); ih = (int)(104 * U);
    television(); layer = layer_on();
    shown = big ? 12 : 11; if (shown > rows) shown = rows; step = big ? 412.0f / (float)(rows < 6 ? 6 : rows) : (look ? 376.0f : 412.0f) / (float)(shown < 7 ? 7 : shown); if (step > 62) step = 62; size = !big ? 21 : step * 0.64f < 30 ? step * 0.64f : 30;
    end = top + step * (float)shown + 52; for (i = 0; i < rows; i++) if (row[i].say && *row[i].say) { int n = wrapped(0, 0, look ? 440 : 720, 16, 27, 4, NULL, row[i].say); if (n > lines) lines = n; }
    if (!look) { y = 410 - (120 + end + 27 * (float)(lines - 1)) / 2; if (y < 0) y = 0; top += y; end += y; }      /* title, list and explanation in the middle of the glass, which is from 88 to 732 */
    text_mid(640, top - 18, 38, &GOLD, title[page_now]);
    if (rows > shown) { first = at[page_now] - shown / 2; if (first < 0) first = 0; if (first > rows - shown) first = rows - shown; }
    for (i = 0; i < rows; i++) row[i].h = 0;
    for (i = first; i < first + shown; i++) {
        Row *r = &row[i]; int on = i == at[page_now]; const Ink *ink = on ? &GOLD : &AMBER; float fit = size, room = right - left - (r->value[0] ? text_w(r->value, size) + 90 : 0);
        y = top + step * ((float)(i - first) + 0.5f) + size / 2; if (text_w(r->title, fit) > room) fit = fit * room / text_w(r->title, fit);
        if (big) { text_mid(640, y, size, ink, r->title); if (on && foot < 0) draw_gun(640 - text_w(r->title, size) / 2 - 58 + 5 * sinf((float)SDL_GetTicks() / 160.0f), y - size / 2 + 2, gun_h > gun_w ? 50 : 76); }
        else {
            text(left, y, fit, ink, r->title); if (on && foot < 0) draw_gun(left - 40 + 4 * sinf((float)SDL_GetTicks() / 160.0f), y - size / 2 + 1, gun_h > gun_w ? 38 : 54);
            if (r->value[0]) {
                float vw = text_w(r->value, size); const Ink *v = r->kind == R_SET && !feature[r->n].choices ? (setting[r->n] ? &LIME : &GREY) : ink;
                if (r->kind == R_SET || r->kind == R_DEVICE || r->kind == R_OPTION) { if (on) { text(right - vw - 54, y, size, &GOLD, "<"); text(right - 16, y, size, &GOLD, ">"); } text(right - 26 - vw, y, size, v, r->value); } else text(right - vw, y, size, v, r->value);
            }
        }
        r->x = X0 + (left - 70) * U; r->w = (right - left + 80) * U; r->y = Y0 + (top + step * (float)(i - first)) * U; r->h = step * U;
    }
    if (rows > shown) { box(1078, top, 8, step * (float)shown, black, 0.45f); box(1078, top + step * (float)shown * (float)first / (float)rows, 8, step * (float)shown * (float)shown / (float)rows, amber, 0.95f); }
    { const char *say = note[0] ? note : row[at[page_now]].say; float wide = look ? 440 : 720; int n; if (say && *say) { n = wrapped(0, 0, wide, 16, 27, 4, NULL, say); if (look) wrapped(left, 594, wide, 16, 27, 4, &PALE, say); else if (n == 1) text_mid(640, end, 16, &PALE, say); else wrapped(280, end - (lines > 1 ? 0 : 8), wide, 16, 27, 3, &PALE, say); } }
    { static const struct { float x; const char *a; } b[3] = {{216, "Back"}, {640, NULL}, {1064, "Next"}}; const char *mid = row[at[page_now]].kind == R_SET || row[at[page_now]].kind == R_DEVICE || row[at[page_now]].kind == R_OPTION || row[at[page_now]].kind == R_BIND ? "Change" : "Choose"; static const struct { const char *key, *with, *button; float c[3]; } hint[3] = {{"Esc", " / ", "B", {198, 44, 40}}, {"Enter", " / ", "A", {44, 150, 62}}, {"Tab", " / ", "RB", {92, 88, 104}}}; int pad = host_has_pad();
      for (i = 0; i < 3; i++) { text_mid(b[i].x, cy - 5, 26, i == hot || i == foot ? &GOLD : &AMBER, b[i].a ? b[i].a : mid); if (i == foot) draw_gun(b[i].x - text_w(b[i].a ? b[i].a : mid, 26) / 2 - 34 + 4 * sinf((float)SDL_GetTicks() / 160.0f), cy - 17, gun_h > gun_w ? 38 : 54);
        if (!pad) text_mid(b[i].x, cy + 31, 14, &LILAC, hint[i].key);
        else { char s[20]; float x; snprintf(s, sizeof s, "%s%s", hint[i].key, hint[i].with); x = b[i].x - (text_w(s, 14) + button_w(hint[i].button)) / 2; text(x, cy + 31, 14, &LILAC, s); pad_button(x + text_w(s, 14), cy + 24, hint[i].button, hint[i].c); }
        button[i].x = X0 + (b[i].x - 185) * U; button[i].w = 370 * U; button[i].y = Y0 + (cy - 70) * U; button[i].h = 140 * U; } }
    layer_done();
    if (look && iw > 8 && ih > 8) {                 /* the middle of the game's picture as it is now, at its real size */
        int x0 = (int)(X0 + 760 * U), y0 = (int)(Y0 + 568 * U), x; box(760 - 5, 568 - 5, 260, 114, steel, 0.9f);
        for (i = 0; i < ih; i++) for (x = 0; x < iw; x++) { int sy = (h - ih) / 2 + i, sx = (w - iw) / 2 + x; if (x0 + x < w && y0 + i < h && sx >= 0 && sy >= 0) rgba[(y0 + i) * w + x0 + x] = game[sy * w + sx]; }
    }
    if (t < 160 && !menu_still) for (i = 0; i < w * h; i++) { uint32_t a = t * 256 / 160, g = game[i], c = rgba[i]; rgba[i] = 0xff000000u | (((c & 0xff00ff) * a + (g & 0xff00ff) * (256 - a)) >> 8 & 0xff00ff) | (((c & 0xff00) * a + (g & 0xff00) * (256 - a)) >> 8 & 0xff00); }
}
