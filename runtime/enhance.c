#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "enhance.h"
#include "courts.h"
#include "sprites.h"
#include "costumes.h"
#include "input.h"
#include "str.h"

const char *enhance_what = "";
static int on, ready;                               /* some console disc is there; started at all */
int enhance_use[3] = {1, 1, 1};
static char sdir[600], pdir[600];                       /* Saturn and PlayStation content */

/* ------------------------------------------------------------------ screens
 * The DOS game's backgrounds are the consoles' paintings reduced to 256 colours and 200 lines. Where the screen still shows an
 * untouched background pixel, show the original instead; anything the game drew on top stays. */
typedef struct {
    const char *bmp, *best, *other;                 /* sources, "s:" Saturn, "p:" PlayStation: they share their paintings */
    int crop;                                       /* first Saturn line when the DOS one was cut out instead of reduced; else -1 */
    uint8_t *idx, *ok; uint32_t *px;                /* DOS pixels, "both show the same thing here", Saturn picture 320 x 240 */
    uint8_t pal[768];
    int npt; uint16_t pt[600];                      /* sample points that identify the screen */
} Screen;
static Screen scr[] = {
    {"GMTOURN1", "s:DY", "p:STAND", -1}, {"HALL", "s:EJ", NULL, -1}, {"LOADSAVE", "s:ED", NULL, -1}, {"MLOSE2", "p:STARLOSS", "s:DS", -1},
    {"MNUBG129", "p:PLCONT", "s:DF", -1}, {"MWIN2", "s:DT", "p:STARWIN", -1}, {"PLYRBK1", "p:SELECTBG", "s:JR", 40}, {"PSELECT", "p:SELECTBG", "s:JR", -1},
    {"RSTBLU3", "s:GQ", "p:LCK1STAT", -1}, {"RSTPRP3", "s:GR", "p:LCK2STAT", -1}, {"TR_RSLT", "s:MZ", "p:TRP1STAT", -1}, {"TSN3", "s:DL", "p:TSN", -1},
    {"TLOSE2", "p:TOONLOSS", "s:DU", -1}, {"TWIN2", "p:TOONWIN", "s:DV", -1}, {"VICTORY", "p:FINAL", "s:DX", -1}, {"TWIN3", "p:GAMESTND", "s:EC", -1}, {"OPTBKG", "s:DG", NULL, -1}, {"WELCOM1", "s:EB", "p:WELCOME", -1},
};
#define NSCR (int)(sizeof scr / sizeof *scr)

/* The mini-game title cards: the DOS game slides in two halves; once they are in place, show the painted Saturn card. */
typedef struct { const char *text, *who, *ptext, *pwho; uint32_t *px; int npt; uint16_t pt[500]; } Card;
static Card card[] = {
    {"p:MTROPHYR", "p:MTROPHYL", "s:CR", "s:CS"}, {"p:LK1LEADR", "p:LK1LEADL", "s:DD", "s:CU"}, {"p:LK2LEADR", "p:LK2LEADL", "s:CV", "s:CW"},
    {"p:LOLEADR", "p:LOLEADL", "s:CX", "s:CY"}, {"p:SAMLEADR", "p:SAMLEADL", "s:CZ", "s:DA"}, {"p:SPLEADR", "p:SPLEADL", "s:DB", "s:DC"},
};
#define NCARD (int)(sizeof card / sizeof *card)

static uint32_t RD32LE(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint8_t *load(const char *path, long *n) {
    FILE *f = fopen(path, "rb"); uint8_t *d;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *n = ftell(f); rewind(f);
    d = malloc((size_t)*n + 1);
    if (d && fread(d, 1, (size_t)*n, f) != (size_t)*n) { free(d); d = NULL; }
    fclose(f);
    return d;
}
/* raw 15-bit picture, 320 or 512 pixels wide, 240 lines; alpha 0 where the Saturn pixel is transparent */
static uint32_t *load_sat(const char *name) {
    char p[700]; long n = 0; uint8_t *d; uint32_t *o; int x, y, w, ps = name && name[0] == 'p';
    if (!name || !(ps ? pdir : sdir)[0]) return NULL;
    snprintf(p, sizeof p, ps ? "%s/pic/%s" : "%s/data/AAAAAA%s", ps ? pdir : sdir, name + 2);
    d = load(p, &n); if (!d) return NULL;
    w = n == 153600 ? 320 : n == 245760 ? 512 : 0;
    o = w ? malloc(320 * 240 * 4) : NULL;
    if (o) for (y = 0; y < 240; y++) for (x = 0; x < 320; x++) {
        int v = d[(y * w + x) * 2] << 8 | d[(y * w + x) * 2 + 1], r = v & 31, g = v >> 5 & 31, b = v >> 10 & 31;
        o[y * 320 + x] = (v & 0x8000 ? 0xff000000u : 0) | (uint32_t)(r << 3 | r >> 2) << 16 | (uint32_t)(g << 3 | g >> 2) << 8 | (uint32_t)(b << 3 | b >> 2);
    }
    free(d);
    return o;
}
uint32_t *enhance_screen(const char *name) { return on ? load_sat(name) : NULL; }
static int far_apart(uint32_t a, uint32_t b) {       /* largest channel difference */
    int m = 0, s; for (s = 0; s < 24; s += 8) { int d = abs((int)(a >> s & 255) - (int)(b >> s & 255)); if (d > m) m = d; }
    return m;
}
static uint32_t rnd(void) { static uint32_t s = 12345; s = s * 1103515245u + 12345u; return s >> 8; }

static int loading_picture(uint32_t *out), trophy_picture(uint32_t *out);
static int load_screen(Screen *s, const char *data_dir) {
    char p[700]; long n = 0; uint8_t *b; int x, y, i, k, common = 0, good = 0; unsigned cnt[256] = {0}; uint8_t *raw;
    snprintf(p, sizeof p, "%s/ART/%s.BMP", data_dir, s->bmp);
    if (!(b = load(p, &n))) return 0;
    if (n < 1078 + 64000 || RD32LE(b + 18) != 320 || RD32LE(b + 22) != 200 || (!(s->px = load_sat(s->best)) && !(s->px = load_sat(s->other)))) { free(b); return 0; }
    s->idx = malloc(64000); s->ok = malloc(64000); raw = malloc(64000);
    if (!s->idx || !s->ok || !raw) { free(b); free(raw); return 0; }
    for (y = 0; y < 200; y++) memcpy(s->idx + y * 320, b + RD32LE(b + 10) + (199 - y) * 320, 320);
    for (i = 0; i < 256; i++) for (k = 0; k < 3; k++) s->pal[i * 3 + k] = b[54 + i * 4 + 2 - k];
    free(b);
    for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) {
        const uint8_t *c = s->pal + s->idx[y * 320 + x] * 3; int sy = s->crop >= 0 ? y + s->crop : y * 6 / 5;
        uint32_t d = (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2]; int a = far_apart(d, s->px[sy * 320 + x]);
        if (s->crop < 0) { int e = far_apart(d, s->px[(sy + 1) * 320 + x]); if (e < a) a = e; }
        raw[y * 320 + x] = (uint8_t)a; cnt[s->idx[y * 320 + x]]++;
    }
    for (y = 0; y < 200; y++) for (x = 0; x < 320; x++) {   /* judge small areas, not single dithered pixels */
        int t = 0, m = 0, far = 0, X, Y;
        for (Y = y - 2; Y <= y + 2; Y++) for (X = x - 2; X <= x + 2; X++) if (X >= 0 && X < 320 && Y >= 0 && Y < 200) { t += raw[Y * 320 + X]; m++; }
        for (Y = y - 4; Y <= y + 4; Y++) for (X = x - 4; X <= x + 4; X++) if (X >= 0 && X < 320 && Y >= 0 && Y < 200) far += raw[Y * 320 + X] > 80;
        good += s->ok[y * 320 + x] = t < 34 * m && far < 5;                               /* no Saturn-only lettering or figures nearby */
    }
    free(raw);
    for (i = 1; i < 256; i++) if (cnt[i] > cnt[common]) common = i;
    for (i = 0; i < 40000 && s->npt < 600; i++) { int q = (int)(rnd() % 64000u); if (s->idx[q] != common) s->pt[s->npt++] = (uint16_t)q; }
    fprintf(stderr, "[better] %s: %d%% of the screen\n", s->bmp, good / 640);
    return 1;
}
int enhance_pixel(const char *bmp, int x, int y, uint32_t *rgb) {
    int i; if (on && enhance_use[0]) for (i = 0; i < NSCR; i++) if (!strcmp(scr[i].bmp, bmp)) { if (!scr[i].px || !scr[i].ok[y * 320 + x]) return 0; *rgb = scr[i].px[y * 6 / 5 * 320 + x]; return 1; }
    return 0;
}
static int load_card(Card *c) {
    uint32_t *w; int i, x, y;
    c->px = load_sat(c->text); w = load_sat(c->who);
    if (!c->px || !w) { free(c->px); free(w); c->px = load_sat(c->ptext); w = load_sat(c->pwho); }
    if (!c->px || !w) { free(w); free(c->px); c->px = NULL; return 0; }
    for (i = 0; i < 320 * 240; i++) if (w[i] >> 24) c->px[i] = w[i];
    /* pure black counts as transparent on the consoles: close such gaps in letters and outlines */
    for (i = 0; i < 320 * 240; i++) w[i] = c->px[i] >> 24;
    for (y = 0; y < 240; y++) for (x = 0; x < 320; x++) if (!w[y * 320 + x]) {
        int l = 0, r = 0, u = 0, d = 0, k;
        for (k = 1; k <= 6; k++) { l |= x >= k && w[y * 320 + x - k]; r |= x + k < 320 && w[y * 320 + x + k]; u |= y >= k && w[(y - k) * 320 + x]; d |= y + k < 240 && w[(y + k) * 320 + x]; }
        if ((l && r) || (u && d)) c->px[y * 320 + x] = 0xff000000u;
    }
    free(w);
    for (i = 0; i < 100000 && c->npt < 500; i++) {          /* flat, bright places: not the text, which the DOS version redrew */
        int X, Y, m = 0; uint32_t v; x = 4 + (int)(rnd() % 312u); y = 6 + (int)(rnd() % 228u); v = c->px[y * 320 + x];
        if (!(v >> 24) || far_apart(v, 0) < 70) continue;
        for (Y = -3; Y <= 3; Y++) for (X = -3; X <= 3; X++) { int d = far_apart(v, c->px[(y + Y) * 320 + x + X]); if (d > m) m = d; }
        if (m < 40) c->pt[c->npt++] = (uint16_t)((y * 5 / 6) * 320 + x);
    }
    return c->npt >= 100;
}

static uint32_t now_pal[256];
static void read_pal(void) { int i; for (i = 0; i < 256; i++) now_pal[i] = 0xff000000u | (uint32_t)(vga_dac[i * 3] * 255 / 63) << 16 | (uint32_t)(vga_dac[i * 3 + 1] * 255 / 63) << 8 | (uint32_t)(vga_dac[i * 3 + 2] * 255 / 63); }
static uint32_t fade(uint32_t c, const int *k) {
    int r = (int)(c >> 16 & 255) * k[0] >> 8, g = (int)(c >> 8 & 255) * k[1] >> 8, b = (int)(c & 255) * k[2] >> 8;
    return 0xff000000u | (uint32_t)(r > 255 ? 255 : r) << 16 | (uint32_t)(g > 255 ? 255 : g) << 8 | (uint32_t)(b > 255 ? 255 : b);
}

/* ------------------------------------------------------------------ videos
 * The PlayStation has the Acclaim logo and the introduction picture for picture as on DOS, in full colour. The DOS video
 * keeps running underneath, with its better sound, and says which picture to show. */
static int video(uint32_t *out) {
    static Str *str; static int which = -1; static const char *const name[] = {"ALOGO", "MOVI"};
    int f = movie_frame(), i, w, h, y; const uint8_t *v = M + VGA_BASE; const uint32_t *p; uint32_t any = 0;
    if (movie_playing != which) {
        char path[700];
        str_close(str); str = NULL; which = movie_playing;
        if (pdir[0] && (which == 1 || which == 2)) { snprintf(path, sizeof path, "%s/data/MATT/MOVIES/%s.STR", pdir, name[which - 1]); str = str_open(path); }
        if (str) { str_size(str, &w, &h); if (w != 320 || h != 240) { str_close(str); str = NULL; } }
    }
    if (!str || f < 1) return 0;
    for (i = 0; i < 64000; i += 37) any |= now_pal[v[i]] & 0xffffff;
    if (!any) return 0;                                           /* black before, after and between videos */
    p = str_picture(str, which == 2 ? f - 1 : f); enhance_what = "video";
    for (y = 0; y < ENH_H; y++) memcpy(out + y * 320, p + y / 5 * 320, 320 * 4);
    return 1;
}

static int room_picture(uint32_t *out, const uint8_t *v);
static int picture(uint32_t *out, const uint8_t *v) {
    static int last = -1, last_card = -1;
    int i, j, best = -1, bestn = 0, second = 0, x, y, k[3];
    enhance_what = "";
    if (!on || !enhance_use[0] || vga_mode != 0x13) return 0;
    read_pal();
    if (movie_playing >= 0) return video(out);
    if (loading_picture(out) || trophy_picture(out)) return 1;
    for (i = 0; i < NSCR; i++) {
        Screen *s = &scr[i]; int n = 0;
        if (!s->px) continue;
        for (j = 0; j < s->npt; j++) n += v[s->pt[j]] == s->idx[s->pt[j]];
        n = n * 1000 / s->npt + (i == last ? 60 : 0);        /* prefer staying with the current one */
        if (n > bestn) { bestn = n; best = i; }
    }
    last = -1;
    if (best >= 0 && bestn >= 350) {
        Screen *s = &scr[best]; long want[3] = {0}, have[3] = {0}, off = 0; int c;
        for (j = 0; j < s->npt; j++) if (v[s->pt[j]] == s->idx[s->pt[j]]) for (c = 0; c < 3; c++) { want[c] += s->pal[s->idx[s->pt[j]] * 3 + c]; have[c] += now_pal[s->idx[s->pt[j]]] >> (16 - 8 * c) & 255; }
        for (c = 0; c < 3; c++) k[c] = want[c] ? (int)(have[c] * 256 / want[c]) : 256;
        for (c = 0; c < 3; c++) if (k[c] > 235 && k[c] < 270) k[c] = 256;                 /* only rounding to 6 bits */
        for (j = 0; j < s->npt; j++) if (v[s->pt[j]] == s->idx[s->pt[j]]) { const uint8_t *q = s->pal + s->idx[s->pt[j]] * 3; off += far_apart(now_pal[s->idx[s->pt[j]]], fade((uint32_t)q[0] << 16 | (uint32_t)q[1] << 8 | q[2], k)); }
        if (off < 14L * s->npt) {                             /* the palette is this screen's own, at most faded */
            last = best; enhance_what = s->bmp;
            for (y = 0; y < ENH_H; y++) {
                int d = y / 6, sy = s->crop >= 0 ? d + s->crop : y / 5; uint32_t *o = out + y * 320;
                const uint8_t *vi = v + d * 320, *si = s->idx + d * 320, *ok = s->ok + d * 320; const uint32_t *p = s->px + sy * 320;
                for (x = 0; x < 320; x++) o[x] = vi[x] == si[x] && ok[x] ? fade(p[x], k) : now_pal[vi[x]];
            }
            return 1;
        }
    }
    for (best = -1, bestn = 0, i = 0; i < NCARD; i++) {
        Card *c = &card[i]; int n = 0;
        if (!c->px) continue;
        for (j = 0; j < c->npt; j++) n += far_apart(now_pal[v[c->pt[j]]], c->px[(c->pt[j] / 320 * 6 / 5) * 320 + c->pt[j] % 320]) < 60;
        n = n * 1000 / c->npt;
        if (n > bestn) { second = bestn; bestn = n; best = i; } else if (n > second) second = n;
    }
    if (best >= 0 && bestn >= (best == last_card ? 640 : 690) && second < 350) {
        Card *c = &card[best]; last_card = best; enhance_what = "card";
        for (y = 0; y < ENH_H; y++) { const uint8_t *vi = v + y / 6 * 320; const uint32_t *p = c->px + y / 5 * 320; uint32_t *o = out + y * 320;
            for (x = 0; x < 320; x++) o[x] = p[x] >> 24 ? p[x] : now_pal[vi[x]]; }
        return 1;
    }
    last_card = -1;
    return room_picture(out, v);
}

/* ------------------------------------------------------------------ loading
 * Before a match the DOS game is black for some three seconds, from when it opens its players. The PlayStation shows a picture
 * meanwhile (tools/psx.py), where the ray gun's tube fills with time from below: 6 x 95 pixels, colour 0, 150, 150. */
#define LOAD_TIME 2500000                           /* microseconds */
static uint32_t *loading_px; static uint64_t loading_from; static int loading_shown;
static int trophy_on, bare_found, missed;
static int ends(const char *name, const char *f) { size_t n = strlen(name), k = strlen(f), i; if (n < k) return 0; for (i = 0; i < k; i++) if ((name[n - k + i] | 32) != (f[i] | 32)) return 0; return 1; }
void loading_file(const char *name) {
    if (ends(name, "main.csf")) { loading_from = clock_now(); loading_shown = 0; }
    if (ends(name, "trophyrm.smk")) { trophy_on = 1; missed = 0; } else if (ends(name, ".csf")) trophy_on = 0;
}
static int loading_picture(uint32_t *out) {
    const uint8_t *v = M + VGA_BASE; int i, x, y, lit = 0, up; int64_t t = (int64_t)(clock_now() - loading_from);
    if (!loading_from || !loading_px || NO_LOADING(cheats_now())) return 0;
    for (i = 0; i < 64000; i += 7) lit += (now_pal[v[i]] & 0xf8f8f8) != 0;
    if (t < 0 || t > 3 * LOAD_TIME || (lit > 40 && loading_shown)) { loading_from = 0; return 0; }
    if (lit > 40) return 0;                         /* the screen before is still there */
    if (rt_cfg.verbose && !loading_shown) fprintf(stderr, "[better] loading screen after %d ms\n", (int)(t / 1000));
    loading_shown = 1; enhance_what = "loading"; up = t >= LOAD_TIME ? 95 : (int)(t * 95 / LOAD_TIME);
    for (y = 0; y < ENH_H; y++) { int l = y / 5; memcpy(out + y * 320, loading_px + l * 320, 320 * 4); if (l >= 168 - up && l < 168) for (x = 263; x < 269; x++) out[y * 320 + x] = 0xff009696u; }
    return 1;
}

int enhance_loading(uint32_t *out) { if (!on || !enhance_use[0] || vga_mode != 0x13 || !loading_from || movie_playing >= 0) return 0; read_pal(); return loading_picture(out); }

/* ------------------------------------------------------------------ Daffy's trophy room
 * The DOS game keeps the bare room (trophyrm.smk, 320 x 240 unpacked) in memory and puts the furniture on it, piece by piece. So that
 * picture is looked for there, once; where the screen still shows it, the PlayStation's room of the same shape is shown. */
static uint32_t *trophy_px;
static int trophy_picture(uint32_t *out) {
    static uint8_t bare[76800], pal[768]; static uint16_t at[64]; static int up, wait; const uint8_t *v = M + VGA_BASE; int i, x, y, u, n, best = 0, k[3], now[3] = {0}, then[3] = {1, 1, 1};
    if (!trophy_on || !trophy_px) return 0;
    if (!bare_found) {
        static uint8_t fits[64][256]; static uint8_t before[768]; uint32_t a, most = 0, where = 0; int lit = 0; if (++wait % 10) return 0;
        if (memcmp(before, vga_dac, 768)) { memcpy(before, vga_dac, 768); return 0; }      /* fading in */
        for (i = 0; i < 256; i++) lit += far_apart(now_pal[i], 0) > 100;
        if (lit < 60) return 0;                     /* still dark */
        for (i = 0; i < 64; i++) { do { at[i] = (uint16_t)(320 * 30 + rnd() % 56000u); } while (far_apart(trophy_px[at[i]], 0) < 60); for (n = 0; n < 256; n++) fits[i][n] = far_apart(now_pal[n], trophy_px[at[i]]) < 40; }
        for (a = 0x100000; a < 0x1000000 && most < 64; a++) {
            const uint8_t *m = M + a; if (fits[0][m[at[0]]] + fits[1][m[at[1]]] + fits[2][m[at[2]]] + fits[3][m[at[3]]] < 3) continue;
            for (n = i = 0; i < 64; i++) { n += fits[i][m[at[i]]]; if (i == 15 && n < 12) break; }
            if (i == 64 && (uint32_t)n > most) { most = (uint32_t)n; where = a; }
        }
        if (rt_cfg.verbose) fprintf(stderr, "[better] the bare trophy room: %u of 64 at %x\n", most, where);
        if (most < 58) { if (++missed > 5) trophy_on = 0; return 0; }
        memcpy(bare, M + where, sizeof bare); memcpy(pal, vga_dac, 768); bare_found = 1; up = 0;
    }
#define SAME(U) for (n = 0, i = 97; i < 64000; i += 61) n += v[i] == bare[i + (U) * 320]
    SAME(up); best = n; if (n < 600) for (u = 0; u <= 40; u++) { SAME(u); if (n > best) { best = n; up = u; } }
    if (best < 300) return 0;                       /* of 1048: another screen */
    for (i = 0; i < 768; i++) { now[i % 3] += vga_dac[i]; then[i % 3] += pal[i]; }
    for (i = 0; i < 3; i++) { k[i] = now[i] * 256 / then[i]; if (k[i] > 245 && k[i] < 268) k[i] = 256; }
    enhance_what = "trophy";
    for (y = 0; y < ENH_H; y++) { int d = y / 6; const uint8_t *vi = v + d * 320, *b = bare + (d + up) * 320; const uint32_t *p = trophy_px + (d + up) * 320; uint32_t *o = out + y * 320;
        for (x = 0; x < 320; x++) o[x] = vi[x] == b[x] && (p[x] & 0xffffff) && !((p[x] >> 8 & 255) > 200 && (p[x] >> 16 & 255) < 60) ? fade(p[x], k) : now_pal[vi[x]]; }
    pieces_paint(out, 320, ENH_H / 200, v, now_pal);
    return 1;
}

/* ------------------------------------------------------------------ music
 * Saturn CD tracks: 15 is the DOS game's track 3 in real stereo, 14 its track 2 in a fuller stereo mix, 10 its track 0 (a
 * mini-game's). The DOS game has no song during matches, only drums, crowd and commentary. 2 to 8 are speech. */
typedef struct { int cd; int gain; } Song;                    /* gain in 1/256, to the DOS tracks' loudness */
static FILE *song;
static int song_track = -1, song_gain; static uint32_t song_len, song_at;

static int song_open(int track) {
    const Song *s = NULL; static const Song t0 = {10, 256}, t2 = {14, 290}, t3 = {15, 256}; char p[700];
    if (track == 0) s = &t0; else if (track == 2) s = &t2; else if (track == 3) s = &t3;
    if (song) { fclose(song); song = NULL; }
    song_track = track;
    if (!s) return 0;
    snprintf(p, sizeof p, "%s/music/track%02d.wav", sdir, s->cd);
    if (!(song = fopen(p, "rb"))) return 0;
    fseek(song, 0, SEEK_END); song_len = (uint32_t)((ftell(song) - 44) / 4); song_gain = s->gain; song_at = ~0u;
    if (rt_cfg.verbose) fprintf(stderr, "[better] music %d -> Saturn CD track %d\n", track, s->cd);
    return song_len != 0;
}
int enhance_music(int track, uint32_t pos, int vol, int16_t *add, int n) {
    int got = 0, i;
    if (!on || !sdir[0] || !enhance_use[1]) return 0;
    if (track != song_track) song_open(track);
    if (!song) return 0;
    while (got < n) {
        uint32_t p = (pos + (uint32_t)got) % song_len, want = (uint32_t)(n - got); size_t r;
        if (want > song_len - p) want = song_len - p;
        if (p != song_at) fseek(song, 44 + 4 * (long)p, SEEK_SET);
        if (!(r = fread(add + 2 * got, 4, want, song))) break;
        got += (int)r; song_at = p + (uint32_t)r;
    }
    for (i = 0; i < 2 * got; i++) { int v = add[i] * vol / 127 * song_gain / 256; add[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
    for (; i < 2 * n; i++) add[i] = 0;
    return 1;
}

/* The menus have a sound of 2.5 seconds, over and over. Every song of the game is in sound/music.snd, one WAV file after the other, and in
 * stereo on the Saturn disc: one of them is played instead. */
int menu_song = 5; static char music_snd[700];
int enhance_menu_song(uint32_t pos, int vol, int16_t *add, int n) {
    static const uint8_t dos[5] = {1, 4, 3, 2, 0}, cd[5] = {16, 13, 15, 14, 10}; static FILE *f; static int now = -1, channels; static uint32_t from, len, at; int i, got = 0, key;
    if (menu_song < 0 || menu_song > 4 || !ready) return 0;
    key = menu_song * 2 + (sdir[0] && on && enhance_use[1]);
    if (key != now) {
        char p[720]; uint8_t h[64]; if (f) fclose(f); f = NULL; now = key; len = 0;
        if (key & 1) { snprintf(p, sizeof p, "%s/music/track%02d.wav", sdir, cd[menu_song]); if ((f = fopen(p, "rb"))) { fseek(f, 0, SEEK_END); channels = 2; from = 44; len = (uint32_t)(ftell(f) - 44) / 4; } }
        if (!f && (f = fopen(music_snd, "rb"))) {
            uint32_t where = 0; int k = 0, tries = 0; while (k <= dos[menu_song] && tries < 4096) {     /* one after the other, with a little between them */
                fseek(f, (long)where, SEEK_SET); if (fread(h, 1, 48, f) < 48) break;
                if (memcmp(h, "RIFF", 4)) { where++; tries++; continue; }
                if (k++ == dos[menu_song]) { channels = h[22]; from = where + 44; len = RD32LE(h + 40) / (2u * (uint32_t)channels); break; } where += 8 + RD32LE(h + 4); tries = 0; }
        }
        at = ~0u; if (f && !len) { fclose(f); f = NULL; }
    }
    if (!f) return 0;
    while (got < n) {
        static int16_t in[2 * 4096]; uint32_t p = (pos + (uint32_t)got) % len, want = (uint32_t)(n - got); size_t r; if (want > len - p) want = len - p; if (want > 4096) want = 4096;
        if (p != at) fseek(f, (long)(from + p * 2u * (uint32_t)channels), SEEK_SET);
        if (!(r = fread(in, 2u * (size_t)channels, want, f))) break;
        for (i = 0; i < (int)r; i++) { int l = in[i * channels], q = in[i * channels + channels - 1]; add[2 * (got + i)] = (int16_t)(l * vol / 127); add[2 * (got + i) + 1] = (int16_t)(q * vol / 127); }
        got += (int)r; at = p + (uint32_t)r;
    }
    for (i = 2 * got; i < 2 * n; i++) add[i] = 0;
    return 1;
}

/* The PlayStation's sounds of a match, VABS/BBALL: the first 23 have the numbers they have in the DOS version's GAME.SND. Its usual ADPCM, played at 15.8 kHz. */
const int16_t *enhance_match_sound(int number, int *frames) {
    static const int f[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}}; static struct { int16_t *px; int len, tried; } have_[23]; char p[700]; long nh = 0, nb = 0; uint8_t *h, *b;
    if (!enhance_use[1] || number < 0 || number > 22) return NULL;
    if (!have_[number].tried && pdir[0]) {
        have_[number].tried = 1; snprintf(p, sizeof p, "%s/data/VABS/BBALL.VH", pdir); h = load(p, &nh); snprintf(p, sizeof p, "%s/data/VABS/BBALL.VB", pdir); b = load(p, &nb);
        if (h && b && nh > 2600) {
            long sizes = 32 + 2048 + 512L * (h[18] | h[19] << 8), at = 0, size, i; int k, p1 = 0, p2 = 0, o = 0; int16_t *px;
            if (sizes + 512 <= nh) { for (k = 1; k <= number; k++) at += 8L * (h[sizes + 2 * k] | h[sizes + 2 * k + 1] << 8); size = 8L * (h[sizes + 2 * k] | h[sizes + 2 * k + 1] << 8);
                if (size >= 16 && at + size <= nb && (px = malloc((size_t)size / 16 * 28 * sizeof *px))) {
                    for (i = at; i + 16 <= at + size; i += 16) { int shift = b[i] & 15, m = b[i] >> 4; if (m > 4) m = 4; for (k = 0; k < 28; k++) {
                        int c = b[i + 2 + k / 2] >> (k & 1) * 4 & 15, v = shift < 13 ? (c > 7 ? c - 16 : c) * 4096 >> shift : 0; v += (p1 * f[m][0] + p2 * f[m][1] + 32) >> 6; v = v > 32767 ? 32767 : v < -32768 ? -32768 : v; p2 = p1; p1 = v; px[o++] = (int16_t)v; } }
                    have_[number].px = px; have_[number].len = o; } }
        }
        free(h); free(b);
    }
    *frames = have_[number].len; return have_[number].px;
}

/* ------------------------------------------------------------------ commentary
 * The Saturn disc has most spoken lines in CD quality (tracks 2 to 8 and 12), the same recordings that the DOS game has at
 * half the sampling rate. The PlayStation's are compressed. */
static const struct { int bank, number, cd, first, frames, gain; } spoken[] = {
#include "commentary.inc"
};
static int16_t *said; static int said_n, said_gain, said_bank, said_number;
static void load_line(int bank_size, int number) {
    int i; char p[700]; FILE *f;
    said_n = 0; said_bank = bank_size; said_number = number;
    for (i = 0; i < (int)(sizeof spoken / sizeof *spoken); i++) if (spoken[i].bank == bank_size + 1 && spoken[i].number == number) break;
    if (i == (int)(sizeof spoken / sizeof *spoken)) { if (rt_cfg.verbose) fprintf(stderr, "[speech] %d/%d: DOS\n", number, bank_size); return; }
    snprintf(p, sizeof p, "%s/music/track%02d.wav", sdir, spoken[i].cd);
    free(said); said = malloc((size_t)spoken[i].frames * 4);
    if (!said || !(f = fopen(p, "rb"))) return;
    if (!fseek(f, 44 + spoken[i].first * 4L, SEEK_SET)) said_n = (int)fread(said, 4, (size_t)spoken[i].frames, f);
    fclose(f); said_gain = spoken[i].gain;
    if (rt_cfg.verbose) fprintf(stderr, "[speech] %d/%d: Saturn track %d\n", number, bank_size, spoken[i].cd);
}
int enhance_speech(int bank_size, int number, uint32_t pos, int vol, int16_t *add, int n) {
    int i;
    if (!on || !sdir[0] || !enhance_use[2]) return 0;
    if (bank_size != said_bank || number != said_number) load_line(bank_size, number);
    if (!said_n) return 0;
    for (i = 0; i < 2 * n; i++) {
        size_t k = 2 * (size_t)pos + (size_t)i; int v = k < 2 * (size_t)said_n ? said[k] * vol / 127 * said_gain / 256 : 0;
        add[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
    return 1;
}

static int have(const char *dir, const char *file) {
    char p[700]; FILE *f; snprintf(p, sizeof p, "%s/%s", dir, file); f = fopen(p, "rb"); if (f) fclose(f); return f != NULL;
}
/* ------------------------------------------------------------------ the mini-games' places
 * The DOS version shows the same rooms in few colours, 1 or 1.2 console lines to one of its own. A pixel is the bare room's if
 * it has the colour it has there most of the time, and that is near the console's. */
typedef struct { const char *best, *other; float lines; int from, to, w, h; uint32_t *px; uint8_t *usual, *times; } Room;
static Room room[] = {{"s:CN", "p:SHOOT", 1.0f, 20, 40, 320, 240, 0, 0, 0}, {"p:LOCKER", NULL, 1.0f, 0, 120, 448, 320, 0, 0, 0}};   /* the last one scrolls */
#define NROOM (int)(sizeof room / sizeof *room)
static uint32_t *load_wide(const Room *r) {                     /* a picture larger than the screen */
    char p[700]; long n = 0; uint8_t *d; uint32_t *o = NULL; int i; if (!pdir[0]) return NULL;
    snprintf(p, sizeof p, "%s/pic/%s", pdir, r->best + 2); d = load(p, &n);
    if (d && n == r->w * r->h * 2 && (o = malloc((size_t)n * 2))) for (i = 0; i < r->w * r->h; i++) { int v = d[2 * i] << 8 | d[2 * i + 1], a = v & 31, g = v >> 5 & 31, b = v >> 10 & 31; o[i] = v & 0x7fff ? 0xff000000u | (uint32_t)(a << 3 | a >> 2) << 16 | (uint32_t)(g << 3 | g >> 2) << 8 | (uint32_t)(b << 3 | b >> 2) : 0; }
    free(d); return o;
}
static void rooms_init(void) {
    int i; for (i = 0; i < NROOM; i++) { Room *r = &room[i]; r->px = r->w > 320 ? load_wide(r) : load_sat(r->best); if (!r->px && r->w == 320) r->px = load_sat(r->other);
        if (r->px) { r->usual = calloc(1, (size_t)(r->w * r->h)); r->times = calloc(1, (size_t)(r->w * r->h)); if (!r->usual || !r->times) { free(r->px); r->px = NULL; } } }
}
static int colour_gap(uint32_t a, uint32_t b) { int s, t = 0; for (s = 0; s < 24; s += 8) t += abs((int)(a >> s & 255) - (int)(b >> s & 255)); return t; }
#define near_colour(a, b) (colour_gap(a, b) < 135)
#define same_colour(a, b) (colour_gap(a, b) < 85)
static int room_fit(const Room *r, const uint8_t *v, int up, int left, int step) {     /* of 1000 */
    int n = 0, all = 0, q; for (q = 173; q < 64000; q += step) { int sy = (int)((q / 320 + 0.5f) * r->lines) + up; uint32_t c; if (sy >= r->h) continue; c = r->px[sy * r->w + left + q % 320]; if (!(c >> 24)) continue; all++; n += near_colour(now_pal[v[q]], c) && (now_pal[v[q]] & 0xffffff); }
    return all * step > 25000 ? n * 1000 / all : 0;
}
static int room_picture(uint32_t *out, const uint8_t *v) {
    static int last = -1, last_up, last_left, turn; int i, up, left, x, y, best = -1, bestn = 0, best_up = 0, best_left = 0; Room *r;
#define TRY(I, U, L, S) do { int n_ = room_fit(&room[I], v, U, L, S) + ((I) == last && (U) == last_up && (L) == last_left ? 15 : 0); if (n_ > bestn) { bestn = n_; best = I; best_up = U; best_left = L; } } while (0)
    if (last >= 0) for (up = last_up - 8; up <= last_up + 8; up++) for (left = last_left - 8; left <= last_left + 8; left++)     /* where it was, or a little further */
        if (up >= room[last].from && up <= room[last].to && left >= 0 && left <= room[last].w - 320 && (room[last].w > 320 || left == last_left)) TRY(last, up, left, 389);
    if (bestn < 640) {
        last = -1; bestn = 0; best = -1; turn++;
        for (i = 0; i < NROOM; i++) if (room[i].px) {
            if (room[i].w == 320) { for (up = room[i].from; up <= room[i].to; up++) TRY(i, up, 0, 389); continue; }
            if (turn % 8) continue;                             /* the large one: roughly, then exactly; not at every picture */
            { int n = 0, u = 0, l = 0, k; for (up = 0; up <= room[i].to; up += 4) for (left = 0; left <= room[i].w - 320; left += 4) if ((k = room_fit(&room[i], v, up, left, 779)) > n) { n = k; u = up; l = left; }
              if (n > 450) for (up = u - 3; up <= u + 3; up++) for (left = l - 3; left <= l + 3; left++) if (up >= 0 && up <= room[i].to && left >= 0 && left <= room[i].w - 320) TRY(i, up, left, 389); }
        }
        if (bestn < 740) return 0;
        memset(room[best].times, 0, (size_t)(room[best].w * room[best].h));
    }
#undef TRY
    last = best; last_up = best_up; last_left = best_left; enhance_what = "room"; r = &room[best];
    for (y = 0; y < 200; y++) { int s; for (s = 0; s < 6; s++) {
        int sy = (int)((y + (s + 0.5f) / 6) * r->lines) + best_up, mid = (int)((y + 0.5f) * r->lines) + best_up; uint32_t *o = out + (y * 6 + s) * ENH_W; const uint32_t *p; uint8_t *u, *t;
        if (sy > r->h - 1) sy = r->h - 1; if (mid > r->h - 1) mid = r->h - 1; p = r->px + sy * r->w + best_left; u = r->usual + mid * r->w + best_left; t = r->times + mid * r->w + best_left;
        for (x = 0; x < 320; x++) {
            uint8_t c = v[y * 320 + x];
            if (s == 0) { if (u[x] == c) { if (t[x] < 200) t[x]++; } else if (t[x]) t[x]--; else { u[x] = c; t[x] = 1; } }
            o[x] = p[x] >> 24 && same_colour(now_pal[c], p[x]) && (t[x] < 4 || u[x] == c || !near_colour(now_pal[u[x]], p[x])) ? p[x] | 0xff000000u : now_pal[c];
        } } }
    return 1;
}

/* ------------------------------------------------------------------ controllers
 * The DOS game shows Saturn controllers. The PlayStation version has its own; the game goes on moving its Saturn ones
 * underneath, and here they are taken out of the picture and the others put in their places. */
int enhance_pads;                                   /* 0 the DOS version's, 1 PlayStation, 2 Saturn */
static uint8_t *pads_file, *pads_back;                      /* two sizes (tools/psx.py); the team selection's bare background */
static uint8_t *pads_saturn; static const uint8_t *saturn_art[4];   /* 1P to 4P (tools/saturn.py) */
static const uint8_t *pad_art(int k, int *w, int *h) { const uint8_t *p = pads_file; *w = p[0] | p[1] << 8; *h = p[2] | p[3] << 8; if (k) { p += 4 + *w * *h * 4; *w = p[0] | p[1] << 8; *h = p[2] | p[3] << 8; } return p + 4; }
static void pads_init(const char *data_dir) {
    char p[700]; long n = 0; int y, w, h, w2, h2; uint8_t *b; const uint8_t *a;
    snprintf(p, sizeof p, "%s/pic/PADS", sdir); if (sdir[0] && (pads_saturn = load(p, &n))) {
        long at = 0; for (y = 0; y < 4; y++) { saturn_art[y] = pads_saturn + at; at += at + 4 <= n ? 4 + 4L * (saturn_art[y][0] | saturn_art[y][1] << 8) * (saturn_art[y][2] | saturn_art[y][3] << 8) : n; if (at > n) break; }
        if (y < 4 || at != n) { free(pads_saturn); pads_saturn = NULL; } }
    snprintf(p, sizeof p, "%s/pic/PADS", pdir); if (pdir[0]) pads_file = load(p, &n);
    if (pads_file && (n < 4 || (pad_art(0, &w, &h), n < 8 + (long)w * h * 4) || (a = pad_art(1, &w2, &h2), n != a - pads_file + (long)w2 * h2 * 4))) { free(pads_file); pads_file = NULL; }
    snprintf(p, sizeof p, "%s/ART/MNUBG129.BMP", data_dir);
    if ((b = load(p, &n)) && n >= 1078 + 64000 && (pads_back = malloc(64000))) for (y = 0; y < 200; y++) memcpy(pads_back + y * 320, b + RD32LE(b + 10) + (199 - y) * 320, 320);
    free(b);
}
/* art k, w pixels wide, its middle at cx and at line cy of 200, over the ENH_W x ENH_H picture; light: 256 = full */
static void pad_draw(uint32_t *out, const uint8_t *a, int aw, int ah, int w, double cx, double cy, int colour, int light) {
    int x, y, c; double sx = (double)aw / w, sy = sx / 5;       /* 1200 lines = 5 for each of 240 */
    int h = (int)(ah / sy), x0 = (int)(cx - w / 2.0 + 0.5), y0 = (int)(cy * 6 - h / 2.0);
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
        double s[4] = {0}, all = 0; int X, Y, ox = x0 + x, oy = y0 + y; uint32_t *o, v = 0xff000000u;
        double l = x * sx, r = l + sx, t = floor(y / 5) * 5 * sy, b = t + 5 * sy;                                  /* whole lines of 240, as the rest of the picture */
        if (ox < 0 || ox >= ENH_W || oy < 0 || oy >= ENH_H) continue;
        for (Y = (int)t; Y < b && Y < ah; Y++) for (X = (int)l; X < r && X < aw; X++) {
            const uint8_t *q = a + (Y * aw + X) * 4; double f = ((r < X + 1 ? r : X + 1) - (l > X ? l : X)) * ((b < Y + 1 ? b : Y + 1) - (t > Y ? t : Y));
            all += f; if (f <= 0 || !q[3]) continue;
            for (c = 0; c < 3; c++) s[c] += f * (q[3] == 254 ? player_colour[colour][c] : q[c]);
            s[3] += f;
        }
        if (s[3] <= 0) continue;
        o = out + oy * ENH_W + ox;
        for (c = 0; c < 3; c++) v |= (uint32_t)((s[c] * light / 256 + (all - s[3]) * (*o >> (16 - 8 * c) & 255)) / all) << (16 - 8 * c);
        *o = v;
    }
}
static int near_(double a) { return (int)(a + 0.5); }
static int whole_picture(uint32_t *out);
static uint32_t locker_room(int x, int y) { const Room *r = &room[NROOM - 1]; return r->px && x >= 0 && x < r->w && y >= 0 && y < r->h ? r->px[y * r->w + x] & 0xffffff : 0; }
/* the picture shown, and the Saturn's small pictures over it */
int enhance_picture(uint32_t *out) {
    const uint8_t *v = M + VGA_BASE; int x, y, done, small, letters, him, ships, pads; if (ready && vga_mode == 0x13 && movie_playing < 0 && main_menu_picture(out)) return 1;
    done = whole_picture(out); if (!ready || vga_mode != 0x13 || movie_playing >= 0) return done;
    small = enhance_use[0] && sprites_seen(v); letters = letters_seen(v); him = on && enhance_use[0] && locker_seen(v); ships = enhance_use[0] && ships_seen(v); pads = !(enhance_pads == 1 ? pads_file : enhance_pads == 2 ? pads_saturn : NULL) && pads_seen(v); if (!small && !letters && !him && !ships && !pads) return done;
    if (!done) { read_pal(); for (y = 0; y < ENH_H; y++) for (x = 0; x < 320; x++) out[y * 320 + x] = now_pal[v[y / 6 * 320 + x]]; enhance_what = "small"; }
    if (him) { read_pal(); locker_paint(out, 320, ENH_H / 200, v, now_pal, locker_room); }
    if (pads) { read_pal(); pads_paint(out, 320, ENH_H / 200, v, now_pal); }
    if (ships) { read_pal(); ships_paint(out, 320, ENH_H / 200, v, now_pal); }
    if (small) sprites_paint(out, 320, ENH_H / 200, v, now_pal);
    if (letters) { read_pal(); letters_paint(out, 320, ENH_H / 200, v, now_pal); }
    return 1;
}
static int whole_picture(uint32_t *out) {
    static uint8_t v2[64000]; const uint8_t *v = M + VGA_BASE; int i, j, n = 0, same = 0, x, y, r, light = 0;
    struct { int k, w, colour, which; double cx, cy; } at[PAD_PICTURES];
    if ((enhance_pads == 1 ? pads_file : enhance_pads == 2 ? pads_saturn : NULL) && pads_back && vga_mode == 0x13 && movie_playing < 0) for (i = 0; i < PAD_PICTURES; i++) {
        const PadPicture *p = &pad_picture[i]; uint32_t s, o; int px, py, kind;
        if (!p->colour || p->slot < 0) continue;
        s = RD32(G(0x14fa70u) + 4 * (uint32_t)p->slot); if (s < 0x1000 || s > MEM_SIZE - 0x100) continue;
        if ((int16_t)RD16(s + 6) != p->set || (int16_t)RD16(s + 8) != p->number) continue;                         /* over */
        o = RD32(s + 0x3e); if (o < 0x1000 || o > MEM_SIZE - 0x100) continue;
        px = (int16_t)RD16(o + 14); py = (int16_t)RD16(o + 16); if (py >= 200) continue;
        at[n].which = i; at[n].colour = p->colour; kind = p->set == 27 ? 0 : p->number >> 2;                                       /* sizes: 4 the largest, 1 the smallest */
        at[n].k = kind < 2; at[n].w = kind == 4 ? 92 : kind == 3 ? 78 : kind == 2 ? 64 : 52;
        at[n].cx = px + (kind == 4 ? 40 : kind == 3 ? 38.5 : kind == 2 ? 33 : kind ? 32 : 0); at[n].cy = py + (kind == 4 ? 32 : kind == 3 ? 31.5 : kind == 2 ? 33.5 : kind ? 36.5 : 0);
        n++;
    }
    if (n) {                                        /* the game moves one a frame before the picture shows it: until then it stays where it was */
        static struct { double x, y; } was[PAD_PICTURES]; int all, there;
        for (i = 0; i < n; i++) if (pad_picture[at[i].which].set == 0) {
            double *wx = &was[at[i].which].x, *wy = &was[at[i].which].y; if (*wx == at[i].cx && *wy == at[i].cy) continue;
            for (all = there = 0, y = near_(at[i].cy) - 8; y < near_(at[i].cy) + 8; y++) for (x = near_(at[i].cx) - 14; x < near_(at[i].cx) + 14; x++) if (x >= 0 && x < 320 && y >= 0 && y < 200) { all++; there += v[y * 320 + x] != pads_back[y * 320 + x]; }
            if (*wx && all && there * 2 < all) { at[i].cx = *wx; at[i].cy = *wy; } else { *wx = at[i].cx; *wy = at[i].cy; }
        }
    }
    if (n) {
        int corner = 1; for (i = 0; i < PAD_PICTURES; i++) if (pad_picture[i].colour && pad_picture[i].set == 0) corner = 0;
        if (!corner) { for (j = 0; j < 64000; j += 61) same += v[j] == pads_back[j]; if (same < 64000 / 61 * 6 / 10) n = 0; }         /* the screen is not up */
        if (n) memcpy(v2, v, 64000);
        for (i = 0; i < n; i++) for (y = near_(at[i].cy) - 24; y < near_(at[i].cy) + 25; y++) for (x = near_(at[i].cx) - 50; x < near_(at[i].cx) + 50; x++) {
            if (x < 0 || x >= 320 || y < 0 || y >= 200) continue;
            j = y * 320 + x;
            if (!corner) { if (v[j] != pads_back[j]) { int c = v[j] * 3, m = vga_dac[c] > vga_dac[c + 1] ? vga_dac[c] : vga_dac[c + 1]; if (vga_dac[c + 2] > m) m = vga_dac[c + 2]; if (m > light) light = m; v2[j] = pads_back[j]; } }
            else if (x >= 259 && x < 319 && y < 22) { int c = v[j] * 3, m = vga_dac[c] > vga_dac[c + 1] ? vga_dac[c] : vga_dac[c + 1]; if (m > light) light = m; r = 43 - y; v2[j] = v[r * 320 + x]; }   /* the stands go on behind */
        }
        if (n) {
            const char *what; if (!picture(out, v2)) { read_pal(); for (y = 0; y < ENH_H; y++) for (x = 0; x < 320; x++) out[y * 320 + x] = now_pal[v2[y / 6 * 320 + x]]; }
            what = enhance_what; light = light * 256 / 50; if (light > 256) light = 256;
            for (i = 0; i < n; i++) {
                int aw, ah; const uint8_t *a; if (enhance_pads == 2) { a = saturn_art[at[i].colour - 1]; aw = a[0] | a[1] << 8; ah = a[2] | a[3] << 8; a += 4; } else a = pad_art(at[i].k, &aw, &ah);
                pad_draw(out, a, aw, ah, enhance_pads == 2 ? at[i].w * 9 / 8 : at[i].w, at[i].cx, at[i].cy < 16 ? 16 : at[i].cy, at[i].colour, light); }
            enhance_what = what; return 1;
        }
    }
    return picture(out, v);
}

void enhance_init(const char *dir, const char *data_dir) {
    int i, n = 0; ready = 1; snprintf(music_snd, sizeof music_snd, "%s/SOUND/MUSIC.SND", data_dir);
    snprintf(sdir, sizeof sdir, "%s/saturn", dir); snprintf(pdir, sizeof pdir, "%s/psx", dir);
    if (!have(sdir, "data/AAAAAADF")) sdir[0] = 0;
    if (!have(pdir, "pic/TOONWIN")) pdir[0] = 0;
    fprintf(stderr, "[better] Saturn content: %s, PlayStation content: %s\n", sdir[0] ? "yes" : "no", pdir[0] ? "yes" : "no");
    { uint32_t *back = load_sat("p:TITLE0"); main_menu_init(data_dir, back ? back : load_sat("s:DE")); }
    costumes_init(dir); if (!sdir[0] && !pdir[0]) return;
    rooms_init(); pads_init(data_dir); courts_init(pdir, sdir); sprites_init(sdir); sprites_init(pdir); letters_init(pdir);
    for (i = 0; i < NSCR; i++) if (!load_screen(&scr[i], data_dir)) scr[i].px = NULL; else n++;
    for (i = 0; i < NCARD; i++) if (!load_card(&card[i])) card[i].px = NULL; else n++;
    trophy_px = load_sat("p:TROPHYBG");
    if ((loading_px = load_sat("p:LOADING"))) for (i = 0; i < 320 * 240; i++) loading_px[i] |= 0xff000000u;
    on = 1;
    fprintf(stderr, "[better] %d pictures\n", n);
}
