/* The menus and mini-games draw every picture with 0x1bc1c (unpack picture `frame`, from 1, of video `set`) and
 * 0x231c8 (put it at x, y), once for all of them each time round, starting with 0x2d990. sprites.inc says which
 * Saturn picture is which; here what was drawn is noted, and painted again in the console's colours on the picture
 * shown. The game itself sees nothing of it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "recomp_sj.h"
#include "consoles.h"
#include "enhance.h"
#include "match.h"
#include "sprites.h"

/* ------------------------------------------------------------------ the consoles' pictures */
#define MOST_GROUPS 256
#define PALETTE     768

static struct Group {
    char name[3];
    int palettes, pictures;
    const uint8_t *palette;
    const uint8_t **picture; /* each: width, height, pixels */
} groups[MOST_GROUPS];

static int n_groups;
int sprites_there;

/* pic/SPRITES (tools/saturn.py, tools/psx.py): for each group its name, how many palettes and pictures, the palettes
 * (256 colours of 3), then the pictures. */
void sprites_init(const char *dir) {
    char path[800];
    long at = 0, size = 0;
    uint8_t *pack;
    if (!dir[0]) return;
    snprintf(path, sizeof path, "%s/pic/SPRITES", dir);
    if (!(pack = load_file(path, &size))) return;
    while (at + 6 <= size && n_groups < MOST_GROUPS) {
        const uint8_t *b = pack + at;
        struct Group *g = &groups[n_groups];
        int i;
        memcpy(g->name, b, 2);
        g->palettes = b[2];
        g->pictures = (int)le16(b + 4);
        g->palette = b + 6;
        at += 6 + (long)PALETTE * g->palettes;
        if (at > size || !(g->picture = calloc((size_t)g->pictures + 1, sizeof *g->picture))) break;
        for (i = 0; i < g->pictures && at + 4 <= size; i++) {
            g->picture[i] = pack + at;
            at += 4 + (long)(le16(pack + at) * le16(pack + at + 2));
        }
        if (i < g->pictures || at > size) break;
        n_groups++;
    }
    sprites_there = n_groups > 0;
    fprintf(stderr, "[better] %d sets of small pictures\n", n_groups);
}

static Sprite picture(const char *name, int number, int palette) {
    Sprite s = {0};
    int i;
    for (i = 0; i < n_groups; i++) {
        const struct Group *g = &groups[i];
        const uint8_t *p;
        if (strncmp(g->name, name, 2)) continue;
        if (number < 0 || number >= g->pictures || palette >= g->palettes) break;
        p = g->picture[number];
        s.w = (int)le16(p);
        s.h = (int)le16(p + 2);
        s.px = p + 4;
        s.palette = g->palette + PALETTE * palette;
        break;
    }
    return s;
}

Sprite sprites_named(const char *name, int number) { return picture(name, number, 0); }

/* ------------------------------------------------------------------ which is which */
struct Twin {
    uint8_t file, set;
    uint16_t frame;
    char sat[3];
    uint8_t pal;
    uint16_t number;
    int8_t dx, dy;
};

#include "board.inc"   /* board[]: the PlayStation's, for the player selection's stats board */
#include "sprites.inc" /* twin[], sorted by the first three */

static Sprite board_twin(int set, int frame) {
    size_t i;
    for (i = 0; i < sizeof board / sizeof *board; i++)
        if (board[i].set == set && board[i].frame == frame) {
            const char name[3] = {'q', (char)('a' + board[i].which)};
            Sprite s = picture(name, board[i].number, 0);
            s.dx = board[i].dx;
            s.dy = board[i].dy;
            return s;
        }
    return (Sprite){0};
}

static int compare(const void *key, const void *item) {
    const struct Twin *a = key, *b = item;
    if (a->file != b->file) return a->file - b->file;
    if (a->set != b->set) return a->set - b->set;
    return a->frame - b->frame;
}

Sprite sprites_twin(int file, int set, int frame) {
    const struct Twin key = {(uint8_t)file, (uint8_t)set, (uint16_t)frame};
    const struct Twin *t;
    Sprite s = {0};
    if (file == FILE_FLUFF && (set == 2 || set == 3)) s = board_twin(set, frame);
    if (s.px || !(t = bsearch(&key, twin, sizeof twin / sizeof *twin, sizeof *twin, compare))) return s;
    s = picture(t->sat, t->number, t->pal);
    s.dx = t->dx;
    s.dy = t->dy;
    return s;
}

/* ------------------------------------------------------------------ what the game drew */
static DrawnList lists[2];
static int now;
static int file = -1, set = -1, frame; /* chosen last */

const DrawnList *sprites_drawn(int back) { return &lists[now ^ back]; }

int drawn_is(const Drawn *d, int of_file, int of_set) { return d->file == of_file && d->set == of_set; }

void sprites_file(const char *path) {
    static const char *const names[] = {"fluff.csf", "tune.csf", "hall.csf", "tourn.csf", "main.csf", "shootout.csf"};
    int i;
    for (i = 0; i < (int)(sizeof names / sizeof *names); i++)
        if (same_ending(path, names[i])) {
            file = i;
            wide.there = 0; /* what was on the screen of a match is over */
        }
    race_file(path);
}

void F_0002d990(void) {
    if (RD32(R(4)) == G(0x73e14u)) locker_begins();
    now ^= 1;
    lists[now].n = 0;
    F_0002d990_orig();
}

void F_0001bc1c(void) {
    set = (int)(R(2) & 0xffff);
    frame = (int)(R(0) & 0xffff) - 1;
    F_0001bc1c_orig();
}

int chosen_video(uint32_t row, int videos, int *video_frame) {
    const uint32_t chosen = RD32(R(4) + 8);
    int i;
    for (i = 0; chosen && i < videos; i++)
        if (chosen == RD32(row + 4u * (uint32_t)i)) {
            *video_frame = (int)RD32(R(4) + 4) - 1;
            return i;
        }
    return -1;
}

void F_0002a1f0(void) {
    furniture_chosen();
    locker_chosen();
    F_0002a1f0_orig();
}

static void note(uint32_t e, int x, int y) { /* e: width, height, 0, address of the pixels, 320 to a line */
    DrawnList *list = &lists[now];
    Drawn *d = &list->all[list->n];
    uint32_t px;
    int w, h, line;
    if (file < 0 || set < 0 || list->n == MOST_DRAWN || e <= 0x1000 || e >= MEM_SIZE - 16) return;
    w = (int)RD16(e);
    h = (int)RD16(e + 2);
    px = RD32(e + 8);
    if (w <= 0 || h <= 0 || w > SCREEN_W || h > SCREEN_H || px <= 0x1000 || px >= MEM_SIZE - SCREEN_PIXELS) return;
    if (d->room < w * h) {
        free(d->px);
        d->px = malloc((size_t)(w * h));
        d->room = d->px ? w * h : 0;
        if (!d->px) return;
    }
    d->file = file;
    d->set = set;
    d->frame = frame;
    d->x = x;
    d->y = y;
    d->w = w;
    d->h = h;
    for (line = 0; line < h; line++) memcpy(d->px + line * w, M + px + (uint32_t)(line * SCREEN_W), (size_t)w);
    list->n++;
}

void F_000231c8(void) {
    note(R(0), (int32_t)R(2), (int32_t)R(3));
    F_000231c8_orig();
}

/* ------------------------------------------------------------------ is it on the screen? */
#define SHOWN 300 /* of 1000 */

static Sprite twin_of(const Drawn *d) { return sprites_twin(d->file, d->set, d->frame); }

static int agrees(const DrawnList *list, const uint8_t *screen) { /* of 1000 */
    int n = 0, all = 0, i, x, y;
    for (i = 0; i < list->n; i++) {
        const Drawn *d = &list->all[i];
        if (!twin_of(d).px && !is_figure(d)) continue;
        for (y = 1; y < d->h; y += 3)
            for (x = y % 5; x < d->w; x += 5) {
                const int X = d->x + x, Y = d->y + y;
                const uint8_t c = d->px[y * d->w + x];
                if (!c || !ON_SCREEN(X, Y)) continue;
                all++;
                n += screen[Y * SCREEN_W + X] == c;
            }
    }
    return all ? n * 1000 / all : 0;
}

static const DrawnList *shown(const uint8_t *screen) {
    const DrawnList *last = sprites_drawn(0), *before = sprites_drawn(1);
    const int a = agrees(last, screen), b = agrees(before, screen);
    if (a < SHOWN && b < SHOWN) return NULL;
    return b > a ? before : last;
}

int sprites_seen(const uint8_t *screen) { return shown(screen) != NULL; }

/* Most of it is what the screen shows, not covered. */
static int is_shown(const Drawn *d, const uint8_t *screen) {
    int all = 0, same = 0, x, y;
    for (y = 0; y < d->h; y++)
        for (x = 0; x < d->w; x++) {
            const int X = d->x + x, Y = d->y + y;
            const uint8_t c = d->px[y * d->w + x];
            if (!c || !ON_SCREEN(X, Y)) continue;
            all++;
            same += screen[Y * SCREEN_W + X] == c;
        }
    return same * 10 > all * 6;
}

/* ------------------------------------------------------------------ painting */
/* What each pixel of the screen is, after all that was drawn, in its order. */
typedef struct {
    enum { NOTHING, DOS, OVER_DOS, BESIDE_DOS } kind; /* the last two: the console's pixel */

    uint8_t dos, owner;
    uint32_t rgb;
} Pixel;

static Pixel pixels[SCREEN_PIXELS];
static uint8_t shade[SCREEN_PIXELS];

static uint8_t pixel_at(const Sprite *s, int x, int y) { /* 0 = outside, or empty */
    return s->px && x >= 0 && x < s->w && y >= 0 && y < s->h ? s->px[y * s->w + x] : 0;
}

static uint8_t drawn_at(const Drawn *d, int x, int y) {
    return x >= 0 && x < d->w && y >= 0 && y < d->h ? d->px[y * d->w + x] : 0;
}

static void lay_dos_pixels(const Canvas *c, const Drawn *d, const Sprite *s, int owner, Brightness *light) {
    int x, y;
    for (y = 0; y < d->h; y++)
        for (x = 0; x < d->w; x++) {
            const int X = d->x + x, Y = d->y + y, at = Y * SCREEN_W + X;
            const uint8_t dos = d->px[y * d->w + x], own = pixel_at(s, x - s->dx, y - s->dy);
            if (!dos || !ON_SCREEN(X, Y)) continue;
            shade[at] = 0;
            pixels[at].kind = own ? OVER_DOS : DOS;
            pixels[at].dos = dos;
            pixels[at].owner = (uint8_t)owner;
            if (!own) continue;
            pixels[at].rgb = canvas_colour(s->palette, own);
            brightness_add(light, c->palette[dos], pixels[at].rgb);
        }
}

static void lay_pixels_beside(const Drawn *d, const Sprite *s, int owner) {
    int x, y;
    for (y = 0; y < s->h; y++)
        for (x = 0; x < s->w; x++) {
            const int X = d->x + s->dx + x, Y = d->y + s->dy + y, at = Y * SCREEN_W + X;
            const uint8_t own = s->px[y * s->w + x];
            if (!own || !ON_SCREEN(X, Y) || drawn_at(d, x + s->dx, y + s->dy)) continue;
            pixels[at].kind = BESIDE_DOS;
            pixels[at].owner = (uint8_t)owner;
            pixels[at].rgb = canvas_colour(s->palette, own);
        }
}

/* The curtain of the Hall of Hijinx: 320 x 136 of the Saturn's 240 lines, where DOS has 116 of its 200. */
static void paint_curtain(const Canvas *c, const Drawn *d) {
    const Sprite s = sprites_named(curtain_set, 0);
    const int rows = SCREEN_H * c->per_line;
    Brightness bright = {0, 0};
    int light, x, y;
    if (!s.px || s.w != SCREEN_W || d->w != SCREEN_W || d->x || d->y) return;
    for (y = 0; y < d->h; y++)
        for (x = 0; x < SCREEN_W; x += 3) {
            const uint8_t dos = d->px[y * SCREEN_W + x], own = pixel_at(&s, x, y * CONSOLE_H / SCREEN_H);
            if (dos && own) brightness_add(&bright, c->palette[dos], canvas_colour(s.palette, own));
        }
    light = brightness_light(&bright, 200);
    for (y = 0; y < d->h * c->per_line; y++)
        for (x = 0; x < SCREEN_W; x++) {
            const int line = y / c->per_line, at = line * SCREEN_W + x;
            const uint8_t dos = d->px[at], own = pixel_at(&s, x, y * CONSOLE_H / rows);
            uint32_t rgb;
            if (!dos || c->screen[at] != dos) continue; /* no curtain, or something in front of it */
            if (own)
                rgb = canvas_colour(s.palette, own);
            else if (!enhance_pixel("HALL", x, line, &rgb))
                continue;
            c->out[y * c->w + x] = canvas_dim(rgb, light);
        }
}

static int is_curtain(const Drawn *d) { return drawn_is(d, FILE_HALL, 8); }

void sprites_paint(const Canvas *c) {
    static int light[MOST_DRAWN]; /* 0 = not to be painted */
    const DrawnList *list = shown(c->screen);
    int i, at, row;
    if (!list) return;
    memset(pixels, 0, sizeof pixels);
    memset(shade, 0, sizeof shade);
    for (i = 0; i < list->n; i++) {
        const Drawn *d = &list->all[i];
        const int seen = is_shown(d, c->screen);
        Sprite s = twin_of(d);
        Brightness bright = {0, 0};
        if (is_curtain(d)) paint_curtain(c, d);
        if (is_figure(d)) { /* it stays as it is */
            if (seen) add_player_shadow(shade, d, &s);
            s.px = NULL;
        }
        lay_dos_pixels(c, d, &s, i, &bright);
        light[i] = s.px && seen ? brightness_light(&bright, 200) : 0;
        if (light[i]) lay_pixels_beside(d, &s, i);
    }
    for (at = 0; at < SCREEN_PIXELS; at++) {
        const Pixel *p = &pixels[at];
        if (p->kind < OVER_DOS || !light[p->owner] || (p->kind == OVER_DOS && c->screen[at] != p->dos)) continue;
        canvas_put(c, at, canvas_dim(p->rgb, light[p->owner]));
    }
    for (at = 0; at < SCREEN_PIXELS; at++)
        if (shade[at])
            for (row = 0; row < c->per_line; row++) {
                uint32_t *o = c->out + (at / SCREEN_W * c->per_line + row) * c->w + at % SCREEN_W;
                *o = canvas_shadow(*o);
            }
}
