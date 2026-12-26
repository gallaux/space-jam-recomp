/* The main menu's picture. Its middle button says Online Play and the television Marvin's helper holds says Options, on every version:
 * the words are put together from the letters of the buttons beside them. With the PlayStation disc the whole menu is that version's
 * (background, frames and buttons), with the Saturn disc the background. The game itself sees nothing of it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "enhance.h"
#include "sprites.h"
#define BUTTONS 26                                  /* FLUFF's sets */
#define HELPER 29
static uint8_t bmp[64000], bmp_pal[768]; static int have_bmp; static const uint32_t *console;
void main_menu_init(const char *data_dir, const uint32_t *background) {
    char p[700]; FILE *f; static uint8_t b[66000]; size_t n; uint32_t at; int y, i; console = background;
    snprintf(p, sizeof p, "%s/ART/MENUBKG.BMP", data_dir); if (!(f = fopen(p, "rb"))) return;
    n = fread(b, 1, sizeof b, f); fclose(f); at = b[10] | (uint32_t)b[11] << 8; if (n < 1078 + 64000 || at + 64000 > n) return;
    for (y = 0; y < 200; y++) memcpy(bmp + y * 320, b + at + (199 - y) * 320, 320);
    for (i = 0; i < 768; i++) bmp_pal[i] = b[54 + i / 3 * 4 + 2 - i % 3];
    have_bmp = 1;
}
/* "Online" over "Play": columns of the lit pictures "Options" (0) and "Play Game" (1), and what they move by. PC, then PlayStation. */
typedef struct { uint8_t from, a, b, up, low; int8_t x, y; } Letter;
static const Letter letters[2][10] = {              /* in the pictures they touch: cut between them, and set one apart */
    {{0, 10, 24, 6, 17, 15, -4}, {0, 62, 73, 9, 17, 30, -4}, {1, 15, 21, 7, 17, 41, -5}, {0, 45, 51, 8, 17, 48, -4}, {0, 62, 73, 9, 17, 55, -4}, {1, 79, 88, 10, 17, 67, -5}, {1, 4, 16, 8, 17, 26, 6}, {1, 15, 21, 7, 17, 38, 6}, {1, 21, 30, 10, 17, 45, 6}, {1, 31, 43, 10, 20, 55, 6}},
    {{0, 11, 25, 8, 20, 17, -6}, {0, 64, 75, 12, 20, 32, -6}, {1, 17, 24, 9, 21, 43, -7}, {0, 47, 53, 10, 20, 51, -6}, {0, 64, 75, 12, 20, 58, -6}, {1, 81, 89, 13, 20, 70, -7}, {1, 6, 18, 10, 20, 27, 6}, {1, 17, 24, 9, 21, 39, 6}, {1, 23, 31, 13, 20, 47, 6}, {1, 32, 45, 13, 23, 56, 6}}};
/* the l has its foot under the P (whose last column is the l's first), and the a begins beside its stem */
static int others(int ps, int i, int x, int y) { int foot = ps ? 19 : 15, col = ps ? 17 : 15; return i == 6 ? x == col && y >= foot : i == 2 || i == 7 ? (x == col && y < foot) || (ps && x > 21 && y > 13) : 0; }
static int lettering(const uint8_t *p) { return p[0] > p[2] + 14 && p[0] * 10 >= p[1] * 9; }

static int k[3];
static uint32_t lit(const uint8_t *p, int of) { return 0xff000000u | (uint32_t)(p[0] * k[0] / 256 * of / 256) << 16 | (uint32_t)(p[1] * k[1] / 256 * of / 256) << 8 | (uint32_t)(p[2] * k[2] / 256 * of / 256); }
static void dot(uint32_t *out, int x, int y, int lines, uint32_t c) { int r; if (x >= 0 && x < 320 && y >= 0 && y < ENH_H / lines) for (r = 0; r < lines; r++) out[(y * lines + r) * 320 + x] = c; }

/* the television: what it said taken out, and OPTIONS in its red */
static void helper(uint32_t *out, const SpriteSeen *s, const uint8_t *v) {
    static const char *const font[7][8] = {{".##.", "#..#", "#..#", "#..#", "#..#", "#..#", ".##."}, {"....", "....", "###.", "#..#", "#..#", "###.", "#...", "#..."}, {"...", ".#.", "###", ".#.", ".#.", ".#.", "..#"}, {".", "#", ".", "#", "#", "#", "#"},
                                           {"....", "....", ".##.", "#..#", "#..#", "#..#", ".##."}, {"....", "....", "###.", "#..#", "#..#", "#..#", "#..#"}, {"....", "....", ".###", "#...", ".##.", "...#", "###."}};
    static const uint8_t back[3] = {18, 15, 16}, red[3] = {214, 6, 4}, low[3] = {176, 6, 4}; int x, y, i, j, at = 7;
    if (s->frame != 1 && s->frame != 2) return;
#define THERE(X, Y) (s->x + (X) >= 0 && s->x + (X) < 320 && s->y + (Y) >= 0 && s->y + (Y) < 200 && v[(s->y + (Y)) * 320 + s->x + (X)] == s->px[(Y) * s->w + (X)])
    for (y = 40; y < 60 && y < s->h; y++) for (x = 7; x < 40 && x < s->w; x++) { const uint8_t *c = vga_dac + 3 * s->px[y * s->w + x]; if (c[0] > c[1] + 5 && c[1] < 14 && THERE(x, y)) dot(out, s->x + x, s->y + y, 6, lit(back, 256)); }
    for (i = 0; i < 7; at += (int)strlen(font[i++][0]) + 1) for (j = 0; j < 8 && font[i][j]; j++) for (x = 0; font[i][j][x]; x++) if (font[i][j][x] == '#' && at + x < s->w && 46 + j < s->h && THERE(at + x, 46 + j)) dot(out, s->x + at + x, s->y + 46 + j, 6, lit(j > 4 ? low : red, 256));
}
/* one button: which 0 Play Game, 1 Online Play, 2 Intergalactic Tournament */
static int blank;                                   /* no words */
static int console_button(uint32_t *out, int which, int on) {
    static const int number[3] = {4, 3, 2}, frame_at[3] = {0, 106, 212}; int w, h, w2, h2, x, y, i, of = on ? 256 : 150; const uint8_t *pal, *pal2, *s = sprites_picture("mb", number[which], &w, &h, &pal), *t = sprites_picture("mb", 4, &w2, &h2, &pal2), *f, *fp; int fw, fh, x0 = frame_at[which] + 6, y0 = 200;
    if (!s || !t || !(f = sprites_picture("mp", 0, &fw, &fh, &fp))) return 0;
    for (y = 0; y < fh; y++) for (x = 0; x < fw; x++) if (f[y * fw + x]) dot(out, frame_at[which] + x, 197 + y, 5, lit(fp + 3 * f[y * fw + x], 256));
    if (blank && which != 1) {                      /* its own shape and colour, but the light on it is the middle one's: words are drawn over its own */
        int w3, h3, c; const uint8_t *pal3, *m = sprites_picture("mb", 3, &w3, &h3, &pal3), *own = pal + 3 * s[3 * w + 70], *mid; if (!m) return 0; mid = pal3 + 3 * m[3 * w3 + 70];
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) if (s[y * w + x]) {
            const uint8_t *p = pal + 3 * s[y * w + x], *q; uint8_t n[3]; int a, b, near_ = 0; if (x < w3 && y < h3 && m[y * w3 + x]) {
                q = pal3 + 3 * m[y * w3 + x]; if (x > 9 && x < 92 && y > 1 && y < 30) for (b = -1; b <= 1; b++) for (a = -1; a <= 1; a++) near_ |= lettering(pal3 + 3 * m[(y + b) * w3 + x + a]); if (near_) q = mid;
                for (c = 0; c < 3; c++) { int v = q[c] + own[c] - mid[c]; n[c] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); } p = n; }
            dot(out, x0 + x, y0 + y, 5, lit(p, 256));
        }
        return 1;
    }
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) if (s[y * w + x]) {
        const uint8_t *p = pal + 3 * s[y * w + x]; int word = x > 5 && x < 92 && y > 1 && y < 30, near_ = lettering(p), a, b;
        if ((which == 1 || blank) && word && x > 9) { for (b = -1; b <= 1; b++) for (a = -1; a <= 1; a++) near_ |= lettering(pal + 3 * s[(y + b) * w + x + a]); if (near_) p = pal + 3 * s[3 * w + 70]; }
        dot(out, x0 + x, y0 + y, 5, lit(p, lettering(p) ? of : 256));
    }
    if (which == 1 && !blank) for (i = 0; i < 10; i++) { const Letter *l = &letters[1][i]; const uint8_t *q = l->from ? t : s, *qp = l->from ? pal2 : pal; int W = l->from ? w2 : w;
        for (y = l->up; y < l->low + 1; y++) for (x = l->a; x < l->b; x++) if (lettering(qp + 3 * q[y * W + x]) && !others(1, i, x, y)) dot(out, x0 + l->x + x - l->a, y0 + y + l->y, 5, lit(qp + 3 * q[y * W + x], of)); }
    return 1;
}
/* The game draws the three buttons lit, and over those not chosen the same words again, darker. a: "Options", b: "Play Game", both lit; want: the menu as drawn */
static void pc_button(uint32_t *out, const SpriteSeen *a, const SpriteSeen *b, const uint8_t *v, const uint8_t *want, int on) {
    int x, y, i, c, u, t; uint8_t back = a->px[5 * a->w + 70];
#define PLAIN(X, Y, q) do { const uint8_t *p_ = vga_dac + 3 * (q); int f_ = lettering(p_) && !on ? 165 : 256; dot(out, X, Y, 6, 0xff000000u | (uint32_t)(p_[0] * 255 / 63 * f_ / 256) << 16 | (uint32_t)(p_[1] * 255 / 63 * f_ / 256) << 8 | (uint32_t)(p_[2] * 255 / 63 * f_ / 256)); } while (0)
#define SHOWN(X, Y) ((X) >= 0 && (X) < 320 && (Y) >= 0 && (Y) < 200 && v[(Y) * 320 + (X)] == want[(Y) * 320 + (X)])
    for (y = 1; y < 27 && y < a->h; y++) for (x = 6; x < 87 && x < a->w; x++) if (SHOWN(a->x + x, a->y + y)) {
        int near_ = 0; for (t = -1; t <= 1; t++) for (u = -1; u <= 1; u++) near_ |= lettering(vga_dac + 3 * a->px[(y + t) * a->w + x + u]);
        c = a->px[y * a->w + x]; if (c && (near_ || want[(a->y + y) * 320 + a->x + x] != c)) PLAIN(a->x + x, a->y + y, back);
    }
    for (i = 0; i < 10; i++) { const Letter *l = &letters[0][i]; const SpriteSeen *q = l->from ? b : a;
        for (y = l->up; y < l->low + 1; y++) for (x = l->a; x < l->b; x++) { int X = a->x + l->x + x - l->a, Y = a->y + y + l->y; c = q->px[y * q->w + x]; if (lettering(vga_dac + 3 * c) && !others(0, i, x, y) && SHOWN(X, Y)) PLAIN(X, Y, c); } }
}
int main_menu_frame(uint32_t *to) {
    static uint32_t art[320 * ENH_H]; int y, i, all = 1; if (!console || !enhance_use[0]) return 0;
    k[0] = k[1] = k[2] = 256; for (y = 0; y < 240; y++) for (i = 0; i < 5; i++) memcpy(art + (y * 5 + i) * 320, console + y * 320, 320 * 4);
    blank = 1; for (i = 0; i < 3; i++) all &= console_button(art, i, 1); blank = 0;
    for (y = 0; y < 240; y++) memcpy(to + y * 320, art + y * 5 * 320, 320 * 4);
    return 1 + all;
}
int main_menu_picture(uint32_t *out) {
    static uint8_t want[64000]; const uint8_t *v = M + VGA_BASE; SpriteSeen s; int l, i, x, y, best = -1, most = 0, n, c, all[3] = {1, 1, 1}, now[3] = {0}, on, full, dark = 0, seen = 0; const uint32_t *back = enhance_use[0] ? console : NULL; const uint8_t *bulb; SpriteSeen a = {0}, b = {0};
    if (!have_bmp) return 0;
    for (l = 0; l < 2; l++) { int title = 0, middle = 0; for (i = 0; sprites_seen_at(l, i, &s); i++) { title |= s.set == HELPER && s.frame == 0; middle |= s.set == BUTTONS && (s.frame == 14 || s.frame == 15); }
        if (!title || !middle) continue;
        memcpy(want, bmp, sizeof want); for (i = 0; sprites_seen_at(l, i, &s); i++) for (y = 0; y < s.h; y++) for (x = 0; x < s.w; x++) if (s.px[y * s.w + x] && s.x + x >= 0 && s.x + x < 320 && s.y + y >= 0 && s.y + y < 200) want[(s.y + y) * 320 + s.x + x] = s.px[y * s.w + x];
        for (n = 0, i = 0; i < 64000; i += 7) n += v[i] == want[i]; if (n > most) { most = n; best = l; } }
    if (best < 0 || most < 64000 / 7 * 6 / 10) return 0;
    for (i = 0; i < 64000; i += 7) if (v[i] == bmp[i]) for (c = 0; c < 3; c++) { all[c] += bmp_pal[3 * bmp[i] + c]; now[c] += vga_dac[3 * v[i] + c] * 255 / 63; }
    for (c = 0; c < 3; c++) { k[c] = now[c] * 256 / all[c]; if (k[c] > 244) k[c] = 256; }
    for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) { const uint8_t *p = vga_dac + 3 * v[y * 320 + x]; dot(out, x, y, 6, 0xff000000u | (uint32_t)(p[0] * 255 / 63) << 16 | (uint32_t)(p[1] * 255 / 63) << 8 | (uint32_t)(p[2] * 255 / 63)); }
    memcpy(want, bmp, sizeof want);                 /* what the console's picture stands for: the bare menu, without what moves in front of it */
    for (i = 0; sprites_seen_at(best, i, &s); i++) if ((s.set == HELPER && !s.frame) || (s.set == BUTTONS && s.frame >= 12 && s.frame <= 18)) {
        for (y = 0; y < s.h; y++) for (x = 0; x < s.w; x++) if (s.px[y * s.w + x] && s.x + x >= 0 && s.x + x < 320 && s.y + y >= 0 && s.y + y < 200) want[(s.y + y) * 320 + s.x + x] = s.px[y * s.w + x];
        if (s.set == BUTTONS && s.frame < 18) { if (s.frame & 1) dark |= 1 << (s.frame - 12); else dark &= ~(2 << (s.frame - 12));     /* the one chosen comes over its darker words */
            if (s.frame == 14) { a = s; seen |= 1; } else if (s.frame == 16) { b = s; seen |= 2; } }
    }
    if (back && sprites_picture("mb", 4, &x, &y, &bulb)) for (i = 0; sprites_seen_at(best, i, &s); i++) if (s.set == BUTTONS && s.frame > 18)      /* the bulbs the finger lights: the PlayStation's menu has none */
        for (y = 0; y < s.h; y++) for (x = 0; x < s.w; x++) if (s.px[y * s.w + x] && s.x + x >= 0 && s.x + x < 320 && s.y + y >= 0 && s.y + y < 200) want[(s.y + y) * 320 + s.x + x] = s.px[y * s.w + x];
    on = !(dark >> 5 & 1) ? 0 : !(dark >> 3 & 1) ? 1 : !(dark >> 1 & 1) ? 2 : -1;
    enhance_what = "main menu"; full = 0;
    if (back) {
        static uint32_t art[320 * ENH_H]; for (y = 0; y < 240; y++) for (x = 0; x < 320; x++) { uint32_t q = back[y * 320 + x]; uint8_t p[3] = {(uint8_t)(q >> 16), (uint8_t)(q >> 8), (uint8_t)q}; dot(art, x, y, 5, lit(p, 256)); }
        full = console_button(art, 0, on == 0) && console_button(art, 1, on == 1) && console_button(art, 2, on == 2);
        for (y = 0; y < (full ? 200 : 160); y++) for (x = 0; x < 320; x++) if (v[y * 320 + x] == want[y * 320 + x]) for (i = 0; i < 6; i++) out[(y * 6 + i) * 320 + x] = art[(y * 6 + i) * 320 + x];
    }
    for (i = 0; sprites_seen_at(best, i, &s); i++) if (s.set == HELPER) helper(out, &s, v);
    if (!full && seen == 3) pc_button(out, &a, &b, v, want, on == 1);
    return 1;
}
