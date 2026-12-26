/* The menus and mini-games draw every picture with 0x1bc1c (unpack picture `frame`, from 1, of video `set`) and 0x231c8 (put it at x, y),
 * once for all of them each time round, starting with 0x2d990. sprites.inc says which Saturn picture is which; here what was
 * drawn is noted, and painted again in the Saturn's colours on the picture shown. The game itself sees nothing of it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "recomp_sj.h"
#include "rt.h"
#include "sprites.h"
struct Twin { uint8_t file, set; uint16_t frame; char sat[3]; uint8_t pal; uint16_t number; int8_t dx, dy; };
#include "sprites.inc"                              /* twin[], sorted by the first three */
#define NTWIN (int)(sizeof twin / sizeof *twin)
#include "board.inc"
#define NBOARD (int)(sizeof board / sizeof *board)
int sprites_there, letters_there, letters_on;
static struct { char name[3]; int npal, npic; const uint8_t *pal; const uint8_t **pic; } group[160]; static int ngroup;
static const char *const files[] = {"fluff", "tune", "hall", "tourn", "main", "shootout"}; static int file_now = -1;
static uint32_t L16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }

static void race_begins(void); static int racing;
void sprites_file(const char *name) {
    int i; const char *b = name, *q; for (q = name; *q; q++) if (*q == '\\' || *q == '/') b = q + 1;
    { static const char race[] = "race.grf"; for (i = 0; i < 9 && (race[i] ? (b[i] | 32) == (race[i] | 32) : !b[i]); i++) ; if (i == 9) race_begins(); }
    for (i = 0; i < 6; i++) { size_t k = strlen(files[i]), j; for (j = 0; j < k && (b[j] | 32) == files[i][j]; j++) ; if (j == k && b[k] == '.' && (b[k + 1] | 32) == 'c') { file_now = i; racing = 0; } }
}
/* pic/SPRITES (tools/saturn.py, tools/psx.py): for each set its name, how many palettes and pictures, the palettes (256 colours of 3), then width, height and pixels */
void sprites_init(const char *dir) {
    char p[800]; FILE *f; long at = 0, size; int i; uint8_t *pack;
    snprintf(p, sizeof p, "%s/pic/SPRITES", dir); if (!dir[0] || !(f = fopen(p, "rb"))) return;
    fseek(f, 0, SEEK_END); size = ftell(f); rewind(f); pack = malloc((size_t)size + 8);
    if (!pack || fread(pack, 1, (size_t)size, f) != (size_t)size) size = 0;
    fclose(f);
    while (at + 6 <= size && ngroup < 160) {
        const uint8_t *b = pack + at; group[ngroup].name[0] = (char)b[0]; group[ngroup].name[1] = (char)b[1]; group[ngroup].npal = b[2]; group[ngroup].npic = (int)L16(b + 4); group[ngroup].pal = b + 6;
        at += 6 + 768L * b[2]; if (at > size || !(group[ngroup].pic = calloc((size_t)group[ngroup].npic + 1, sizeof(uint8_t *)))) break;
        for (i = 0; i < group[ngroup].npic; i++) { long n; if (at + 4 > size) break; n = 4 + (long)L16(pack + at) * L16(pack + at + 2); if (at + n > size) break; group[ngroup].pic[i] = pack + at; at += n; }
        if (i < group[ngroup].npic) break;
        ngroup++;
    }
    sprites_there = ngroup > 0; if (ngroup) fprintf(stderr, "[better] %d sets of small pictures\n", ngroup);
}

/* --- what is drawn */
#define NDRAWN 160
typedef struct { int x, y, w, h, twin, menu, figure, set, frame; uint8_t *px; int room; } Drawn;     /* menu: picture of FLUFF's set 26, or -1 */
static Drawn list[2][NDRAWN]; static int count[2], now_, last_set = -1, last_frame;
/* a number for each: below NTWIN of sprites.inc, from there on of board.inc, which comes first when that disc is there */
static const struct Twin *twin_of(int t) {
    static struct Twin b; if (t < NTWIN) return &twin[t];
    t -= NTWIN; memset(&b, 0, sizeof b); b.sat[0] = 'q'; b.sat[1] = (char)('a' + board[t].which); b.number = board[t].number; b.dx = board[t].dx; b.dy = board[t].dy; return &b;
}
static int find(int file, int set, int frame) {
    static int there = -1; int i; if (there < 0) { there = 0; for (i = 0; i < ngroup; i++) if (group[i].name[0] == 'q' && group[i].name[1] == 'b') there = 1; }
    if (there && !file && (set == 2 || set == 3)) for (i = 0; i < NBOARD; i++) if (board[i].set == set && board[i].frame == frame) return NTWIN + i;
    { int lo = 0, hi = NTWIN - 1; long k = (long)file << 24 | (long)set << 16 | frame;
    while (lo <= hi) { int m = (lo + hi) / 2; long q = (long)twin[m].file << 24 | (long)twin[m].set << 16 | twin[m].frame; if (q == k) return m; if (q < k) lo = m + 1; else hi = m - 1; }
    return -1; }
}
static const uint8_t *picture(const char *name, int number, int p, int *w, int *h, const uint8_t **pal) {
    int g; for (g = 0; g < ngroup; g++) if (group[g].name[0] == name[0] && group[g].name[1] == name[1]) {
        const uint8_t *s; if (number < 0 || number >= group[g].npic || p >= group[g].npal) return NULL;
        s = group[g].pic[number]; *w = (int)L16(s); *h = (int)L16(s + 2); *pal = group[g].pal + 768 * p; return s + 4;
    }
    return NULL;
}
const uint8_t *sprites_picture(const char *name, int number, int *w, int *h, const uint8_t **pal) { return picture(name, number, 0, w, h, pal); }
const uint8_t *sprites_twin(int file, int set, int frame, int *w, int *h, int *dx, int *dy, const uint8_t **pal) {
    int t = find(file, set, frame); if (t < 0) return NULL;
    *dx = twin_of(t)->dx; *dy = twin_of(t)->dy; return picture(twin_of(t)->sat, twin_of(t)->number, twin_of(t)->pal, w, h, pal);
}
static void locker_begin(void);
void F_0002d990(void) { if (RD32(R(4)) == G(0x73e14u)) locker_begin(); now_ ^= 1; count[now_] = 0; F_0002d990_orig(); }
void F_0001bc1c(void) { last_set = (int)(R(2) & 0xffff); last_frame = (int)(R(0) & 0xffff) - 1; F_0001bc1c_orig(); }
void F_000231c8(void) {
    uint32_t e = R(0), px; Drawn *d; int w, h, y; size_t n;
    if (file_now >= 0 && last_set >= 0 && count[now_] < NDRAWN && e > 0x1000 && e < MEM_SIZE - 16) {
        w = (int)RD16(e); h = (int)RD16(e + 2); px = RD32(e + 8); n = (size_t)w * (size_t)h;
        if (w > 0 && h > 0 && w <= 320 && h <= 200 && px > 0x1000 && px < MEM_SIZE - 64000) {
            d = &list[now_][count[now_]]; if (d->room < (int)n) { free(d->px); d->px = malloc(n); d->room = d->px ? (int)n : 0; }
            if (d->px) { d->x = (int32_t)R(2); d->y = (int32_t)R(3); d->w = w; d->h = h; d->twin = find(file_now, last_set, last_frame); d->menu = !file_now && last_set == 26 ? last_frame : -1; d->set = file_now ? -1 : last_set; d->frame = last_frame; d->figure = !file_now && last_set >= 5 && last_set <= 21; for (y = 0; y < h; y++) memcpy(d->px + y * w, M + px + (uint32_t)y * 320, (size_t)w); count[now_]++; }
        }
    }
    F_000231c8_orig();
}

int sprites_seen_at(int l, int i, SpriteSeen *s) { const Drawn *d; if (i >= count[l]) return 0; d = &list[l][i]; s->x = d->x; s->y = d->y; s->w = d->w; s->h = d->h; s->set = d->set; s->frame = d->frame; s->px = d->px; return 1; }

/* --- painting */
static long bright(uint32_t c) { return (long)(c >> 16 & 255) * 3 + (long)(c >> 8 & 255) * 4 + (long)(c & 255) * 2; }
static int agrees(int l, const uint8_t *v) {        /* is this what the screen shows? of 1000 */
    int i, n = 0, all = 0, x, y; for (i = 0; i < count[l]; i++) { const Drawn *d = &list[l][i]; if (d->twin < 0) continue; for (y = 1; y < d->h; y += 3) for (x = y % 5; x < d->w; x += 5) { int X = d->x + x, Y = d->y + y; uint8_t c = d->px[y * d->w + x]; if (!c || X < 0 || X >= 320 || Y < 0 || Y >= 200) continue; all++; n += v[Y * 320 + X] == c; } }
    return all ? n * 1000 / all : 0;
}
static int figures(int l) { int i, n = 0; for (i = 0; i < count[l]; i++) n += list[l][i].figure; return n; }
int sprites_seen(const uint8_t *v) { return ((sprites_there || figures(now_)) && agrees(now_, v) >= 300) || ((sprites_there || figures(now_ ^ 1)) && agrees(now_ ^ 1, v) >= 300); }

/* The players on the player selection are the DOS version's, which have no shadow there. The Saturn's have it in the picture: what is
 * dark there, low, and further out than the outline around the DOS figure. Without that disc, the figure itself laid flat. */
int shadows_solid;
#define SW 420
#define SH 260
static void add_shadow(uint8_t *shade, const Drawn *d, const uint8_t *s, int sw, int sh, const uint8_t *pal, int dx, int dy) {
    static uint8_t dark[SH][SW], is[SH][SW], was[SH][SW]; int x, y, i, top = d->h, low = -1, ox, oy, w, h;
#define PC(X, Y) ((X) >= 0 && (X) < d->w && (Y) >= 0 && (Y) < d->h && d->px[(Y) * d->w + (X)])
    for (y = 0; y < d->h; y++) for (x = 0; x < d->w; x++) if (d->px[y * d->w + x]) { if (y < top) top = y; low = y; }
    if (low < 0 || (d->set == 5 && d->frame < 20)) return;                          /* Bugs in his hole has none */
    if (!s) {
    flat:
        for (y = top; y <= low; y++) for (x = 0; x < d->w; x++) if (PC(x, y)) { int X = d->x + x + (low - y) / 5, Y = d->y + low + 2 - (low - y) / 9; if (X >= 0 && X < 320 && Y >= 0 && Y < 200 && !PC(X - d->x, Y - d->y)) shade[Y * 320 + X] = 1; }
        return;
    }
    ox = (dx < 0 ? dx : 0) - 2; oy = (dy < 0 ? dy : 0) - 2; w = (dx + sw > d->w ? dx + sw : d->w) + 2 - ox; h = (dy + sh > d->h ? dy + sh : d->h) + 2 - oy; if (w > SW || h > SH) return;
    top += (low - top + 1) * 3 / 5;                 /* no shadow higher than this */
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
        int X = x + ox, Y = y + oy, u = X - dx, t = Y - dy, a, b, near_it = 0; uint8_t q = 0; dark[y][x] = is[y][x] = 0; if (Y < top || PC(X, Y) || u < 0 || u >= sw || t < 0 || t >= sh || !(q = s[t * sw + u])) continue;
        { const uint8_t *k = pal + 3 * q; if (!((k[0] < 40 && k[1] < 40 && k[2] < 40) || (k[0] > 235 && k[1] > 235 && k[2] > 235))) continue; }      /* some of Elmer's are white by mistake */
        dark[y][x] = 1; for (b = -1; b <= 1; b++) for (a = -1; a <= 1; a++) near_it |= PC(X + a, Y + b); is[y][x] = !near_it;
    }
#define EACH for (y = 1; y < h - 1; y++) for (x = 1; x < w - 1; x++)
    memcpy(was, is, sizeof was); EACH if (is[y][x] && was[y][x - 1] + was[y][x + 1] + was[y - 1][x] + was[y + 1][x] < 2) is[y][x] = 0;     /* specks */
    {   /* only what lies on the ground: not the outline of a hand that is elsewhere in the consoles' picture */
        static int stack[SH * SW]; int lowest, size, n, m, q, all = h, best = 0; memcpy(was, is, sizeof was); memset(is, 0, sizeof is);
        for (m = 0; m < 2; m++) { static uint8_t left[SH][SW]; memcpy(left, was, sizeof left);        /* first the largest patch, then those of a quarter of it or more */
            EACH if (left[y][x]) {
                static int part[SH * SW]; int np = 0; n = 0; lowest = 0; stack[n++] = y * SW + x; left[y][x] = 0;
                while (n) { int u, t, a, b; q = stack[--n]; part[np++] = q; u = q % SW; t = q / SW; if (t > lowest) lowest = t; for (b = -1; b <= 1; b++) for (a = -1; a <= 1; a++) if (t + b > 0 && t + b < h - 1 && u + a > 0 && u + a < w - 1 && left[t + b][u + a]) { left[t + b][u + a] = 0; stack[n++] = (t + b) * SW + u + a; } }
                size = np; if (lowest + oy < low - 5) continue;
                if (!m) { if (size > best) best = size; } else if (size * 4 >= best) for (n = 0; n < np; n++) { is[part[n] / SW][part[n] % SW] = 1; if (part[n] / SW < all) all = part[n] / SW; }
            } }
        if (best < 12) goto flat;                   /* no shadow in that one */
        for (y = 0; y < all && y < h; y++) memset(dark[y], 0, SW);
        if (all + oy > top) top = all + oy;
    }
    for (i = 0; i < 3; i++) { memcpy(was, is, sizeof was); EACH if (dark[y][x] && (was[y][x - 1] | was[y][x + 1] | was[y - 1][x] | was[y + 1][x])) is[y][x] = 1; }   /* up to the figure */
    /* where their legs stand differently the floor shone through: small gaps are closed, and what is closed in on three sides */
    for (i = 0; i < 4; i++) { memcpy(was, is, sizeof was); EACH if (!was[y][x] && !PC(x + ox, y + oy) && y + oy >= top) {
        int a, dark_ = was[y][x - 1] + was[y][x + 1] + was[y - 1][x] + was[y + 1][x], all = 0; static const int8_t at[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
        for (a = 0; a < 4; a++) all += was[y + at[a][1]][x + at[a][0]] || PC(x + ox + at[a][0], y + oy + at[a][1]); if (dark_ && all >= 3) is[y][x] = 1; } }
    EACH { int X = d->x + x + ox, Y = d->y + y + oy; if (is[y][x] && X >= 0 && X < 320 && Y >= 0 && Y < 200) shade[Y * 320 + X] = 1; }
}
void sprites_paint(uint32_t *out, int w, int per_line, const uint8_t *v, const uint32_t *now_pal) {
    static uint32_t rgb[64000]; static uint8_t want[64000], kind[64000], owner[64000], shade[64000]; static uint8_t keep[NDRAWN]; static int light[NDRAWN];
    int l = now_, a, i, x, y;
    a = agrees(l, v); x = agrees(l ^ 1, v); if (x > a) { l ^= 1; a = x; }
    if (a < 300) return;
    memset(shade, 0, sizeof shade); memset(kind, 0, sizeof kind);                   /* 0 nothing, 1 the DOS picture's pixel, 2 the Saturn's over it, 3 the Saturn's beside it */
    for (i = 0; i < count[l]; i++) {
        const Drawn *d = &list[l][i]; const uint8_t *s = NULL, *pal = NULL; int g, sw = 0, sh = 0, dx = 0, dy = 0; long dos = 0, sat = 0, seen = 0, same = 0;
        if (d->twin >= 0) for (g = 0; g < ngroup; g++) if (!strncmp(group[g].name, twin_of(d->twin)->sat, 2) && twin_of(d->twin)->number < group[g].npic && twin_of(d->twin)->pal < group[g].npal) {
            s = group[g].pic[twin_of(d->twin)->number]; sw = (int)L16(s); sh = (int)L16(s + 2); s += 4; pal = group[g].pal + 768 * twin_of(d->twin)->pal; dx = twin_of(d->twin)->dx; dy = twin_of(d->twin)->dy; }
        if (d->figure) {
            for (y = 0; y < d->h; y++) for (x = 0; x < d->w; x++) { int X = d->x + x, Y = d->y + y; uint8_t c = d->px[y * d->w + x]; if (c && X >= 0 && X < 320 && Y >= 0 && Y < 200) { seen++; same += v[Y * 320 + X] == c; } }
            keep[i] = 0; if (same * 10 > seen * 6) add_shadow(shade, d, s, sw, sh, pal, dx, dy);
            s = NULL;
        }
        for (y = 0; y < d->h; y++) for (x = 0; x < d->w; x++) {
            int X = d->x + x, Y = d->y + y, at = Y * 320 + X, u = x - dx, t = y - dy; uint8_t c = d->px[y * d->w + x], q; const uint8_t *k; if (!c || X < 0 || X >= 320 || Y < 0 || Y >= 200) continue;
            want[at] = c; kind[at] = 1; shade[at] = 0; owner[at] = (uint8_t)i; seen++; same += v[at] == c;
            if (!s || u < 0 || u >= sw || t < 0 || t >= sh || !(q = s[t * sw + u])) continue;
            k = pal + 3 * q; rgb[at] = (uint32_t)k[0] << 16 | (uint32_t)k[1] << 8 | k[2]; kind[at] = 2; dos += bright(now_pal[c]); sat += bright(rgb[at]);
        }
        keep[i] = s && same * 10 > seen * 6; light[i] = sat > 0 ? (int)((int64_t)dos * 256 / sat) : 256; if (light[i] > 200) light[i] = 256;       /* a fade, or only other colours */
        if (keep[i]) for (y = 0; y < sh; y++) for (x = 0; x < sw; x++) {
            int X = d->x + dx + x, Y = d->y + dy + y, at = Y * 320 + X, u = x + dx, t = y + dy; const uint8_t *k; if (!s[y * sw + x] || X < 0 || X >= 320 || Y < 0 || Y >= 200) continue;
            if (u >= 0 && u < d->w && t >= 0 && t < d->h && d->px[t * d->w + u]) continue;
            k = pal + 3 * s[y * sw + x]; rgb[at] = (uint32_t)k[0] << 16 | (uint32_t)k[1] << 8 | k[2]; kind[at] = 3; owner[at] = (uint8_t)i;
        }
    }
    for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) {
        int at = y * 320 + x, r, m; uint32_t c; if (kind[at] < 2 || !keep[owner[at]] || (kind[at] == 2 && v[at] != want[at])) continue;
        m = light[owner[at]]; c = 0xff000000u | (rgb[at] >> 16 & 255) * (uint32_t)m >> 8 << 16 | ((rgb[at] >> 8 & 255) * (uint32_t)m >> 8) << 8 | (rgb[at] & 255) * (uint32_t)m >> 8;
        for (r = 0; r < per_line; r++) out[(y * per_line + r) * w + x] = c;
    }
    for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) if (shade[y * 320 + x]) for (a = 0; a < per_line; a++) {
        uint32_t *o = out + (y * per_line + a) * w + x; *o = shadows_solid ? 0xff0a0a0au : 0xff000000u | (*o >> 16 & 255) * SHADOW_LEFT / 100 << 16 | (*o >> 8 & 255) * SHADOW_LEFT / 100 << 8 | (*o & 255) * SHADOW_LEFT / 100;
    }
}

/* --- Daffy's trophy room: trophy.grf is a row of 20 videos; 0x2a1f0 goes to a picture of one, 0x7482c draws it, larger or
 * smaller (256 = as it is), mirrored if bit 0 of its flags is set; 0x6ad40 puts the finished picture on the screen. In
 * sprites.inc they are file 7. All are remembered, also those that stay the DOS version's: they can be in front of the others. */
typedef struct { int x, y, w, h, flip, scale, twin, room; uint8_t *px; } Piece;
static Piece piece[2][64]; static int npiece[2], pnow, piece_set = -1, piece_frame;
static void piece_chosen(void) {
    uint32_t v = RD32(R(4) + 8); int k; piece_set = -1;
    if (v) for (k = 0; k < 20; k++) if (v == RD32(G(0x1571ccu) + 4u * (uint32_t)k)) { piece_set = k; piece_frame = (int)RD32(R(4) + 4) - 1; return; }
}
void F_0007482c(void) {
    int w = (int16_t)RD16(R(4) + 4), h = (int16_t)RD16(R(4) + 8), flags = (int)RD16(R(4) + 12), n = w * h; uint32_t px = R(2);
    if (sprites_there && piece_set >= 0 && npiece[pnow] < 64 && !(flags & 2) && w > 0 && h > 0 && w <= 320 && h <= 200 && px > 0x1000 && px < MEM_SIZE - 64000) {
        Piece *p = &piece[pnow][npiece[pnow]]; if (p->room < n) { free(p->px); p->px = malloc((size_t)n); p->room = p->px ? n : 0; }
        if (p->px) { p->x = (int16_t)R(3); p->y = (int16_t)R(1); p->w = w; p->h = h; p->flip = flags & 1; p->scale = (int16_t)RD16(R(4) + 16); p->twin = find(7, piece_set, piece_frame); memcpy(p->px, M + px, (size_t)n); npiece[pnow]++; }
    }
    F_0007482c_orig();
}
void F_0006ad40(void) { pnow ^= 1; npiece[pnow] = 0; F_0006ad40_orig(); }
void pieces_paint(uint32_t *out, int W, int per_line, const uint8_t *v, const uint32_t *now_pal) {
    static uint8_t top[64000], value[64000]; static uint16_t where[64000]; const Piece *list_ = piece[pnow ^ 1]; int n = npiece[pnow ^ 1], i, j, k, u, at, r; long dos[64] = {0}, own[64] = {0}; int light[64]; const uint8_t *s[64], *pal[64];
    if (!sprites_there || !n) return;
    memset(top, 0, sizeof top);
    for (k = 0; k < n; k++) {
        const Piece *p = &list_[k]; int S = p->scale, g; s[k] = NULL; if (S < 20 || S > 1024) continue;
        if (p->twin >= 0) for (g = 0; g < ngroup; g++) if (!strcmp(group[g].name, twin_of(p->twin)->sat)) { if (twin_of(p->twin)->number < group[g].npic) { s[k] = group[g].pic[twin_of(p->twin)->number]; pal[k] = group[g].pal; } break; }
        for (j = 0; j < p->h * S / 256; j++) for (i = 0; i < p->w * S / 256; i++) {
            int X = p->flip ? p->x - i : p->x + i, Y = p->y + j, q = j * 256 / S * p->w + i * 256 / S;
            if (X >= 0 && X < 320 && Y >= 0 && Y < 200 && p->px[q]) { at = Y * 320 + X; top[at] = (uint8_t)(k + 1); value[at] = p->px[q]; where[at] = (uint16_t)q; }
        }
    }
#define TWIN_PIXEL(at) (k = top[at] - 1, k >= 0 && s[k] && v[at] == value[at] && (i = where[at] % list_[k].w - twin_of(list_[k].twin)->dx, j = where[at] / list_[k].w - twin_of(list_[k].twin)->dy, i >= 0 && j >= 0 && i < (int)L16(s[k]) && j < (int)L16(s[k] + 2)) && (u = s[k][4 + j * (int)L16(s[k]) + i]) != 0)
    for (at = 0; at < 64000; at++) if (TWIN_PIXEL(at)) { const uint8_t *c = pal[k] + 3 * u; dos[k] += bright(now_pal[v[at]]); own[k] += bright((uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2]); }
    for (k = 0; k < n; k++) { light[k] = own[k] > 0 ? (int)((int64_t)dos[k] * 256 / own[k]) : 256; if (light[k] > 180) light[k] = 256; }        /* fading in or out */
    for (at = 0; at < 64000; at++) if (TWIN_PIXEL(at)) { const uint8_t *c = pal[k] + 3 * u; for (r = 0; r < per_line; r++) out[(at / 320 * per_line + r) * W + at % 320] = 0xff000000u | (uint32_t)(c[0] * light[k] >> 8) << 16 | (uint32_t)(c[1] * light[k] >> 8) << 8 | (uint32_t)(c[2] * light[k] >> 8); }
}

/* --- the locker room: locker.grf is a row of 36 videos, drawn by 0x6afa4 in the same way; with bit 1 of the flags, flat on the floor, as a shadow.
 * In sprites.inc they are file 6. Each picture begins at 0x73e0f, with the bare room in the game's buffer. What each pixel of it is, is kept here. */
enum {AS_IT_IS, ROOM, OWN};
typedef struct { uint8_t is[64000], kind[64000], dark[64000]; uint32_t rgb[64000]; int left, up, any; } Locker;
static Locker locker[2]; static int lnow, locker_set = -1, locker_frame;
static void locker_begin(void) { Locker *l; lnow ^= 1; l = &locker[lnow]; memset(l->kind, 0, sizeof l->kind); memset(l->dark, 0, sizeof l->dark); l->any = 0; l->left = (int16_t)RD16(G(0x156714u)); l->up = (int16_t)RD16(G(0x156716u)); }
void F_0002a1f0(void) {
    uint32_t v = RD32(R(4) + 8); int k; piece_chosen(); locker_set = -1;
    if (v) for (k = 0; k < 36; k++) if (v == RD32(G(0x15671cu) + 4u * (uint32_t)k)) { locker_set = k; locker_frame = (int)RD32(R(4) + 4) - 1; break; }
    F_0002a1f0_orig();
}
void F_0006afa4(void) {
    static uint8_t before[64000]; Locker *l = &locker[lnow]; uint32_t to = R(0) & MEM_MASK, px = R(2); int x = (int16_t)R(3), y = (int16_t)R(1), w = (int16_t)RD16(R(4) + 4), h = (int16_t)RD16(R(4) + 8), flags = (int)RD16(R(4) + 12), S = (int16_t)RD16(R(4) + 16), i, j, at, sw, sh, dx, dy; const uint8_t *s, *pal;
    if (!sprites_there || locker_set < 0 || w <= 0 || h <= 0 || w > 320 || h > 200 || S < 16 || S > 1024 || px < 0x1000 || px > MEM_SIZE - 64000) { F_0006afa4_orig(); return; }
    if (flags & 2) { memcpy(before, M + to, 64000); F_0006afa4_orig(); for (at = 0; at < 64000; at++) if (M[to + (uint32_t)at] != before[at]) { l->is[at] = M[to + (uint32_t)at]; l->dark[at] = 1; } return; }
    s = sprites_twin(6, locker_set, locker_frame, &sw, &sh, &dx, &dy, &pal);
#define EACH_PIXEL(W, H, OX, OY) for (j = 0; j < (H) * S / 256; j++) for (i = 0; i < (W) * S / 256; i++) { int X = flags & 1 ? x - (OX) * S / 256 - i : x + (OX) * S / 256 + i, Y = y + (OY) * S / 256 + j; if (X < 0 || X >= 320 || Y < 0 || Y >= 200) continue; at = Y * 320 + X;
    EACH_PIXEL(w, h, 0, 0) if (M[px + (uint32_t)(j * 256 / S * w + i * 256 / S)]) { l->kind[at] = s ? ROOM : AS_IT_IS; l->dark[at] = 0; if (s) l->any = 1; } }
    F_0006afa4_orig();
    if (s) EACH_PIXEL(sw, sh, dx, dy) int c = s[j * 256 / S * sw + i * 256 / S]; if (c) { l->kind[at] = OWN; l->dark[at] = 0; l->rgb[at] = (uint32_t)pal[3 * c] << 16 | (uint32_t)pal[3 * c + 1] << 8 | pal[3 * c + 2]; } }
    for (j = y - 12 < 0 ? 0 : y - 12; j < 200 && j < y + h * S / 256 + 24; j++) memcpy(l->is + j * 320, M + to + (uint32_t)(j * 320), 320);
}
static int locker_fits(const Locker *l, const uint8_t *v) { int at, n = 0, same = 0; if (!l->any) return 0; for (at = 0; at < 64000; at += 3) if (l->kind[at]) { n++; same += v[at] == l->is[at]; } return n ? same * 1000 / n : 0; }
int locker_seen(const uint8_t *v) { return sprites_there && (locker_fits(&locker[0], v) > 600 || locker_fits(&locker[1], v) > 600); }
void locker_paint(uint32_t *out, int W, int per_line, const uint8_t *v, const uint32_t *now_pal, uint32_t (*room)(int x, int y)) {
    const Locker *l = &locker[locker_fits(&locker[lnow], v) >= locker_fits(&locker[lnow ^ 1], v) ? lnow : lnow ^ 1]; int at, r, light; long dos = 0, own = 0;
    for (at = 0; at < 64000; at++) if (l->kind[at] == OWN && !l->dark[at] && v[at] == l->is[at]) { dos += bright(now_pal[v[at]]); own += bright(l->rgb[at]); }
    light = own > 0 ? (int)((int64_t)dos * 256 / own) : 256; if (light > 160) light = 256;           /* fading in or out */
    for (at = 0; at < 64000; at++) if (l->kind[at] && v[at] == l->is[at]) {
        uint32_t c = l->kind[at] == OWN ? l->rgb[at] : room(l->left + at % 320, l->up + at / 320); int m = l->dark[at] ? light / 2 : light; if (l->kind[at] == ROOM && !c) continue;
        c = 0xff000000u | (c >> 16 & 255) * (uint32_t)m >> 8 << 16 | ((c >> 8 & 255) * (uint32_t)m >> 8) << 8 | (c & 255) * (uint32_t)m >> 8;
        for (r = 0; r < per_line; r++) out[(at / 320 * per_line + r) * W + at % 320] = c;
    }
}

/* --- Space Race. The rocket is set 4 of race.grf as the game numbers them there, the car set 1, each in 128 directions. The PlayStation has seven
 * more ships in the same directions. The two last drawn are kept, with what was behind them. */
int race_ship[2]; static int ship_now[2];
typedef struct { int x, y, w, h, frame, set; uint8_t px[96 * 96], behind[160 * 160]; } Ship;       /* behind: from 32 further left and up */
static Ship ship[2][3]; static int ship_at[2];
static void race_begins(void) { int i; uint32_t r = (uint32_t)(clock_now() / 7919); racing = 1; for (i = 0; i < 2; i++) { ship_now[i] = race_ship[i] == 8 ? 1 + (int)((r >> i * 5) % 7) : race_ship[i]; memset(ship[i], 0, sizeof ship[i]); } if (race_ship[0] == 8 && race_ship[1] == 8 && ship_now[0] == ship_now[1]) ship_now[1] = ship_now[1] % 7 + 1; }
void ship_drawn(uint32_t e, int x, int y) {
    int set, k, i, j; Ship *s; uint32_t px, row, from; if (!racing || !sprites_there) return;
    set = (int)RD32(e - 8); k = set == 4 ? 0 : set == 1 ? 1 : -1; if (k < 0 || !ship_now[k]) return;
    s = &ship[k][ship_at[k] = (ship_at[k] + 1) % 3]; s->w = (int)RD16(e); s->h = (int)RD16(e + 2); s->x = x; s->y = y; s->set = ship_now[k]; s->frame = (int)RD32(e - 12) - 1; if (s->frame < 0) s->frame = 0;
    px = RD32(e + 8); row = RD32(G(0xb5838u)); from = RD32(G(0x138704u)); if (s->w > 96 || s->h > 96 || px < 0x1000 || row > 640) { s->w = 0; return; }
    for (j = 0; j < s->h; j++) for (i = 0; i < s->w; i++) s->px[j * 96 + i] = M[(px + (uint32_t)j * row + (uint32_t)i) & MEM_MASK];
    for (j = 0; j < 160; j++) for (i = 0; i < 160; i++) { int X = x - 32 + i, Y = y - 32 + j; if (X >= 0 && X < 320 && Y >= 0 && Y < 200) s->behind[j * 160 + i] = M[(from + (uint32_t)(Y * 320 + X)) & MEM_MASK]; }
}
#define HERE(X, Y) ((X) >= 0 && (X) < 320 && (Y) >= 0 && (Y) < 200)
static const Ship *ship_shown(int k, const uint8_t *v) {
    int n, i, j, best = -1, most = 0; if (!racing) return NULL;
    for (n = 0; n < 3; n++) { const Ship *s = &ship[k][n]; int all = 0, same = 0; if (s->w) for (j = 0; j < s->h; j++) for (i = 0; i < s->w; i++) if (s->px[j * 96 + i] && HERE(s->x + i, s->y + j)) { all++; same += v[(s->y + j) * 320 + s->x + i] == s->px[j * 96 + i]; }
        if (all > 12 && same * 1000 / all > most) { most = same * 1000 / all; best = n; } }
    return most > 350 ? &ship[k][best] : NULL;
}
int ships_seen(const uint8_t *v) { return sprites_there && (ship_shown(0, v) || ship_shown(1, v)); }
void ships_paint(uint32_t *out, int W, int per_line, const uint8_t *v, const uint32_t *now_pal) {
    int k, i, j, r; for (k = 0; k < 2; k++) {
        const Ship *s = ship_shown(k, v); const uint8_t *t, *pal; char name[3] = "h3"; int w, h, x0 = 999, x1 = -1, y0 = 999, y1 = -1, a0 = 999, a1 = -1, b0 = 999, b1 = -1, dx, dy; if (!s) continue;
        name[1] = (char)('2' + s->set); if (!(t = sprites_picture(name, s->frame, &w, &h, &pal))) continue;
        for (j = 0; j < s->h; j++) for (i = 0; i < s->w; i++) if (s->px[j * 96 + i]) { if (i < x0) x0 = i; if (i > x1) x1 = i; if (j < y0) y0 = j; if (j > y1) y1 = j; }
        for (j = 0; j < h; j++) for (i = 0; i < w; i++) if (t[j * w + i]) { if (i < a0) a0 = i; if (i > a1) a1 = i; if (j < b0) b0 = j; if (j > b1) b1 = j; }
        if (x1 < 0 || a1 < 0) continue;
        dx = (x0 + x1 - a0 - a1) / 2; dy = (y0 + y1 - b0 - b1) / 2;      /* one's middle on the other's */
        for (j = -32; j < 128; j++) for (i = -32; i < 128; i++) {
            int X = s->x + i, Y = s->y + j, its = i >= 0 && i < s->w && j >= 0 && j < s->h ? s->px[j * 96 + i] : 0, u = i - dx, q = j - dy, c = u >= 0 && u < w && q >= 0 && q < h ? t[q * w + u] : 0, b; uint32_t p; if (!HERE(X, Y) || (!its && !c)) continue;
            b = s->behind[(j + 32) * 160 + i + 32]; if (v[Y * 320 + X] != (its ? its : b)) continue;       /* something is in front of it */
            p = c ? 0xff000000u | (uint32_t)pal[3 * c] << 16 | (uint32_t)pal[3 * c + 1] << 8 | pal[3 * c + 2] : now_pal[b];
            for (r = 0; r < per_line; r++) out[(Y * per_line + r) * W + X] = p;
        }
    }
}

/* --- the PlayStation's lettering in the menus. letters.inc: which word is where. The DOS one is taken out by filling in from both
 * sides, then the word is written with the PlayStation's letters, no wider than the DOS one was. */
#include "letters.inc"
#define NWORD (int)(sizeof word / sizeof *word)
static struct { int w, h; const uint8_t *px; } glyph[6 + 2 * 96];
void letters_init(const char *dir) {
    char p[800]; FILE *f; long n, at = 0; uint8_t *b; int i;
    snprintf(p, sizeof p, "%s/pic/LETTERS", dir); if (!dir[0] || !(f = fopen(p, "rb"))) return;
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); b = malloc((size_t)n + 8); if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) n = 0;
    fclose(f);
    for (i = 0; i < 6 + 2 * 96; i++) { if (at + 4 > n) return; glyph[i].w = (int)L16(b + at); glyph[i].h = (int)L16(b + at + 2); glyph[i].px = b + at + 4; at += 4 + 4L * glyph[i].w * glyph[i].h; if (at > n) return; }
    letters_there = 1;
}
static int yellow(uint32_t c, int less) { int r = (int)(c >> 16 & 255), g = (int)(c >> 8 & 255), b = (int)(c & 255); return r > b + less && r * 10 >= g * 9; }
static int in_list(int l, const uint8_t *v) {       /* how many pixels of its words does the screen show? */
    int i, k, n = 0, x, y; for (i = 0; i < count[l]; i++) { const Drawn *d = &list[l][i]; if (d->menu >= 0) for (k = 0; k < NWORD; k++) if (word[k].frame == d->menu)
        for (y = word[k].y; y < word[k].y + word[k].h && y < d->h; y++) for (x = word[k].x; x < word[k].x + word[k].w && x < d->w; x++) { int X = d->x + x, Y = d->y + y; uint8_t c = d->px[y * d->w + x]; n += c && X >= 0 && X < 320 && Y >= 0 && Y < 200 && v[Y * 320 + X] == c; } }
    return n;
}
static int letters_list(const uint8_t *v) { int a, b; if (!letters_there || !letters_on) return -1; a = in_list(now_, v); b = in_list(now_ ^ 1, v); return a < 40 && b < 40 ? -1 : a >= b ? now_ : now_ ^ 1; }
int letters_seen(const uint8_t *v) { return letters_list(v) >= 0; }
static int compose(int k, uint8_t *o, int *w, int *h) {     /* the word as one picture, 256 wide */
    const char *t = word[k].text; int x = 0, i, j, H = 0, look = word[k].look, first = look == 0 ? 6 : 6 + 96; const char *q;
    if (*t == '#') { i = t[1] - '0'; *w = glyph[i].w; *h = glyph[i].h; for (j = 0; j < *h; j++) { memcpy(o + j * 1024, glyph[i].px + 4 * j * *w, 4 * (size_t)*w); if (look == 3) for (x = 0; x < 4 * *w; x++) if (x % 4 < 3) { int c = o[j * 1024 + x] * 3 / 2; o[j * 1024 + x] = (uint8_t)(c > 255 ? 255 : c); } }   /* lighter: our buttons are darker than the PlayStation's */
        return *w > 0; }
    for (q = t; *q; q++) if (glyph[first + *q - 32].h > H) H = glyph[first + *q - 32].h;
    if (H > 24) return 0;
    memset(o, 0, 1024 * 24);
    for (q = t; *q; q++) { int g = first + *q - 32, W = glyph[g].w, up = H - glyph[g].h; if (*q == ' ' || !W) { x += 5; continue; } if (x + W > 256) return 0; for (j = 0; j < glyph[g].h; j++) memcpy(o + (j + up) * 1024 + 4 * x, glyph[g].px + 4 * j * W, 4 * (size_t)W); x += W; if (*q == 'P') x -= 5; }   /* P is stored with a gap */
    if (look == 3) for (j = 0; j < H; j++) for (i = 0; i < x; i++) { uint8_t *c = o + j * 1024 + 4 * i; c[0] = (uint8_t)(c[0] * 160 / 255); c[1] = (uint8_t)(c[1] * 30 / 255); c[2] = 0; }
    *w = x; *h = H; return x > 0;
}
void letters_paint(uint32_t *out, int W, int per_line, const uint8_t *v, const uint32_t *now_pal) {
    static uint8_t owner[64000], gone[64000], art[1024 * 64]; int l = letters_list(v), i, k, x, y, r, pass;
    if (l < 0) return;
    memset(owner, 255, sizeof owner);
    for (i = 0; i < count[l]; i++) { const Drawn *d = &list[l][i]; for (y = 0; y < d->h; y++) for (x = 0; x < d->w; x++) { int X = d->x + x, Y = d->y + y; if (d->px[y * d->w + x] && X >= 0 && X < 320 && Y >= 0 && Y < 200) owner[Y * 320 + X] = (uint8_t)i; } }
    for (pass = 0; pass < 2; pass++) for (i = 0; i < count[l]; i++) for (k = 0; k < NWORD; k++) if (word[k].frame == list[l][i].menu) {     /* all taken out, then all written */
        const Drawn *d = &list[l][i]; long sum = 0; int n = 0, same = 0, light, w, h, x0, y0, dw, dh, bx = d->x + word[k].x, by = d->y + word[k].y;
        for (y = by; y < by + word[k].h; y++) for (x = bx; x < bx + word[k].w; x++) {
            int u = x - d->x, t = y - d->y; uint8_t c; if (x < 0 || x >= 320 || y < 0 || y >= 200 || u >= d->w || t >= d->h || !(c = d->px[t * d->w + u]) || !yellow(now_pal[c], 0)) continue;
            n++; if (owner[y * 320 + x] == i && v[y * 320 + x] == c) { same++; sum += bright(now_pal[c]) / 9; }
        }
        if (!n || same * 10 < n * 6 || !compose(k, art, &w, &h)) continue;
        light = (int)((int64_t)sum * 256 / same / word[k].light); if (light > 200) light = 256;
        if (!pass) {
        memset(gone, 0, sizeof gone);
        for (y = by - 1; y <= by + word[k].h + 3; y++) for (x = bx - 1; x <= bx + word[k].w; x++) {
            int u = x - d->x, t = y - d->y, a, b; uint8_t c; if (x < 1 || x >= 319 || y < 1 || y >= 199 || u < 0 || t < 0 || u >= d->w || t >= d->h || owner[y * 320 + x] != i || !(c = d->px[t * d->w + u]) || !yellow(now_pal[c], 20 * light / 256)) continue;
            for (b = -1; b <= 1; b++) for (a = -1; a <= 1; a++) if (owner[(y + b) * 320 + x + a] <= i || owner[(y + b) * 320 + x + a] == 255) gone[(y + b) * 320 + x + a] = 1;
        }
        for (y = by - 2 < 0 ? 0 : by - 2; y < by + word[k].h + 6 && y < 200; y++) for (x = bx - 2 < 1 ? 1 : bx - 2; x < 319 && x < bx + word[k].w + 2; x++) if (gone[y * 320 + x]) {
            int e = x, j; while (e < 319 && gone[y * 320 + e]) e++;
            for (r = 0; r < per_line; r++) { uint32_t *o = out + (y * per_line + r) * W, a = o[x - 1], b = o[e]; for (j = x; j < e; j++) { int f = (j - x + 1) * 256 / (e - x + 1), s; uint32_t q = 0xff000000u; for (s = 0; s < 24; s += 8) q |= ((a >> s & 255) * (uint32_t)(256 - f) + (b >> s & 255) * (uint32_t)f) >> 8 << s; o[j] = q; } }
            x = e;
        }
        continue; }
        dw = w; if (*word[k].text != '#' && dw > word[k].w + 4 && word[k].w > 12) dw = word[k].w + 4;                       /* 240 lines there, 200 here */
        dh = h * per_line * 5 / 6; if (*word[k].text != '#' && dh > (word[k].h + 2) * per_line) dh = (word[k].h + 2) * per_line;
        x0 = bx + (word[k].w - dw) / 2; y0 = by * per_line + (word[k].h * per_line - dh) / 2;
        for (y = 0; y < dh; y++) for (x = 0; x < dw; x++) {
            int X = x0 + x, Y = y0 + y, c, m, a = x * w / dw, b = (x + 1) * w / dw; const uint8_t *g; uint32_t s[4] = {0}, *o; if (X < 0 || X >= 320 || Y < 0 || Y >= 200 * per_line || (owner[Y / per_line * 320 + X] != 255 && owner[Y / per_line * 320 + X] > i)) continue;
            if (b <= a) b = a + 1;
            for (m = a; m < b; m++) { g = art + y * h / dh * 1024 + 4 * m; if (g[3]) { for (c = 0; c < 3; c++) s[c] += g[c]; s[3]++; } }
            if (!s[3]) continue;
            o = out + Y * W + X; { uint32_t q = 0xff000000u, all = (uint32_t)(b - a); for (c = 0; c < 3; c++) q |= ((s[c] * (uint32_t)light >> 8) + (all - s[3]) * (*o >> (16 - 8 * c) & 255)) / all << (16 - 8 * c); *o = q; }
        }
    }
}

/* The DOS version's controllers have a red, yellow, green or violet outline, in this order in each size (pictures 26 to 41 of set 0, 0 to 3 of set 27).
 * The players' colours are others: cyan, for which violet stands, then red, yellow and green (player_colour). */
static int pad_of(const Drawn *d, const uint8_t *v) {      /* 1 to 4, if d is one and is what the screen shows */
    int x, y, n = 0, all = 0, art = d->set == 0 && d->frame >= 26 && d->frame < 42 ? (d->frame - 26) & 3 : d->set == 27 && d->frame < 4 ? d->frame : -1; if (art < 0) return 0;
    for (y = 0; y < d->h; y += 2) for (x = y / 2 % 3; x < d->w; x += 3) { int X = d->x + x, Y = d->y + y; uint8_t c = d->px[y * d->w + x]; if (c && X >= 0 && X < 320 && Y >= 0 && Y < 200) { all++; n += v[Y * 320 + X] == c; } }
    return all > 20 && n * 10 > all * 7 ? 1 + (art + 1) % 4 : 0;
}
int pads_seen(const uint8_t *v) { int l, i; for (l = 0; l < 2; l++) for (i = 0; i < count[l]; i++) if (pad_of(&list[l][i], v)) return 1; return 0; }
void pads_paint(uint32_t *out, int W, int per_line, const uint8_t *v, const uint32_t *now_pal) {
    static uint8_t top[256]; int l = now_, i, x, y, r, k; for (i = 0; i < count[l]; i++) if (pad_of(&list[l][i], v)) break; if (i == count[l]) l ^= 1;
    for (i = 0; i < count[l]; i++) { const Drawn *d = &list[l][i]; int who = pad_of(d, v); if (!who) continue;
#define NONE(X, Y) ((X) < 0 || (X) >= d->w || (Y) < 0 || (Y) >= d->h || !d->px[(Y) * d->w + (X)])
#define BORDER(X, Y) (!NONE(X, Y) && (NONE((X) - 1, Y) || NONE((X) + 1, Y) || NONE(X, (Y) - 1) || NONE(X, (Y) + 1)))
        for (y = 0; y < d->h; y++) for (x = 0; x < d->w; x++) {
            int X = d->x + x, Y = d->y + y, light; uint8_t c = NONE(x, y) ? 0 : d->px[y * d->w + x]; uint32_t q, p; if (!c || X < 0 || X >= 320 || Y < 0 || Y >= 200 || v[Y * 320 + X] != c || !(BORDER(x, y) || BORDER(x - 1, y) || BORDER(x + 1, y) || BORDER(x, y - 1) || BORDER(x, y + 1))) continue;
            p = now_pal[c]; { int a = (int)(p >> 16 & 255), b = (int)(p >> 8 & 255), e = (int)(p & 255), hi = a > b ? a : b, lo = a < b ? a : b; if (e > hi) hi = e; if (e < lo) lo = e; if ((hi - lo) * 5 < hi * 2) continue; }      /* not its grey */
            light = (int)(p >> 16 & 255); if ((int)(p >> 8 & 255) > light) light = (int)(p >> 8 & 255); if ((int)(p & 255) > light) light = (int)(p & 255); if (light > top[c]) top[c] = (uint8_t)light; light = top[c] ? light * 256 / top[c] : 0;      /* fades */
            q = 0xff000000u; for (k = 0; k < 3; k++) q |= (uint32_t)(player_colour[who][k] * light >> 8) << (16 - 8 * k); for (r = 0; r < per_line; r++) out[(Y * per_line + r) * W + X] = q;
        } }
}
