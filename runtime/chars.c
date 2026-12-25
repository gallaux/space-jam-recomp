/* TOM/PLAYERS/NAME.BIN, its .LOS part: blocks of 4 x 4 pixels in 16, 32 or 64 colours, and pictures made of them. A picture is a
 * string of bits, lowest first: for each block one bit (0 = nothing there), two for how long the number is, the number.
 * Which DOS picture is which is found by looking: the same drawing differs by 31 to 64 (below), any other by 120 and more. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "chars.h"
#include "cpu.h"
#include "rt.h"
#define TW 12
#define TH 16
typedef struct { uint8_t *px; short w, h; int who; uint8_t thumb[TW * TH]; } Pic;
static Pic *pic; static int npic;
static uint8_t colour[17][64][3]; static int ncolour[17];
int chars_there;
static uint32_t L32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t L16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }

static void thumbnail(uint8_t *t, const uint8_t *px, int w, int h, int stride) {     /* how much of each of 12 x 16 parts is filled */
    int sum[TW * TH] = {0}, n[TW * TH] = {0}, x, y;
    for (y = 0; y < TH * 3; y++) for (x = 0; x < TW * 3; x++) { int k = y / 3 * TW + x / 3; sum[k] += px[(y * 2 + 1) * h / (TH * 6) * stride + (x * 2 + 1) * w / (TW * 6)] != 0; n[k]++; }
    for (x = 0; x < TW * TH; x++) t[x] = (uint8_t)(sum[x] * 255 / n[x]);
}
static void block(const uint8_t *b, const uint8_t *end, int bits, int i, uint8_t *to, int stride) {
    uint32_t hi[4] = {0}, w[2]; int r, x; const uint8_t *a;
    if (bits == 4) { a = b + 8 * i; if (a + 8 > end) return; for (r = 0; r < 4; r++) { uint32_t v = L16(a + 2 * r); for (x = 0; x < 4; x++) to[r * stride + x] = v >> 4 * x & 15; } return; }
    if (bits == 5) { uint32_t h; a = b + 20 * (i / 2); if (a + 20 > end) return; h = L32(a); if (!(i & 1)) h <<= 4; for (r = 0; r < 4; r++) hi[r] = h >> r & 0x10101010u; a += 4 + 8 * (i & 1); }
    else { uint32_t h; a = b + 12 * i; if (a + 12 > end) return; h = L32(a); hi[0] = h << 4 & 0x30303030u; hi[1] = h << 2 & 0x30303030u; hi[2] = h & 0x30303030u; hi[3] = h >> 2 & 0x30303030u; a += 4; }
    w[0] = L32(a); w[1] = L32(a + 4);
    for (r = 0; r < 4; r++) { uint32_t v = (w[r / 2] >> 4 * (r & 1) & 0x0f0f0f0fu) | hi[r]; for (x = 0; x < 4; x++) to[r * stride + x] = (uint8_t)(v >> 8 * x); }
}
static void load(const char *path, int who) {
    FILE *f = fopen(path, "rb"); uint8_t *d = NULL; const uint8_t *b = NULL, *end; long n; uint32_t p = 4, k, count, blocks, pal, bits, size[4], base[4]; int i, c;
    if (!f) return;
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f);
    if (n > 200 && (d = calloc(1, (size_t)n + 16)) && fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); d = NULL; }
    fclose(f); if (!d) return;
    end = d + n;
    for (k = L32(d); k && k < 9 && p + 64 < (uint32_t)n; k--) { size_t l = strnlen((char *)d + p, 32); uint32_t at = L32(d + p + ((l + 4) & ~3u)); if (l > 4 && !strcmp((char *)d + p + l - 4, ".LOS")) b = d + at + 12; p += (uint32_t)((l + 4) & ~3u) + 8; }
    if (!b || b + 80 > end || b[0] != 3) { free(d); return; }
    blocks = L16(b + 2); pal = L16(b + 4); ncolour[who] = (int)L16(b + 6); count = L16(b + 10); bits = 4 + L16(b + 14);
    if (bits > 6 || ncolour[who] > 64 || b + blocks > end || count > 600) { free(d); return; }
    for (i = 0; i < 4; i++) { size[i] = 0; for (k = L32(b + 40 + 4 * i); k; k &= k - 1) size[i]++; base[i] = L32(b + 56 + 4 * i); }
    for (i = 0; i < ncolour[who]; i++) { uint32_t v = L16(b + pal + 2 * i); for (c = 0; c < 3; c++) colour[who][i][c] = (uint8_t)((v >> 5 * c & 31) * 255 / 31); }
    for (k = 0; k < count; k++) {
        const uint8_t *o = b + L32(b + 72 + 4 * k), *s; int w, h, cw, ch, x, y, x0 = 999, x1 = -1, y0 = 999, y1 = -1; uint8_t *full; uint64_t v = 0; int have = 0; Pic *q;
        if (o < b || o + 16 > end) continue;
        w = o[4] + 1; h = o[6] + 1; cw = (w + 3) / 4; ch = (h + 3) / 4; s = o + 14; if ((int)L16(o + 12) != cw * ch) continue;
        full = calloc(1, (size_t)(cw * ch * 16)); if (!full) break;
        for (i = 0; i < cw * ch; i++) {
            while (have <= 48 && s + 2 <= end) { v |= (uint64_t)L16(s) << have; s += 2; have += 16; }
            if (!(v & 1)) { v >>= 1; have--; continue; }
            c = (int)(v >> 1 & 3); block(b + blocks, end, (int)bits, (int)(base[c] + (uint32_t)(v >> 3 & ((1u << size[c]) - 1))), full + i / cw * cw * 16 + i % cw * 4, cw * 4); v >>= 3 + size[c]; have -= 3 + (int)size[c];
        }
        for (y = 0; y < ch * 4; y++) for (x = 0; x < cw * 4; x++) if (full[y * cw * 4 + x]) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
        if (x1 >= 0) {
            if (npic % 512 == 0) { Pic *t = realloc(pic, sizeof *pic * (size_t)(npic + 512)); if (!t) { free(full); break; } pic = t; }
            q = pic + npic; q->w = (short)(x1 - x0 + 1); q->h = (short)(y1 - y0 + 1); q->who = who; q->px = malloc((size_t)(q->w * q->h));
            if (q->px) { for (y = 0; y < q->h; y++) memcpy(q->px + y * q->w, full + (y0 + y) * cw * 4 + x0, (size_t)q->w); thumbnail(q->thumb, q->px, q->w, q->h, q->w); npic++; }
        }
        free(full);
    }
    free(d);
}
void chars_init(const char *dir) {
    static const char *const name[17] = {"BB", "DD", "EF", "FL", "LB", "M1", "M2", "M3", "M4", "M5", "MJ1", "PL", "PP", "SY", "TD", "WC", "YS"}; int i;
    for (i = 0; i < 17; i++) { char p[800]; snprintf(p, sizeof p, "%s/data/TOM/PLAYERS/%s.BIN", dir, name[i]); load(p, i); }
    chars_there = npic > 0;
    if (npic) fprintf(stderr, "[better] %d pictures of the players\n", npic);
}

/* --- colours: only once the palette has stood still, not in a fade */
static uint8_t seen[768], pal[768]; static int still, settled; static uint8_t map[17][64]; static uint8_t mapped[17];
#define NKNOWN 4096
static struct { uint64_t key; int state; CharPicture p; } known[NKNOWN]; static int nknown;
static void forget(void) { int i; for (i = 0; i < NKNOWN; i++) if (known[i].state == 2) free((void *)known[i].p.px); memset(known, 0, sizeof known); nknown = 0; memset(mapped, 0, sizeof mapped); }
void chars_palette(void) {
    if (memcmp(seen, vga_dac, 768)) { memcpy(seen, vga_dac, 768); still = 0; return; }
    if (++still < 8 || (settled && !memcmp(pal, seen, 768))) return;
    memcpy(pal, seen, 768); settled = 1; forget();
}
const uint8_t *chars_pal(void) { return settled ? pal : NULL; }
static int apart(const uint8_t *a, int dos) { int c, m = 0; for (c = 0; c < 3; c++) { int d = abs(a[c] - pal[dos * 3 + c] * 255 / 63); if (d > m) m = d; } return m; }
static void make_map(int who) {
    int i, j, c; mapped[who] = 1;
    for (i = 1; i < ncolour[who]; i++) { long best = 1L << 30; for (j = 1; j < 256; j++) { long d = 0; for (c = 0; c < 3; c++) { int e = colour[who][i][c] - pal[j * 3 + c] * 255 / 63; d += (long)e * e * (c == 1 ? 4 : c == 0 ? 3 : 2); } if (d < best) { best = d; map[who][i] = (uint8_t)j; } } }
}
const CharPicture *chars_find(const uint8_t *px, int w, int h, int stride) {
    int x, y, x0 = 999, x1 = -1, y0 = 999, y1 = -1, i, j, k, cw, ch, near_[6], score[6], best = 1 << 30, bi = -1, bx = 0, by = 0; uint64_t key = 1469598103934665603u; uint8_t t[TW * TH]; const uint8_t *c; uint8_t *o; CharPicture *r; const Pic *q;
    if (!settled || still < 8 || w > 250 || h > 200) return NULL;
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) { uint8_t v = px[y * stride + x]; key = (key ^ v) * 1099511628211u; if (v) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; } }
    key ^= (uint64_t)w << 32 ^ (uint64_t)h << 48;
    for (k = (int)((key ^ key >> 32) % NKNOWN); known[k].state; k = (k + 1) % NKNOWN) if (known[k].key == key) return known[k].state == 2 ? &known[k].p : NULL;
    if (nknown > NKNOWN * 3 / 4) { forget(); k = (int)((key ^ key >> 32) % NKNOWN); }
    known[k].key = key; known[k].state = 1; nknown++;
    cw = x1 - x0 + 1; ch = y1 - y0 + 1; if (cw < 10 || ch < 10) return NULL;
    c = px + y0 * stride + x0; thumbnail(t, c, cw, ch, stride);
    for (j = 0; j < 6; j++) { near_[j] = -1; score[j] = 1 << 30; }
    for (i = 0; i < npic; i++) {
        int s = 0; q = pic + i; if (abs(q->w - cw) > 3 + cw / 8 || abs(q->h - ch) > 3 + ch / 8) continue;
        for (j = 0; j < TW * TH; j++) s += abs(q->thumb[j] - t[j]);
        s += 40 * (abs(q->w - cw) + abs(q->h - ch));
        for (j = 5; j >= 0 && s < score[j]; j--) if (j < 5) { score[j + 1] = score[j]; near_[j + 1] = near_[j]; }
        if (j < 5) { score[j + 1] = s; near_[j + 1] = i; }
    }
    for (j = 0; j < 6 && near_[j] >= 0; j++) { int ox, oy; q = pic + near_[j];
        for (oy = -2; oy <= q->h - ch + 2; oy++) for (ox = -2; ox <= q->w - cw + 2; ox++) {
            long s = 0; int n = 0;
            for (y = 0; y < ch; y++) for (x = 0; x < cw; x++) { int sx = x + ox, sy = y + oy; uint8_t a = sx >= 0 && sx < q->w && sy >= 0 && sy < q->h ? q->px[sy * q->w + sx] : 0, b = c[y * stride + x]; if (!a && !b) continue; n++; s += a && b ? apart(colour[q->who][a], b) : 255; }
            if (n && s / n < best) { best = (int)(s / n); bi = near_[j]; bx = ox; by = oy; }
        } }
    if (rt_cfg.verbose) fprintf(stderr, "[chars] %d x %d: picture %d, differs by %d\n", cw, ch, bi, best);
    if (bi < 0 || best > 90) return NULL;
    q = pic + bi; if (!mapped[q->who]) make_map(q->who);
    r = &known[k].p; r->left = bx - x0 > 0 ? bx - x0 : 0; r->top = by - y0 > 0 ? by - y0 : 0; if (r->left > 3) r->left = 3; if (r->top > 3) r->top = 3;
    {   int right = q->w - bx + x0 - w, low = q->h - by + y0 - h; right = right < 0 ? 0 : right > 3 ? 3 : right; low = low < 0 ? 0 : low > 3 ? 3 : low; r->w = w + r->left + right; r->h = h + r->top + low; }
    if (!(o = calloc(1, (size_t)(r->w * r->h)))) return NULL;
    for (y = 0; y < r->h; y++) for (x = 0; x < r->w; x++) { int sx = x - r->left - x0 + bx, sy = y - r->top - y0 + by; if (sx >= 0 && sx < q->w && sy >= 0 && sy < q->h && q->px[sy * q->w + sx]) o[y * r->w + x] = map[q->who][q->px[sy * q->w + sx]]; }
    r->px = o; known[k].state = 2;
    return r;
}
