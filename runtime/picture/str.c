#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "str.h"
#define SECT 2336

struct Str {
    uint8_t *d;
    uint32_t n;
    int w, h, count, cur;
    uint32_t (*first)[2];
    uint32_t *px;
    uint8_t *bs;
};

/* MPEG-1 run/level codes as the MDEC uses them (without the sign bit) */
static const struct {
    const char *c;
    uint8_t run, lev;
} AC[] = {
    {"11", 0, 1},
    {"011", 1, 1},
    {"0100", 0, 2},
    {"0101", 2, 1},
    {"00101", 0, 3},
    {"00111", 3, 1},
    {"00110", 4, 1},
    {"000110", 1, 2},
    {"000111", 5, 1},
    {"000101", 6, 1},
    {"000100", 7, 1},
    {"0000110", 0, 4},
    {"0000100", 2, 2},
    {"0000111", 8, 1},
    {"0000101", 9, 1},
    {"00100110", 0, 5},
    {"00100001", 0, 6},
    {"00100101", 1, 3},
    {"00100100", 3, 2},
    {"00100111", 10, 1},
    {"00100011", 11, 1},
    {"00100010", 12, 1},
    {"00100000", 13, 1},
    {"0000001010", 0, 7},
    {"0000001100", 1, 4},
    {"0000001011", 2, 3},
    {"0000001111", 4, 2},
    {"0000001001", 5, 2},
    {"0000001110", 14, 1},
    {"0000001101", 15, 1},
    {"0000001000", 16, 1},
    {"000000011101", 0, 8},
    {"000000011000", 0, 9},
    {"000000010011", 0, 10},
    {"000000010000", 0, 11},
    {"000000011011", 1, 5},
    {"000000010100", 2, 4},
    {"000000011100", 3, 3},
    {"000000010010", 4, 3},
    {"000000011110", 6, 2},
    {"000000010101", 7, 2},
    {"000000010001", 8, 2},
    {"000000011111", 17, 1},
    {"000000011010", 18, 1},
    {"000000011001", 19, 1},
    {"000000010111", 20, 1},
    {"000000010110", 21, 1},
    {"0000000011010", 0, 12},
    {"0000000011001", 0, 13},
    {"0000000011000", 0, 14},
    {"0000000010111", 0, 15},
    {"0000000010110", 1, 6},
    {"0000000010101", 1, 7},
    {"0000000010100", 2, 5},
    {"0000000010011", 3, 4},
    {"0000000010010", 5, 3},
    {"0000000010001", 9, 2},
    {"0000000010000", 10, 2},
    {"0000000011111", 22, 1},
    {"0000000011110", 23, 1},
    {"0000000011101", 24, 1},
    {"0000000011100", 25, 1},
    {"0000000011011", 26, 1},
    {"00000000011111", 0, 16},
    {"00000000011110", 0, 17},
    {"00000000011101", 0, 18},
    {"00000000011100", 0, 19},
    {"00000000011011", 0, 20},
    {"00000000011010", 0, 21},
    {"00000000011001", 0, 22},
    {"00000000011000", 0, 23},
    {"00000000010111", 0, 24},
    {"00000000010110", 0, 25},
    {"00000000010101", 0, 26},
    {"00000000010100", 0, 27},
    {"00000000010011", 0, 28},
    {"00000000010010", 0, 29},
    {"00000000010001", 0, 30},
    {"00000000010000", 0, 31},
    {"000000000011000", 0, 32},
    {"000000000010111", 0, 33},
    {"000000000010110", 0, 34},
    {"000000000010101", 0, 35},
    {"000000000010100", 0, 36},
    {"000000000010011", 0, 37},
    {"000000000010010", 0, 38},
    {"000000000010001", 0, 39},
    {"000000000010000", 0, 40},
    {"000000000011111", 1, 8},
    {"000000000011110", 1, 9},
    {"000000000011101", 1, 10},
    {"000000000011100", 1, 11},
    {"000000000011011", 1, 12},
    {"000000000011010", 1, 13},
    {"000000000011001", 1, 14},
    {"0000000000010011", 1, 15},
    {"0000000000010010", 1, 16},
    {"0000000000010001", 1, 17},
    {"0000000000010000", 1, 18},
    {"0000000000010100", 6, 3},
    {"0000000000011010", 11, 2},
    {"0000000000011001", 12, 2},
    {"0000000000011000", 13, 2},
    {"0000000000010111", 14, 2},
    {"0000000000010110", 15, 2},
    {"0000000000010101", 16, 2},
    {"0000000000011111", 27, 1},
    {"0000000000011110", 28, 1},
    {"0000000000011101", 29, 1},
    {"0000000000011100", 30, 1},
    {"0000000000011011", 31, 1},
};

static struct {
    uint8_t len, run, lev;
} vlc[65536]; /* by the next 16 bits */

static const uint8_t QT[64] = {2,  16, 19, 22, 26, 27, 29, 34, 16, 16, 22, 24, 27, 29, 34, 37, 19, 22, 26, 27, 29, 34,
                               34, 38, 22, 22, 26, 27, 29, 34, 37, 40, 22, 26, 27, 29, 32, 35, 40, 48, 26, 27, 29, 32,
                               35, 40, 48, 58, 26, 27, 29, 34, 38, 46, 56, 69, 27, 29, 35, 38, 46, 56, 69, 83};
static const uint8_t ZZ[64] = {0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48,
                               41, 34, 27, 20, 13, 6,  7,  14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23,
                               30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
static float COS[8][8];

static void tables(void) {
    int i, j;
    if (vlc[0xffff].len) return;
    for (i = 0; i < (int)(sizeof AC / sizeof *AC); i++) {
        int n = (int)strlen(AC[i].c);
        unsigned v = 0;
        for (j = 0; j < n; j++) v = v << 1 | (unsigned)(AC[i].c[j] - '0');
        for (j = 0; j < 1 << (16 - n); j++) {
            unsigned k = v << (16 - n) | (unsigned)j;
            vlc[k].len = (uint8_t)n;
            vlc[k].run = AC[i].run;
            vlc[k].lev = AC[i].lev;
        }
    }
    for (i = 0; i < 8; i++)
        for (j = 0; j < 8; j++)
            COS[i][j] = (float)(cos((2 * i + 1) * j * 3.14159265358979 / 16) * (j ? .5 : .353553390593));
}

typedef struct {
    const uint8_t *p, *e;
    uint32_t v;
    int n;
} Bits;

static uint32_t peek(Bits *b, int n) {
    while (b->n < n) {
        uint32_t w = b->p + 1 < b->e ? b->p[0] | (uint32_t)b->p[1] << 8 : 0;
        b->p += 2;
        b->v = b->v << 16 | w;
        b->n += 16;
    }
    return b->v >> (b->n - n) & ((1u << n) - 1);
}

static uint32_t get(Bits *b, int n) {
    uint32_t v = peek(b, n);
    b->n -= n;
    return v;
}

static int dc3(Bits *b, int luma) { /* version 3: size, then difference */
    int s = 0;
    uint32_t v;
    if (luma) {
        if (!get(b, 1))
            s = 1 + (int)get(b, 1);
        else if (!get(b, 1))
            s = get(b, 1) ? 3 : 0;
        else {
            s = 4;
            while (s < 8 && get(b, 1)) s++;
        }
    } else {
        if (!get(b, 1))
            s = (int)get(b, 1);
        else {
            s = 2;
            while (s < 8 && get(b, 1)) s++;
        }
    }
    if (!s) return 0;
    v = get(b, s);
    return v >> (s - 1) ? (int)v : (int)v - (1 << s) + 1;
}

static int block(Bits *b, int ver, int q, int kind, int *pred, float *o) {
    float c[64] = {0}, t[64];
    int k = 0, x, y, i;
    if (ver == 3) {
        pred[kind] += dc3(b, kind == 2) * 4;
        c[0] = (float)(pred[kind] * QT[0]);
    } else {
        int d = (int)get(b, 10);
        if (d & 512) d -= 1024;
        c[0] = (float)(d * QT[0]);
    }
    for (;;) {
        uint32_t v;
        int run, lev;
        if (peek(b, 2) == 2) {
            get(b, 2);
            break;
        }
        if (peek(b, 6) == 1) {
            get(b, 6);
            run = (int)get(b, 6);
            lev = (int)get(b, 10);
            if (lev & 512) lev -= 1024;
        } else {
            v = peek(b, 16);
            if (!vlc[v].len) return 0;
            b->n -= vlc[v].len;
            run = vlc[v].run;
            lev = get(b, 1) ? -vlc[v].lev : vlc[v].lev;
        }
        k += run + 1;
        if (k > 63) return 0;
        c[ZZ[k]] = (float)(lev * QT[ZZ[k]] * q) / 8.f;
    }
    for (y = 0; y < 8; y++)
        for (x = 0; x < 8; x++) {
            float s = 0;
            for (i = 0; i < 8; i++) s += c[y * 8 + i] * COS[x][i];
            t[y * 8 + x] = s;
        }
    for (x = 0; x < 8; x++)
        for (y = 0; y < 8; y++) {
            float s = 0;
            for (i = 0; i < 8; i++) s += t[i * 8 + x] * COS[y][i];
            o[y * 8 + x] = s;
        }
    return 1;
}

static uint32_t clip(float v) { return v < 0 ? 0 : v > 255 ? 255 : (uint32_t)(v + .5f); }

const uint32_t *str_picture(Str *s, int f) {
    uint32_t i, k = 0;
    int mx, my, ver, q, pred[3] = {0};
    Bits b;
    if (f < 0) f = 0;
    if (f >= s->count) f = s->count - 1;
    if (f == s->cur) return s->px;
    s->cur = f;
    for (i = s->first[f][0]; i < s->n; i++) { /* gather this picture's sectors */
        const uint8_t *p = s->d + i * SECT + 8;
        if (p[0] != 0x60 || p[1] != 1 || (s->d[i * SECT + 2] & 4)) continue;
        if (p[4] != k) break;
        memcpy(s->bs + k * 2016, p + 32, 2016);
        if (++k == s->first[f][1]) break;
    }
    q = s->bs[4] | s->bs[5] << 8;
    ver = s->bs[6];
    b.p = s->bs + 8;
    b.e = s->bs + k * 2016;
    b.v = 0;
    b.n = 0;
    for (mx = 0; mx < (s->w + 15) / 16; mx++)
        for (my = 0; my < (s->h + 15) / 16; my++) {
            float o[6][64];
            int x, y;
            for (i = 0; i < 6; i++)
                if (!block(&b, ver, q, i < 2 ? (int)i : 2, pred, o[i])) return s->px;
            for (y = 0; y < 16 && my * 16 + y < s->h; y++)
                for (x = 0; x < 16 && mx * 16 + x < s->w; x++) {
                    /* smooth the half-size colour planes instead of repeating them */
                    float fx = (x - .5f) / 2, fy = (y - .5f) / 2;
                    int x0, y0, x1, y1;
                    float ax, ay, cr, cb, Y = o[2 + (y >> 3) * 2 + (x >> 3)][(y & 7) * 8 + (x & 7)] + 128;
                    if (fx < 0) fx = 0;
                    if (fy < 0) fy = 0;
                    if (fx > 7) fx = 7;
                    if (fy > 7) fy = 7;
                    x0 = (int)fx;
                    y0 = (int)fy;
                    x1 = x0 < 7 ? x0 + 1 : 7;
                    y1 = y0 < 7 ? y0 + 1 : 7;
                    ax = fx - x0;
                    ay = fy - y0;
#define MIX(c)                                                            \
    ((o[c][y0 * 8 + x0] * (1 - ax) + o[c][y0 * 8 + x1] * ax) * (1 - ay) + \
     (o[c][y1 * 8 + x0] * (1 - ax) + o[c][y1 * 8 + x1] * ax) * ay)
                    cr = MIX(0);
                    cb = MIX(1);
                    s->px[(my * 16 + y) * s->w + mx * 16 + x] = 0xff000000u | clip(Y + 1.402f * cr) << 16 |
                                                                clip(Y - .3437f * cb - .7143f * cr) << 8 |
                                                                clip(Y + 1.772f * cb);
                }
        }
    return s->px;
}

Str *str_open(const char *path) {
    FILE *f = fopen(path, "rb");
    long n;
    Str *s;
    uint32_t i, chunks = 0;
    if (!f) return NULL;
    tables();
    s = calloc(1, sizeof *s);
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    rewind(f);
    s->n = (uint32_t)n / SECT;
    s->cur = -1;
    s->d = malloc((size_t)n);
    s->first = calloc(s->n + 1, sizeof *s->first);
    if (!s->d || !s->first || fread(s->d, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        str_close(s);
        return NULL;
    }
    fclose(f);
    for (i = 0; i < s->n; i++) {
        const uint8_t *p = s->d + i * SECT + 8;
        if (p[0] == 0x60 && p[1] == 1 && !(s->d[i * SECT + 2] & 4) && !p[4] && !p[5] && p[6]) {
            s->first[s->count][0] = i;
            s->first[s->count++][1] = p[6];
            if (p[6] > chunks) chunks = p[6];
            if (!s->w) {
                s->w = p[16] | p[17] << 8;
                s->h = p[18] | p[19] << 8;
            }
        }
    }
    if (!s->count || s->w < 16 || s->w > 640 || s->h < 16 || s->h > 480) {
        str_close(s);
        return NULL;
    }
    s->bs = calloc(chunks + 1, 2016);
    s->px = calloc((size_t)s->w * s->h, 4);
    return s;
}

void str_close(Str *s) {
    if (s) {
        free(s->d);
        free(s->first);
        free(s->bs);
        free(s->px);
        free(s);
    }
}

int str_frames(const Str *s) { return s->count; }

void str_size(const Str *s, int *w, int *h) {
    *w = s->w;
    *h = s->h;
}

int16_t *xa_decode(const char *path, int ch, int *rate, int *chans, uint32_t *frames) {
    static const int K0[4] = {0, 60, 115, 98}, K1[4] = {0, 0, -52, -55};
    FILE *f = fopen(path, "rb");
    uint8_t s[SECT];
    int16_t *o = NULL;
    size_t cap = 0, n = 0;
    int h[2][2] = {{0}}, g, u, i;
    *rate = 0;
    *chans = 0;
    *frames = 0;
    if (!f) return NULL;
    while (fread(s, 1, SECT, f) == SECT) {
        int st;
        if (!(s[2] & 4) || (ch >= 0 && s[1] != ch)) continue; /* sound sector of this channel? */
        st = s[3] & 1;
        if (!*rate) {
            *rate = s[3] & 4 ? 18900 : 37800;
            *chans = st + 1;
        }
        if (st + 1 != *chans || s[3] & 0x30) continue;
        if (n + 18 * 8 * 28 > cap) {
            cap = cap ? cap * 2 : 1 << 20;
            o = realloc(o, cap * sizeof *o);
            if (!o) break;
        }
        for (g = 0; g < 18; g++) {
            const uint8_t *b = s + 8 + g * 128;
            int16_t t[8][28];
            for (u = 0; u < 8; u++) {
                int p = b[4 + u], shift = p & 15, flt = p >> 4 & 3, c = st ? u & 1 : 0;
                for (i = 0; i < 28; i++) {
                    int v = b[16 + i * 4 + (u >> 1)] >> (u & 1 ? 4 : 0) & 15;
                    if (v & 8) v -= 16;
                    v = (shift > 12 ? 0 : v * 4096 >> shift) + ((h[c][0] * K0[flt] + h[c][1] * K1[flt] + 32) >> 6);
                    v = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
                    h[c][1] = h[c][0];
                    h[c][0] = v;
                    t[u][i] = (int16_t)v;
                }
            }
            if (st)
                for (u = 0; u < 8; u += 2)
                    for (i = 0; i < 28; i++) {
                        o[n++] = t[u][i];
                        o[n++] = t[u + 1][i];
                    }
            else
                for (u = 0; u < 8; u++)
                    for (i = 0; i < 28; i++) o[n++] = t[u][i];
        }
    }
    fclose(f);
    *frames = *chans ? (uint32_t)(n / (size_t)*chans) : 0;
    return o;
}
