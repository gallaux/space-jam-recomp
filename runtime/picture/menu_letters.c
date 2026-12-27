/* The PlayStation's lettering in the menus. letters.inc: which word is where. The DOS one is taken out by filling in
 * from both sides, then the word is written with the PlayStation's letters, no wider than the DOS one was. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "consoles.h"
#include "sprites.h"

#include "letters.inc" /* word[] */
#define WORDS    (int)(sizeof word / sizeof *word)
#define MENU_SET 26 /* of FLUFF: the pictures that have words */

enum { YELLOW, ORANGE, ORANGE_BUTTON, RED_BUTTON }; /* word[].look */

#define BUTTONS 6  /* whole words of the PlayStation's, "#0" to "#5" */
#define LETTERS 96 /* from the space on, in each of two fonts */

int letters_on;
static int there;

static struct {
    int w, h;
    const uint8_t *px; /* red, green, blue, alpha */
} glyphs[BUTTONS + 2 * LETTERS];

void letters_init(const char *dir) {
    char path[800];
    long size = 0, at = 0;
    const uint8_t *data;
    int i;
    if (!dir[0]) return;
    snprintf(path, sizeof path, "%s/pic/LETTERS", dir);
    if (!(data = load_file(path, &size))) return;
    for (i = 0; i < BUTTONS + 2 * LETTERS; i++) {
        if (at + 4 > size) return;
        glyphs[i].w = (int)le16(data + at);
        glyphs[i].h = (int)le16(data + at + 2);
        glyphs[i].px = data + at + 4;
        at += 4 + 4L * glyphs[i].w * glyphs[i].h;
        if (at > size) return;
    }
    there = 1;
}

/* ------------------------------------------------------------------ are they on the screen? */
static int has_word(const Drawn *d, int w) { return drawn_is(d, FILE_FLUFF, MENU_SET) && word[w].frame == d->frame; }

static int word_pixels(const Drawn *d, int w, const uint8_t *screen) { /* that the screen shows */
    int n = 0, x, y;
    for (y = word[w].y; y < word[w].y + word[w].h && y < d->h; y++)
        for (x = word[w].x; x < word[w].x + word[w].w && x < d->w; x++) {
            const int X = d->x + x, Y = d->y + y;
            const uint8_t c = d->px[y * d->w + x];
            n += c && ON_SCREEN(X, Y) && screen[Y * 320 + X] == c;
        }
    return n;
}

static int all_word_pixels(const DrawnList *list, const uint8_t *screen) {
    int n = 0, i, w;
    for (i = 0; i < list->n; i++)
        for (w = 0; w < WORDS; w++)
            if (has_word(&list->all[i], w)) n += word_pixels(&list->all[i], w, screen);
    return n;
}

static const DrawnList *shown(const uint8_t *screen) {
    enum { LEAST = 40 };

    const DrawnList *last = sprites_drawn(0), *before = sprites_drawn(1);
    int a, b;
    if (!there || !letters_on) return NULL;
    a = all_word_pixels(last, screen);
    b = all_word_pixels(before, screen);
    if (a < LEAST && b < LEAST) return NULL;
    return a >= b ? last : before;
}

int letters_seen(const uint8_t *screen) { return shown(screen) != NULL; }

/* ------------------------------------------------------------------ the word as one picture */
#define ART_W    256
#define ART_H    64
#define ART_LINE (4 * ART_W)
#define TALLEST  24
#define SPACE    5

typedef struct {
    int w, h;
    uint8_t px[ART_H * ART_LINE]; /* red, green, blue, alpha */
} Art;

static void copy_glyph(Art *art, int glyph, int x, int y) {
    const int bytes = 4 * glyphs[glyph].w;
    int line;
    for (line = 0; line < glyphs[glyph].h; line++)
        memcpy(art->px + (y + line) * ART_LINE + 4 * x, glyphs[glyph].px + line * bytes, (size_t)bytes);
}

static void scale_colours(Art *art, int r, int g, int b, int of) {
    int x, y;
    for (y = 0; y < art->h; y++)
        for (x = 0; x < art->w; x++) {
            uint8_t *c = art->px + y * ART_LINE + 4 * x;
            const int to[3] = {c[0] * r / of, c[1] * g / of, c[2] * b / of};
            int i;
            for (i = 0; i < 3; i++) c[i] = (uint8_t)(to[i] > 255 ? 255 : to[i]);
        }
}

static int is_whole_word(const char *text) { return *text == '#'; }

static int compose(const char *text, int look, Art *art) { /* 0: it does not fit */
    const int font = BUTTONS + (look == YELLOW ? 0 : LETTERS);
    const char *t;
    if (is_whole_word(text)) {
        const int button = text[1] - '0';
        art->w = glyphs[button].w;
        art->h = glyphs[button].h;
        copy_glyph(art, button, 0, 0);
        if (look == RED_BUTTON) scale_colours(art, 3, 3, 3, 2); /* our buttons are darker than the PlayStation's */
        return art->w > 0;
    }
    art->w = art->h = 0;
    for (t = text; *t; t++)
        if (glyphs[font + *t - ' '].h > art->h) art->h = glyphs[font + *t - ' '].h;
    if (art->h > TALLEST) return 0;
    memset(art->px, 0, TALLEST * ART_LINE);
    for (t = text; *t; t++) {
        const int glyph = font + *t - ' ', w = glyphs[glyph].w;
        if (*t == ' ' || !w) {
            art->w += SPACE;
            continue;
        }
        if (art->w + w > ART_W) return 0;
        copy_glyph(art, glyph, art->w, art->h - glyphs[glyph].h);
        art->w += w;
        if (*t == 'P') art->w -= 5; /* it is stored with a gap */
    }
    if (look == RED_BUTTON) scale_colours(art, 160, 30, 0, 255);
    return art->w > 0;
}

/* ------------------------------------------------------------------ painting */
#define NOBODY 255

static uint8_t owner[64000]; /* which picture of the list each pixel of the screen is, the one in front */

static void find_owners(const DrawnList *list) {
    int i, x, y;
    memset(owner, NOBODY, sizeof owner);
    for (i = 0; i < list->n; i++) {
        const Drawn *d = &list->all[i];
        for (y = 0; y < d->h; y++)
            for (x = 0; x < d->w; x++)
                if (d->px[y * d->w + x] && ON_SCREEN(d->x + x, d->y + y))
                    owner[(d->y + y) * 320 + d->x + x] = (uint8_t)i;
    }
}

/* What lies in front of picture i is not to be touched. */
static int is_free(int at, int i) { return owner[at] == NOBODY || owner[at] <= i; }

static int is_yellow(uint32_t rgb, int by) {
    const int r = (int)(rgb >> 16 & 255), g = (int)(rgb >> 8 & 255), b = (int)(rgb & 255);
    return r > b + by && r * 10 >= g * 9;
}

/* The colour of the DOS picture there if it is one of its letters'; 0 = not. */
static int letter_at(const Canvas *c, const Drawn *d, int x, int y, int by) {
    const int u = x - d->x, v = y - d->y;
    const int dos = u >= 0 && v >= 0 && u < d->w && v < d->h ? d->px[v * d->w + u] : 0;
    return dos && is_yellow(c->palette[dos], by) ? dos : 0;
}

/* One word: where it is on the screen. */
typedef struct {
    const Canvas *canvas;
    const Drawn *d;
    int i, w; /* its picture in the list, its number */
    int x, y;
    int light; /* of 256, faded */
} Place;

/* 0: the screen does not show it (any more). */
static int find_light(Place *p) {
    int all = 0, same = 0, light, x, y;
    long sum = 0;
    for (y = p->y; y < p->y + word[p->w].h; y++)
        for (x = p->x; x < p->x + word[p->w].w; x++) {
            const int at = y * 320 + x, dos = ON_SCREEN(x, y) ? letter_at(p->canvas, p->d, x, y, 0) : 0;
            if (!dos) continue;
            all++;
            if (owner[at] != p->i || p->canvas->screen[at] != dos) continue;
            same++;
            sum += canvas_bright(p->canvas->palette[dos]) / 9;
        }
    if (!all || same * 10 < all * 6) return 0;
    light = (int)((int64_t)sum * 256 / same / word[p->w].light);
    p->light = light > 200 ? 256 : light;
    return 1;
}

static uint32_t between(uint32_t a, uint32_t b, int part) { /* part: of 256 */
    uint32_t rgb = 0xff000000u;
    int shift;
    for (shift = 0; shift < 24; shift += 8)
        rgb |= ((a >> shift & 255) * (uint32_t)(256 - part) + (b >> shift & 255) * (uint32_t)part) >> 8 << shift;
    return rgb;
}

/* The letters and what is around them, one pixel, filled in with the colours to the left and right. */
static void take_out(const Place *p) {
    static uint8_t gone[64000];
    const Canvas *c = p->canvas;
    const int right = p->x + word[p->w].w, bottom = p->y + word[p->w].h;
    int x, y, i, j, row;
    memset(gone, 0, sizeof gone);
    for (y = p->y - 1; y <= bottom + 3; y++)
        for (x = p->x - 1; x <= right; x++) {
            if (x < 1 || x >= 319 || y < 1 || y >= 199 || owner[y * 320 + x] != p->i) continue;
            if (!letter_at(c, p->d, x, y, 20 * p->light / 256)) continue;
            for (j = y - 1; j <= y + 1; j++)
                for (i = x - 1; i <= x + 1; i++)
                    if (is_free(j * 320 + i, p->i)) gone[j * 320 + i] = 1;
        }
    for (y = p->y < 2 ? 0 : p->y - 2; y < bottom + 6 && y < 200; y++)
        for (x = p->x < 3 ? 1 : p->x - 2; x < 319 && x < right + 2; x++) {
            int end = x;
            while (end < 319 && gone[y * 320 + end]) end++;
            if (end == x) continue;
            for (row = 0; row < c->per_line; row++) {
                uint32_t *o = c->out + (y * c->per_line + row) * c->w;
                const uint32_t before = o[x - 1], after = o[end];
                for (i = x; i < end; i++) o[i] = between(before, after, (i - x + 1) * 256 / (end - x + 1));
            }
            x = end;
        }
}

/* Pixels from..to of a line of the art, over the picture. */
static void blend(uint32_t *o, const uint8_t *line, int from, int to, int light) {
    const uint32_t all = (uint32_t)(to - from);
    uint32_t sum[3] = {0}, filled = 0, rgb = 0xff000000u;
    int x, k;
    for (x = from; x < to; x++) {
        const uint8_t *c = line + 4 * x;
        if (!c[3]) continue;
        for (k = 0; k < 3; k++) sum[k] += c[k];
        filled++;
    }
    if (!filled) return;
    for (k = 0; k < 3; k++) {
        const int shift = 16 - 8 * k;
        rgb |= ((sum[k] * (uint32_t)light >> 8) + (all - filled) * (*o >> shift & 255)) / all << shift;
    }
    *o = rgb;
}

static void write(const Place *p, const Art *art) {
    const Canvas *c = p->canvas;
    const int word_w = word[p->w].w, word_h = word[p->w].h;
    int w = art->w, h = art->h * c->per_line * SCREEN_H / CONSOLE_H, left, top, x, y;
    if (!is_whole_word(word[p->w].text)) {
        if (w > word_w + 4 && word_w > 12) w = word_w + 4;
        if (h > (word_h + 2) * c->per_line) h = (word_h + 2) * c->per_line;
    }
    left = p->x + (word_w - w) / 2;
    top = p->y * c->per_line + (word_h * c->per_line - h) / 2;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            const int X = left + x, Y = top + y, from = x * art->w / w, to = (x + 1) * art->w / w;
            if (Y < 0 || !ON_SCREEN(X, Y / c->per_line) || !is_free(Y / c->per_line * 320 + X, p->i)) continue;
            blend(c->out + Y * c->w + X, art->px + y * art->h / h * ART_LINE, from, to > from ? to : from + 1,
                  p->light);
        }
}

void letters_paint(const Canvas *c) {
    static Art art;
    const DrawnList *list = shown(c->screen);
    int writing, i, w;
    if (!list) return;
    find_owners(list);
    for (writing = 0; writing < 2; writing++) /* all are taken out, then all written */
        for (i = 0; i < list->n; i++)
            for (w = 0; w < WORDS; w++) {
                const Drawn *d = &list->all[i];
                Place p = {c, d, i, w, d->x + word[w].x, d->y + word[w].y, 0};
                if (!has_word(d, w) || !find_light(&p) || !compose(word[w].text, word[w].look, &art)) continue;
                if (writing)
                    write(&p, &art);
                else
                    take_out(&p);
            }
}
