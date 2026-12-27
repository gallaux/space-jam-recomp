/* The DOS game's backgrounds are the consoles' paintings reduced to 256 colours and 200 lines. Where the screen
 * still shows an untouched background pixel, show the original; anything the game drew on top stays. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "consoles.h"
#include "enhance.h"

#define SAMPLES      600
#define ALIKE        350 /* of 1000 samples: this background, with things drawn on it */
#define STAY_WITH_IT 60  /* that many more for the one of the picture before */
#define COVERS_WIDTH 5   /* a copy of a pixel is judged with its neighbours, not as a single dithered one */

typedef struct {
    const char *art;          /* ART/<art>.BMP of the DOS version */
    const char *best, *other; /* the same painting (load_screen); the consoles share them */
    int first_line;           /* of the console's, where the DOS one was cut out of it; -1 = it was reduced */
    uint8_t *dos, *same;      /* its pixels; 1 = both show the same thing here */
    uint8_t palette[768];
    uint32_t *px;
    int samples;
    uint16_t sample[SAMPLES]; /* places by which it is known */
} Background;

static Background backgrounds[] = {
    {"GMTOURN1", "s:DY", "p:STAND", -1},   {"HALL", "s:EJ", NULL, -1},
    {"LOADSAVE", "s:ED", NULL, -1},        {"MLOSE2", "p:STARLOSS", "s:DS", -1},
    {"MNUBG129", "p:PLCONT", "s:DF", -1},  {"MWIN2", "s:DT", "p:STARWIN", -1},
    {"PLYRBK1", "p:SELECTBG", "s:JR", 40}, {"PSELECT", "p:SELECTBG", "s:JR", -1},
    {"RSTBLU3", "s:GQ", "p:LCK1STAT", -1}, {"RSTPRP3", "s:GR", "p:LCK2STAT", -1},
    {"TR_RSLT", "s:MZ", "p:TRP1STAT", -1}, {"TSN3", "s:DL", "p:TSN", -1},
    {"TLOSE2", "p:TOONLOSS", "s:DU", -1},  {"TWIN2", "p:TOONWIN", "s:DV", -1},
    {"VICTORY", "p:FINAL", "s:DX", -1},    {"TWIN3", "p:GAMESTND", "s:EC", -1},
    {"OPTBKG", "s:DG", NULL, -1},          {"WELCOM1", "s:EB", "p:WELCOME", -1},
};
#define BACKGROUNDS (int)(sizeof backgrounds / sizeof *backgrounds)

static uint32_t rgb_of(const uint8_t *palette, uint8_t c) {
    const uint8_t *p = palette + 3 * c;
    return (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
}

/* How far each pixel is from the console's: of a reduced picture, the nearer of the two lines it stands for. */
static void measure(const Background *b, uint8_t *distance) {
    int x, y;
    for (y = 0; y < SCREEN_H; y++)
        for (x = 0; x < SCREEN_W; x++) {
            const int at = y * SCREEN_W + x, line = b->first_line >= 0 ? y + b->first_line : y * 6 / 5;
            const uint32_t dos = rgb_of(b->palette, b->dos[at]);
            int d = furthest_channel(dos, b->px[line * SCREEN_W + x]);
            if (b->first_line < 0) {
                int below = furthest_channel(dos, b->px[(line + 1) * SCREEN_W + x]);
                if (below < d) d = below;
            }
            distance[at] = (uint8_t)d;
        }
}

/* Do both show the same around here? No lettering or figure that only the console has, nearby. */
static int shows_the_same(const uint8_t *distance, int x, int y) {
    int all = 0, n = 0, far = 0, X, Y;
    for (Y = y - 4; Y <= y + 4; Y++)
        for (X = x - 4; X <= x + 4; X++) {
            int d;
            if (X < 0 || X >= SCREEN_W || Y < 0 || Y >= SCREEN_H) continue;
            d = distance[Y * SCREEN_W + X];
            far += d > 80;
            if (abs(X - x) > COVERS_WIDTH / 2 || abs(Y - y) > COVERS_WIDTH / 2) continue;
            all += d;
            n++;
        }
    return all < 34 * n && far < 5;
}

/* Places anywhere but on the commonest colour. */
static void choose_samples(Background *b) {
    unsigned count[256] = {0};
    int i, commonest = 0;
    for (i = 0; i < SCREEN_PIXELS; i++) count[b->dos[i]]++;
    for (i = 1; i < 256; i++)
        if (count[i] > count[commonest]) commonest = i;
    for (i = 0; i < 40000 && b->samples < SAMPLES; i++) {
        int at = (int)(sample_random() % SCREEN_PIXELS);
        if (b->dos[at] != commonest) b->sample[b->samples++] = (uint16_t)at;
    }
}

static int load_background(Background *b, const char *data_dir) {
    uint8_t *distance = malloc(SCREEN_PIXELS);
    int x, y, same = 0;
    b->dos = load_art(data_dir, b->art, b->palette);
    b->same = malloc(SCREEN_PIXELS);
    if (b->dos && !(b->px = load_screen(b->best))) b->px = load_screen(b->other);
    if (!distance || !b->same || !b->px) {
        free(distance);
        free(b->px);
        b->px = NULL;
        return 0;
    }
    measure(b, distance);
    for (y = 0; y < SCREEN_H; y++)
        for (x = 0; x < SCREEN_W; x++) same += b->same[y * SCREEN_W + x] = (uint8_t)shows_the_same(distance, x, y);
    free(distance);
    choose_samples(b);
    fprintf(stderr, "[better] %s: %d%% of the screen\n", b->art, same * 100 / SCREEN_PIXELS);
    return 1;
}

int enhance_pixel(const char *art, int x, int y, uint32_t *rgb) {
    int i;
    if (!consoles_there() || !enhance_use[USE_PICTURES]) return 0;
    for (i = 0; i < BACKGROUNDS; i++) {
        const Background *b = &backgrounds[i];
        if (strcmp(b->art, art)) continue;
        if (!b->px || !b->same[y * SCREEN_W + x]) return 0;
        *rgb = b->px[y * 6 / 5 * SCREEN_W + x];
        return 1;
    }
    return 0;
}

/* How much the game has faded it, of 256 for each colour. 0: this is not its palette, faded or not. */
static int fade_of(const Background *b, const uint8_t *screen, int light[3]) {
    long whole[3] = {0}, now[3] = {0}, off = 0;
    int i, c;
    for (i = 0; i < b->samples; i++) {
        const uint8_t index = b->dos[b->sample[i]];
        if (screen[b->sample[i]] != index) continue;
        for (c = 0; c < 3; c++) {
            whole[c] += b->palette[index * 3 + c];
            now[c] += palette_now[index] >> (16 - 8 * c) & 255;
        }
    }
    for (c = 0; c < 3; c++) {
        light[c] = whole[c] ? (int)(now[c] * 256 / whole[c]) : 256;
        if (light[c] > 235 && light[c] < 270) light[c] = 256; /* only rounding to 6 bits */
    }
    for (i = 0; i < b->samples; i++) {
        const uint8_t index = b->dos[b->sample[i]];
        if (screen[b->sample[i]] == index)
            off += furthest_channel(palette_now[index], faded(rgb_of(b->palette, index), light));
    }
    return off < 14L * b->samples;
}

static const Background *recognised(const uint8_t *screen, const Background *last) {
    const Background *best = NULL;
    int most = 0, i, k;
    for (i = 0; i < BACKGROUNDS; i++) {
        const Background *b = &backgrounds[i];
        int n = 0;
        if (!b->px) continue;
        for (k = 0; k < b->samples; k++) n += screen[b->sample[k]] == b->dos[b->sample[k]];
        n = n * 1000 / b->samples + (b == last ? STAY_WITH_IT : 0);
        if (n > most) {
            most = n;
            best = b;
        }
    }
    return most >= ALIKE ? best : NULL;
}

int background_picture(uint32_t *out, const uint8_t *screen) {
    static const Background *last;
    const Background *b = recognised(screen, last);
    int light[3], x, y;
    last = b && fade_of(b, screen, light) ? b : NULL;
    if (!last) return 0;
    enhance_what = b->art;
    for (y = 0; y < ENH_H; y++) {
        const int line = y / ENH_PER_DOS_LINE;
        const int there = b->first_line >= 0 ? line + b->first_line : y / ENH_PER_CONSOLE_LINE;
        const uint8_t *now = screen + line * SCREEN_W, *dos = b->dos + line * SCREEN_W;
        const uint8_t *same = b->same + line * SCREEN_W;
        const uint32_t *px = b->px + there * SCREEN_W;
        for (x = 0; x < SCREEN_W; x++)
            *out++ = now[x] == dos[x] && same[x] ? faded(px[x], light) : palette_now[now[x]];
    }
    return 1;
}

/* ------------------------------------------------------------------ title cards
 * Of the mini-games: the DOS game slides in two halves. Once they are in place, show the painted card. */
#define CARD_SAMPLES 500

typedef struct {
    const char *text, *figure;             /* its two halves */
    const char *other_text, *other_figure; /* ... on the other console */
    uint32_t *px;
    int samples;
    uint16_t sample[CARD_SAMPLES];
} Card;

static Card cards[] = {
    {"p:MTROPHYR", "p:MTROPHYL", "s:CR", "s:CS"}, {"p:LK1LEADR", "p:LK1LEADL", "s:DD", "s:CU"},
    {"p:LK2LEADR", "p:LK2LEADL", "s:CV", "s:CW"}, {"p:LOLEADR", "p:LOLEADL", "s:CX", "s:CY"},
    {"p:SAMLEADR", "p:SAMLEADL", "s:CZ", "s:DA"}, {"p:SPLEADR", "p:SPLEADL", "s:DB", "s:DC"},
};
#define CARDS (int)(sizeof cards / sizeof *cards)

static uint32_t *load_halves(const char *text, const char *figure) {
    uint32_t *px = load_screen(text), *over = load_screen(figure);
    int i;
    if (px && over) {
        for (i = 0; i < CONSOLE_PIXELS; i++)
            if (over[i] >> 24) px[i] = over[i];
    } else {
        free(px);
        px = NULL;
    }
    free(over);
    return px;
}

/* The consoles leave pure black out: close such gaps in letters and outlines, between two pixels that are there. */
static void close_gaps(uint32_t *px) {
    enum { WIDEST = 6 };

    uint8_t *there = malloc(CONSOLE_PIXELS);
    int i, x, y, k;
    if (!there) return;
    for (i = 0; i < CONSOLE_PIXELS; i++) there[i] = px[i] >> 24 != 0;
    for (y = 0; y < CONSOLE_H; y++)
        for (x = 0; x < SCREEN_W; x++) {
            const uint8_t *at = there + y * SCREEN_W + x;
            int left = 0, right = 0, above = 0, below = 0;
            if (*at) continue;
            for (k = 1; k <= WIDEST; k++) {
                left |= x >= k && at[-k];
                right |= x + k < SCREEN_W && at[k];
                above |= y >= k && at[-k * SCREEN_W];
                below |= y + k < CONSOLE_H && at[k * SCREEN_W];
            }
            if ((left && right) || (above && below)) px[y * SCREEN_W + x] = 0xff000000u;
        }
    free(there);
}

/* Flat, bright places: not the text, which the DOS version drew again. */
static void choose_card_samples(Card *c) {
    int i, X, Y;
    for (i = 0; i < 100000 && c->samples < CARD_SAMPLES; i++) {
        const int x = 4 + (int)(sample_random() % 312u), y = 6 + (int)(sample_random() % 228u);
        const uint32_t *at = c->px + y * SCREEN_W + x;
        int uneven = 0;
        if (!(*at >> 24) || furthest_channel(*at, 0) < 70) continue;
        for (Y = -3; Y <= 3; Y++)
            for (X = -3; X <= 3; X++) {
                int d = furthest_channel(*at, at[Y * SCREEN_W + X]);
                if (d > uneven) uneven = d;
            }
        if (uneven < 40) c->sample[c->samples++] = (uint16_t)(y * 5 / 6 * SCREEN_W + x);
    }
}

static int load_card(Card *c) {
    c->px = load_halves(c->text, c->figure);
    if (!c->px) c->px = load_halves(c->other_text, c->other_figure);
    if (!c->px) return 0;
    close_gaps(c->px);
    choose_card_samples(c);
    if (c->samples >= CARD_SAMPLES / 5) return 1;
    free(c->px);
    c->px = NULL;
    return 0;
}

static int card_fits(const Card *c, const uint8_t *screen) { /* of 1000 */
    int n = 0, i;
    for (i = 0; i < c->samples; i++) {
        const int at = c->sample[i], line = at / SCREEN_W * 6 / 5;
        n += furthest_channel(palette_now[screen[at]], c->px[line * SCREEN_W + at % SCREEN_W]) < 60;
    }
    return n * 1000 / c->samples;
}

int title_card_picture(uint32_t *out, const uint8_t *screen) {
    static const Card *last;
    const Card *best = NULL;
    int most = 0, second = 0, i, x, y;
    for (i = 0; i < CARDS; i++) {
        int n = cards[i].px ? card_fits(&cards[i], screen) : 0;
        if (n > most) {
            second = most;
            most = n;
            best = &cards[i];
        } else if (n > second)
            second = n;
    }
    if (!best || most < (best == last ? 640 : 690) || second >= 350) {
        last = NULL;
        return 0;
    }
    last = best;
    enhance_what = "card";
    for (y = 0; y < ENH_H; y++) {
        const uint8_t *now = screen + y / ENH_PER_DOS_LINE * SCREEN_W;
        const uint32_t *px = best->px + y / ENH_PER_CONSOLE_LINE * SCREEN_W;
        for (x = 0; x < SCREEN_W; x++) *out++ = px[x] >> 24 ? px[x] : palette_now[now[x]];
    }
    return 1;
}

void backgrounds_init(const char *data_dir) {
    int i, n = 0;
    for (i = 0; i < BACKGROUNDS; i++) n += load_background(&backgrounds[i], data_dir);
    for (i = 0; i < CARDS; i++) n += load_card(&cards[i]);
    fprintf(stderr, "[better] %d pictures\n", n);
}
