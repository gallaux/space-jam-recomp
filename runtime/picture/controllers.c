/* The controllers on Select Team and in the corner of the player selection. The DOS game shows Saturn ones. The
 * PlayStation version has its own; the game goes on moving its Saturn ones underneath, and here they are taken out of
 * the picture and the others put in their places. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "consoles.h"
#include "enhance.h"
#include "sprites.h"

int enhance_pads;

typedef struct {
    int w, h;
    const uint8_t *px; /* red, green, blue, alpha; alpha TAG = in the colour of the player */
} Art;

#define TAG 254

static Art psx_art[2];    /* large, small (tools/psx.py) */
static Art saturn_art[4]; /* 1P to 4P (tools/saturn.py) */
static int have_psx, have_saturn;
static uint8_t *bare; /* Select Team without them */

/* A file of such pictures: width and height, 16 bits each, then the pixels. */
static int load_art_file(const char *dir, Art *art, int n) {
    char path[700];
    long size = 0, at = 0;
    uint8_t *data;
    int i;
    if (!dir[0]) return 0;
    snprintf(path, sizeof path, "%s/pic/PADS", dir);
    if (!(data = load_file(path, &size))) return 0;
    for (i = 0; i < n && at + 4 <= size; i++) {
        art[i].w = (int)le16(data + at);
        art[i].h = (int)le16(data + at + 2);
        art[i].px = data + at + 4;
        at += 4 + 4L * art[i].w * art[i].h;
    }
    if (i == n && at == size) return 1;
    free(data);
    return 0;
}

void controllers_init(const char *data_dir) {
    have_saturn = load_art_file(saturn_dir, saturn_art, 4);
    have_psx = load_art_file(psx_dir, psx_art, 2);
    bare = load_art(data_dir, "MNUBG129", NULL);
}

int controllers_wanted(void) {
    return bare && ((enhance_pads == PADS_PSX && have_psx) || (enhance_pads == PADS_SATURN && have_saturn));
}

/* ------------------------------------------------------------------ where the game has them */
/* Its pictures come in four sizes for one to four players, 4 the largest, and a small one for the corner, 0. */
static const struct {
    int width;             /* ours there */
    double middle, centre; /* of the game's, from its corner */
} sizes[5] = {{52, 0, 0}, {52, 32, 36.5}, {64, 33, 33.5}, {78, 38.5, 31.5}, {92, 40, 32}};

typedef struct {
    int which; /* of pad_picture */
    int size, colour;
    double x, y; /* its middle */
} Place;

static Place places[PAD_PICTURES];
static int n_places, in_corner, light; /* light: how far the game has faded them, of 256 */

static int nearest(double a) { return (int)(a + 0.5); }

static int in_memory(uint32_t a) { return a >= 0x1000 && a <= MEM_SIZE - 0x100; }

static int find_place(int which, Place *place) {
    const PadPicture *p = &pad_picture[which];
    uint32_t animation, object;
    int x, y, size;
    if (!p->colour || p->slot < 0) return 0;
    animation = RD32(G(0x14fa70u) + 4 * (uint32_t)p->slot);
    if (!in_memory(animation)) return 0;
    if ((int16_t)RD16(animation + 6) != p->set || (int16_t)RD16(animation + 8) != p->number) return 0; /* over */
    object = RD32(animation + 0x3e);
    if (!in_memory(object)) return 0;
    x = (int16_t)RD16(object + 14);
    y = (int16_t)RD16(object + 16);
    if (y >= SCREEN_H) return 0;
    size = p->set == PADS_CORNER_SET ? 0 : p->number >> 2;
    *place = (Place){which, size, p->colour, x + sizes[size].middle, y + sizes[size].centre};
    return 1;
}

/* The game moves one a frame before the picture shows it: until then it stays where it was. */
static void wait_for_screen(Place *place, const uint8_t *screen) {
    static struct {
        double x, y;
    } shown[PAD_PICTURES];

    double *was_x = &shown[place->which].x, *was_y = &shown[place->which].y;
    int all = 0, drawn = 0, x, y;
    if (*was_x == place->x && *was_y == place->y) return;
    for (y = nearest(place->y) - 8; y < nearest(place->y) + 8; y++)
        for (x = nearest(place->x) - 14; x < nearest(place->x) + 14; x++) {
            if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H) continue;
            all++;
            drawn += screen[y * SCREEN_W + x] != bare[y * SCREEN_W + x];
        }
    if (*was_x && all && drawn * 2 < all) {
        place->x = *was_x;
        place->y = *was_y;
    } else {
        *was_x = place->x;
        *was_y = place->y;
    }
}

static int select_team_is_up(const uint8_t *screen) {
    int same = 0, i;
    for (i = 0; i < SCREEN_PIXELS; i += 61) same += screen[i] == bare[i];
    return same >= SCREEN_PIXELS / 61 * 6 / 10;
}

/* ------------------------------------------------------------------ taking them off */
static int brightest(uint8_t colour) {
    const uint8_t *c = vga_dac + 3 * colour;
    int most = c[0] > c[1] ? c[0] : c[1];
    return c[2] > most ? c[2] : most;
}

static void erase(const Place *place, const uint8_t *screen, uint8_t *without, int *most) {
    enum { LEFT = 259, RIGHT = 319, BOTTOM = 22 }; /* the corner */

    int x, y, top = nearest(place->y) - 24, left = nearest(place->x) - 50;
    for (y = top < 0 ? 0 : top; y < top + 49 && y < SCREEN_H; y++)
        for (x = left < 0 ? 0 : left; x < left + 100 && x < SCREEN_W; x++) {
            const int at = y * SCREEN_W + x;
            if (in_corner ? x < LEFT || x >= RIGHT || y >= BOTTOM : screen[at] == bare[at]) continue;
            if (brightest(screen[at]) > *most) *most = brightest(screen[at]);
            /* in the corner the stands go on behind it: as below, upside down */
            without[at] = in_corner ? screen[(2 * BOTTOM - 1 - y) * SCREEN_W + x] : bare[at];
        }
}

int controllers_lift(const uint8_t *screen, uint8_t *without) {
    int i, most = 0;
    n_places = 0;
    for (i = 0; i < PAD_PICTURES; i++) n_places += find_place(i, &places[n_places]);
    if (!n_places) return 0;
    for (i = 0; i < n_places; i++)
        if (pad_picture[places[i].which].set == 0) wait_for_screen(&places[i], screen);
    in_corner = 1;
    for (i = 0; i < PAD_PICTURES; i++)
        if (pad_picture[i].colour && pad_picture[i].set == 0) in_corner = 0;
    if (!in_corner && !select_team_is_up(screen)) return 0;
    memcpy(without, screen, SCREEN_PIXELS);
    for (i = 0; i < n_places; i++) erase(&places[i], screen, without, &most);
    light = most * 256 / 50;
    if (light > 256) light = 256;
    return 1;
}

/* ------------------------------------------------------------------ putting ours on */
/* The part of the art under one pixel: from l to r and t to b. sum: red, green, blue and what of it is not empty; the
 * result: how much there was. */
static double average(const Art *art, double l, double r, double t, double b, const uint8_t *tag, double sum[4]) {
    double all = 0;
    int x, y, c;
    for (y = (int)t; y < b && y < art->h; y++)
        for (x = (int)l; x < r && x < art->w; x++) {
            const uint8_t *p = art->px + 4 * (y * art->w + x);
            const double part = (fmin(r, x + 1) - fmax(l, x)) * (fmin(b, y + 1) - fmax(t, y));
            all += part;
            if (part <= 0 || !p[3]) continue;
            for (c = 0; c < 3; c++) sum[c] += part * (p[3] == TAG ? tag[c] : p[c]);
            sum[3] += part;
        }
    return all;
}

/* w pixels wide, its middle at x, y of the game's 320 x 200. In whole lines of 240, as the rest of the picture. */
static void put(uint32_t *out, const Art *art, int w, double mx, double my, const uint8_t *tag) {
    const double across = (double)art->w / w, down = across / ENH_PER_CONSOLE_LINE;
    const int h = (int)(art->h / down);
    const int left = (int)(mx - w / 2.0 + 0.5), top = (int)(my * ENH_PER_DOS_LINE - h / 2.0);
    int x, y, c;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            const double l = x * across, t = y / ENH_PER_CONSOLE_LINE * ENH_PER_CONSOLE_LINE * down;
            double sum[4] = {0}, all;
            uint32_t *o, rgb = 0xff000000u;
            if (left + x < 0 || left + x >= ENH_W || top + y < 0 || top + y >= ENH_H) continue;
            all = average(art, l, l + across, t, t + ENH_PER_CONSOLE_LINE * down, tag, sum);
            if (sum[3] <= 0) continue;
            o = out + (top + y) * ENH_W + left + x;
            for (c = 0; c < 3; c++) {
                const int shift = 16 - 8 * c;
                const double behind = (all - sum[3]) * (*o >> shift & 255);
                rgb |= (uint32_t)((sum[c] * light / 256 + behind) / all) << shift;
            }
            *o = rgb;
        }
}

void controllers_put(uint32_t *out) {
    int i;
    for (i = 0; i < n_places; i++) {
        const Place *p = &places[i];
        const int saturn = enhance_pads == PADS_SATURN, w = sizes[p->size].width;
        put(out, saturn ? &saturn_art[p->colour - 1] : &psx_art[p->size < 2], saturn ? w * 9 / 8 : w, p->x,
            p->y < 16 ? 16 : p->y, player_colour[p->colour]);
    }
}
