/* PlayStation: JUDD/COURT/NAME.TIM, the floors whole, the places behind as 16 x 16 tiles put in order by
 * NAME.MET. Saturn: maps of 8 x 8 tiles. Which is which is found by looking: the right place differs by some
 * 4 of 255, any other by 40; floors differ only by what is painted in the middle, 5 against 9 there. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "courts.h"
#define MOST 80

static struct {
    Court c;
    int floor, take;
} all[MOST]; /* take: 0 Saturn, 1 PlayStation where it is as good, 2 PlayStation where Saturn's is better */

static int n;
int courts_there;

static uint32_t L16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }

static uint32_t L32(const uint8_t *p) { return L16(p) | L16(p + 2) << 16; }

static uint32_t B16(const uint8_t *p) { return p[1] | (uint32_t)p[0] << 8; }

static uint32_t B32(const uint8_t *p) { return B16(p) << 16 | B16(p + 2); }

static uint32_t rgb(uint32_t v) {
    uint32_t r = v & 31, g = v >> 5 & 31, b = v >> 10 & 31;
    return 0xff000000u | (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
}

static uint8_t *load(const char *dir, const char *name, long *size) {
    char p[900];
    FILE *f;
    uint8_t *d;
    snprintf(p, sizeof p, "%s/%s", dir, name);
    if (!(f = fopen(p, "rb"))) return NULL;
    fseek(f, 0, SEEK_END);
    *size = ftell(f);
    rewind(f);
    d = *size > 64 ? calloc(1, (size_t)*size + 16) : NULL;
    if (d && fread(d, 1, (size_t)*size, f) != (size_t)*size) {
        free(d);
        d = NULL;
    }
    fclose(f);
    return d;
}

static int now;

static uint32_t *add(int w, int h, int floor) {
    uint32_t *o;
    if (n == MOST || w < 320 || w > 1024 || h < 60 || h > 256 || !(o = calloc((size_t)(w * h), 4))) return NULL;
    all[n].c.w = w;
    all[n].c.h = h;
    all[n].c.rgb = o;
    all[n].take = now;
    all[n++].floor = floor;
    return o;
}

static void playstation(const char *dir, const char *name, int floor) {
    char p[100];
    long nt, nm;
    uint8_t *t, *m = NULL;
    const uint8_t *im;
    uint32_t pal[256], *o, q;
    int i, k, w, h, vx, vy, x, y, cw, ch;
    uint32_t e, map = 0, cel = 0;
    snprintf(p, sizeof p, "data/JUDD/COURT/%s.TIM", name);
    if (!(t = load(dir, p, &nt))) return;
    if (L32(t) != 16 || L32(t + 4) != 9 || (q = 8 + L32(t + 8)) + 12 > (uint32_t)nt || q < 532) {
        free(t);
        return;
    }
    for (i = 0; i < 256; i++) pal[i] = rgb(L16(t + 20 + 2 * i));
    vx = (int)L16(t + q + 4) * 2;
    vy = (int)L16(t + q + 6);
    w = (int)L16(t + q + 8) * 2;
    h = (int)L16(t + q + 10);
    im = t + q + 12;
    if ((long)(q + 12) + (long)w * h > nt) {
        free(t);
        return;
    }
    if (floor) {
        if ((o = add(w, h, 1)))
            for (i = 0; i < w * h; i++) o[i] = pal[im[i]];
        free(t);
        return;
    }
    snprintf(p, sizeof p, "data/JUDD/COURT/%s.MET", name);
    if (!(m = load(dir, p, &nm))) {
        free(t);
        return;
    }
    for (k = (int)L32(m), e = 4; k > 0 && k < 9 && e + 60 < (uint32_t)nm; k--) {
        size_t l = strnlen((char *)m + e, 40);
        uint32_t at = L32(m + e + ((l + 4) & ~3u));
        if (l > 4 && !strcmp((char *)m + e + l - 4, ".BGD")) map = at;
        if (l > 4 && !strcmp((char *)m + e + l - 4, ".CEL")) cel = at;
        e += (uint32_t)((l + 4) & ~3u) + 8;
    }
    if (map && cel && map + 20 < (uint32_t)nm) {
        cw = m[map + 16];
        ch = m[map + 17];
        if (m[map + 18] == 16 && m[map + 19] == 16 && map + 20 + 2 * (uint32_t)(cw * ch) <= (uint32_t)nm &&
            (o = add(cw * 16, ch * 16, 0)))
            for (i = 0; i < cw * ch; i++) {
                uint32_t c = L16(m + map + 20 + 2 * i), a = cel + 20 + 8 * c, page;
                int sx, sy;
                if (c == 0xffff || a + 8 > (uint32_t)nm) {
                    for (y = 0; y < 16; y++)
                        for (x = 0; x < 16; x++) o[(i / cw * 16 + y) * cw * 16 + i % cw * 16 + x] = 0xff000000u;
                    continue;
                }
                page = L16(m + a + 6);
                sx = (int)(page & 15) * 128 + m[a] - vx;
                sy = (int)(page >> 4 & 1) * 256 + m[a + 1] - vy;
                for (y = 0; y < 16; y++)
                    for (x = 0; x < 16; x++) {
                        int X = sx + x, Y = sy + y;
                        o[(i / cw * 16 + y) * cw * 16 + i % cw * 16 + x] =
                            X >= 0 && X < w && Y >= 0 && Y < h ? pal[im[Y * w + X]] : 0xff000000u;
                    }
            }
    }
    if (map && cel && n && all[n - 1].c.rgb &&
        !all[n - 1].floor) { /* some end in black lines above the floor: the ground goes on instead */
        uint32_t *q_ = all[n - 1].c.rgb;
        int W = all[n - 1].c.w, H = all[n - 1].c.h, good = H, dark;
        for (y = H - 1; y > H - 12; y--) {
            for (x = dark = 0; x < W; x++) dark += !(q_[y * W + x] & 0xf0f0f0);
            if (dark * 20 < W * 19) break;
            good = y;
        }
        for (y = good; y < H; y++) memcpy(q_ + y * W, q_ + (2 * good - 1 - y) * W, (size_t)W * 4);
    }
    free(t);
    free(m);
}

static void saturn(const char *dir, const char *name) {
    char p[60];
    long size;
    uint8_t *b;
    uint32_t pal[256], *o;
    int cw, ch, w, h, tiles, i, x, y;
    const uint8_t *map, *t;
    snprintf(p, sizeof p, "data/AAAAAA%s", name);
    if (!(b = load(dir, p, &size))) return;
    cw = (int)B32(b + 8);
    ch = (int)B32(b + 12);
    w = (int)B32(b + 16);
    h = (int)B32(b + 20);
    tiles = (int)B32(b + 24);
    if (B32(b) == 256 && cw == 114 && ch > 0 && ch < 32 && w <= cw * 8 && h <= ch * 8 && tiles > 0 && tiles < 4096 &&
        size == 560 + cw * ch * 2 + tiles * 64) {
        for (i = 0; i < 256; i++) pal[i] = rgb(B16(b + 48 + 2 * i));
        pal[0] = 0; /* nothing: the DOS pixel stays */
        map = b + 560;
        t = map + cw * ch * 2;
        if ((o = add(w, h, h == 120)))
            for (y = 0; y < h; y++)
                for (x = 0; x < w; x++) {
                    int c = (int)(B16(map + 2 * (y / 8 * cw + x / 8)) & 0x3fff) >> 1;
                    o[y * w + x] = c < tiles ? pal[t[c * 64 + (y & 7) * 8 + (x & 7)]] : 0xff000000u;
                }
    }
    free(b);
}

/* The arena is black under the first row of seats, on all three discs, and it looks like a hole between the
 * people standing there. The concrete of the wall above (rows 128 to 145) goes on instead, in the dark. */
#define HOLE     146
#define HOLE_END 173
#define BENCH    170

static void fill_hole(Court *c) {
    static uint8_t hole[1024];
    int x, y;
    if (c->h < HOLE_END || c->w < 900 || c->w > 1024) return;
    for (x = 0; x < c->w; x++)
        hole[x] = (x < 330 || x > c->w - 330) &&
                  !(c->rgb[(HOLE + HOLE_END) / 2 * c->w + x] & 0xf0f0f0); /* not the judges' table in the middle */
    for (x = 0; x < c->w; x++)
        if (hole[x])
            for (y = HOLE; y < HOLE_END; y++) {
                uint32_t *o = &c->rgb[y * c->w + x], s;
                int m = 190 - 80 * (y - HOLE) / (HOLE_END - HOLE);
                if (*o & 0xf0f0f0) continue;
                {
                    int r = (y - HOLE) % 18;
                    if (r > 8) r = 17 - r;
                    s = c->rgb[(HOLE - 5 - r) * c->w + (x < c->w / 2 ? x % 240 : c->w - 1 - (c->w - 1 - x) % 240)];
                }
                *o = 0xff000000u | (s >> 16 & 255) * (uint32_t)m >> 8 << 16 |
                     ((s >> 8 & 255) * (uint32_t)m >> 8) << 8 | (s & 255) * (uint32_t)m >> 8;
            }
    /* The two benches: each of the people brings the piece they sit on, and none sits at the far ends, which
     * only a wide picture shows. */
    for (x = 0; x < c->w; x++)
        for (y = 0; y < 3; y++) {
            static const uint32_t wood[3][4] = {{0xffbeb650u, 0xffb28138u, 0xffbeb650u, 0xff915924u},
                                                {0xff915924u, 0xff65381cu, 0xff915924u, 0xffb28138u},
                                                {0xffb28138u, 0xffb28138u, 0xff915924u, 0xffb28138u}};
            uint32_t grain = ((uint32_t)(x / 2 + y * 31) * 2654435761u) >> 30;
            int k;
            if (hole[x])
                for (k = 0; k < 2; k++) c->rgb[((k ? BENCH : HOLE) + y) * c->w + x] = wood[y][grain];
        }
    c->filled = HOLE;
    c->filled_to = HOLE_END;
}

void courts_init(const char *ps, const char *sat) {
    static const char *const behind[] = {"BBBG",   "COURTBG", "DOCKBG", "MMBG", "SNOWBG",
                                         "TOWNBG", "WATERBG", "WBBG",   "WCBG"};
    static const char *const ground[] = {"BBCRT",    "BGSCRT",  "CINECRT8", "DDCRT", "DOCKCRT", "EFCRT", "FLCRT",
                                         "LBCRT",    "MMCRT",   "PLCRT",    "PPCRT", "SNOWCRT", "SYCRT", "TDCRT",
                                         "TOURNCRT", "TOWNCRT", "WATERCRT", "WBCRT", "WCCOURT", "WCCRT", "YSCRT"};
    int i;
    char name[3];
    /* The moon from Saturn: the PlayStation's is another picture. */
    if (ps[0]) {
        for (i = 0; i < 9; i++) {
            now = i == 3 ? 2 : 1;
            {
                int was = n;
                playstation(ps, behind[i], 0);
                if (i == 1 && n > was) fill_hole(&all[n - 1].c);
            }
        }
        for (i = 0; i < 21; i++) {
            now = strcmp(ground[i], "MMCRT") ? 1 : 2;
            playstation(ps, ground[i], 1);
        }
    }
    now = 0;
    if (sat[0])
        for (i = 'K' * 26 + 'R' - 'A'; i <= 'L' * 26 + 25; i++) {
            name[0] = (char)(i / 26);
            name[1] = (char)('A' + i % 26);
            name[2] = 0;
            {
                int was = n;
                saturn(sat, name);
                if (!strcmp(name, "KS") && n > was) fill_hole(&all[n - 1].c);
            }
        }
    courts_there = n > 0;
    if (n) fprintf(stderr, "[better] %d pictures of courts\n", n);
}

static int find(const uint8_t *px, int w, int h, const uint8_t *pal, int floor, int saturn) {
    int i, best = -1;
    double low = 1e9, all_low = 0, next = 1e9;
    for (i = 0; i < n; i++) {
        const Court *c = &all[i].c;
        double s = 0, mid = 0;
        long k = 0, km = 0;
        int x, y, cw = c->w < w ? c->w : w;
        if (all[i].floor != floor || !all[i].take != saturn || abs(c->w - w) > 4 || abs(c->h - h) > 8) continue;
        for (y = 1; y < h && y < c->h; y += 2)
            for (x = y / 2 % 3; x < cw; x += 3) {
                const uint8_t *a = pal + px[y * w + x] * 3;
                uint32_t v = c->rgb[y * c->w + x];
                int d = abs(a[0] * 255 / 63 - (int)(v >> 16 & 255)) + abs(a[1] * 255 / 63 - (int)(v >> 8 & 255)) +
                        abs(a[2] * 255 / 63 - (int)(v & 255));
                s += d / 3.0;
                k++;
                if (x > 370 && x < 540) {
                    mid += d / 3.0;
                    km++;
                }
            }
        if (!k || !km) continue;
        s /= k;
        mid /= km;
        if (!floor) mid = s;
        if (mid < low)
            next = low;
        else if (mid < next)
            next = mid;
        if (s < 45 && (mid < low - 0.3 || (mid < low + 0.3 && s < all_low))) {
            low = mid;
            all_low = s;
            best = i;
        }
    }
    fprintf(stderr, "[better] court %s, %s: %d of %d, differs by %.1f (%.1f), the next by %.1f\n",
            floor ? "floor" : "surroundings", saturn ? "Saturn" : "PlayStation", best, n, best < 0 ? 0 : low, all_low,
            next);
    return best >= 0 && (low < (floor ? 14 : 22) || (low < 40 && next > low * 1.6)) ? best : -1;
}

const Court *courts_find(const uint8_t *px, int w, int h, const uint8_t *pal, int floor) {
    int p = find(px, w, h, pal, floor, 0), s = p < 0 || all[p].take == 2 ? find(px, w, h, pal, floor, 1) : -1;
    if (s < 0 && p >= 0 && floor && all[p].take) { /* the PlayStation's floors stop short at the far edges, and miss
                                                      the line there: those pixels stay the DOS ones */
        Court *c = &all[p].c;
        int x, y;
        for (y = 0; y < c->h && y < h; y++)
            for (x = 0; x < c->w && x < w; x++) {
                const uint8_t *q = pal + 3 * px[y * w + x];
                uint32_t *o = &c->rgb[y * c->w + x];
                int dos = (q[0] + q[1] + q[2]) * 4,
                    own = (int)(*o >> 16 & 255) + (int)(*o >> 8 & 255) + (int)(*o & 255);
                if ((x < 150 || x > c->w - 170) && ((own < 24 && dos > 40) || (dos > 560 && own < 200))) *o = 0;
            }
    }
    return s >= 0 ? &all[s].c : p >= 0 ? &all[p].c : NULL;
}
