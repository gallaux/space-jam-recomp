/* The settings menu's pictures: the television and the ray gun of the game's own options screen (ART/OPTBKG.BMP and
 * SJ.DAT), or a console's where its disc was given. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "consoles.h"
#include "disc_pictures.h"
#include "enhance.h"
#include "menu_paint.h"
#include "rt.h"
#include "sprites.h"

Image menu_gun, menu_board_image;
int menu_board_buttons;

/* ------------------------------------------------------------------ twice as large, slanted edges without steps
 * As Scale2x; colours count as one when they are close. */
static int alike(const uint8_t *a, const uint8_t *b) {
    return abs(a[0] - b[0]) * 3 + abs(a[1] - b[1]) * 4 + abs(a[2] - b[2]) * 2 < 110;
}

static uint8_t *twice_rgb(const uint8_t *s, int w, int h) {
    uint8_t *o = malloc((size_t)(w * h * 12));
    int x, y, k, i;
    if (!o) return NULL;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            const uint8_t *c = s + (y * w + x) * 3, *u = y ? c - 3 * w : c, *d = y < h - 1 ? c + 3 * w : c,
                          *l = x ? c - 3 : c, *r = x < w - 1 ? c + 3 : c,
                          *side[4][2] = {{u, l}, {u, r}, {d, l}, {d, r}},
                          *across[4][2] = {{d, r}, {d, l}, {u, r}, {u, l}};
            for (k = 0; k < 4; k++) {
                uint8_t *q = o + ((y * 2 + k / 2) * w * 2 + x * 2 + k % 2) * 3;
                int cut = alike(side[k][0], side[k][1]) && !alike(side[k][0], c) &&
                          !alike(side[k][0], across[k][0]) && !alike(side[k][1], across[k][1]);
                for (i = 0; i < 3; i++) q[i] = cut ? (uint8_t)((side[k][0][i] + side[k][1][i]) / 2) : c[i];
            }
        }
    return o;
}

/* ------------------------------------------------------------------ the ray gun */
static void take_gun(int w, int h, const uint8_t *px, const uint8_t *palette) { /* as red, green, blue, alpha */
    uint8_t *rgba = malloc((size_t)(w * h * 4));
    int i;
    if (!rgba) return;
    for (i = 0; i < w * h; i++) {
        memcpy(rgba + 4 * i, palette + 3 * px[i], 3);
        rgba[4 * i + 3] = px[i] ? 255 : 0;
    }
    free(menu_gun.px);
    menu_gun = (Image){w, h, rgba};
}

static void load_dos_gun(void) {
    enum { GUN = 32 };

    DiscPicture p;
    if (!disc_picture(GUN, &p)) return;
    take_gun(p.w, p.h, p.px, p.palette);
    free(p.px);
}

/* ------------------------------------------------------------------ the television */
static int red(uint32_t c) { return (int)(c >> 16 & 255); }

static int green(uint32_t c) { return (int)(c >> 8 & 255); }

static int blue(uint32_t c) { return (int)(c & 255); }

static int is_glass(uint32_t c) { return green(c) > red(c) + 12 && green(c) > blue(c) + 6; }

static int is_metal(uint32_t c) {
    int hi = red(c) > green(c) ? red(c) : green(c), lo = red(c) < green(c) ? red(c) : green(c);
    if (blue(c) > hi) hi = blue(c);
    if (blue(c) < lo) lo = blue(c);
    return hi >= 70 && hi - lo <= 14;
}

static uint32_t darker(uint32_t c, int of) { /* of 256; it is written on, so a little darker than it was */
    return 0xff000000u | (uint32_t)(red(c) * of * 185 >> 16) << 16 | (uint32_t)(green(c) * of * 205 >> 16) << 8 |
           (uint32_t)(blue(c) * of * 185 >> 16);
}

/* Half a line of the glass: from where the metal ends, whose shadow falls on it, to the middle. Before that it was
 * the main menu's picture. from, to: the options screen's glass on this line. */
static void fill_glass(uint32_t *line, const uint32_t *options, int from, int to, int step, int near_metal) {
    int x = step > 0 ? from - 5 : to + 5, i;
    for (i = 0; i < 16 && is_metal(line[x]); i++) x += step;
    for (i = 0; step > 0 ? x < 160 : x >= 160; i++, x += step) {
        const int shadow = i == 0 ? 90 : i == 1 ? 170 : 256;
        line[x] = darker(options[x < from ? from : x > to ? to : x], near_metal ? shadow * 5 / 8 : shadow);
    }
}

/* The main menu's television, and on its screen this one's green, which is one line higher there. */
static int put_glass_in_main_menu(uint32_t *options) {
    enum { TOP = 22, BOTTOM = 182 };

    static uint32_t menu[SCREEN_W * CONSOLE_H];
    const int kind = main_menu_frame(menu); /* 2: and its buttons */
    int x, y;
    if (!kind) return 0;
    for (y = TOP; y <= BOTTOM; y++) {
        const uint32_t *line = options + (y - 1) * SCREEN_W;
        const int near_metal = y == TOP || y == BOTTOM;
        int from = SCREEN_W, to = -1;
        for (x = 40; x < 285; x++)
            if (is_glass(line[x])) {
                if (x < from) from = x;
                to = x;
            }
        if (to - from < 40) continue;
        fill_glass(menu + y * SCREEN_W, line, from, to, 1, near_metal);
        fill_glass(menu + y * SCREEN_W, line, from, to, -1, near_metal);
    }
    memcpy(options, menu, sizeof menu);
    return kind;
}

static int load_console_board(void) {
    uint32_t *px;
    uint8_t *rgb;
    int i;
    if (!enhance_use[USE_PICTURES]) return 0;
    if (!(px = enhance_screen("p:TITLE")) && !(px = enhance_screen("s:DG"))) return 0; /* the same, painted finer */
    menu_board_buttons = put_glass_in_main_menu(px) == 2;
    if ((rgb = malloc(SCREEN_W * CONSOLE_H * 3))) {
        for (i = 0; i < SCREEN_W * CONSOLE_H; i++) {
            rgb[3 * i] = (uint8_t)red(px[i]);
            rgb[3 * i + 1] = (uint8_t)green(px[i]);
            rgb[3 * i + 2] = (uint8_t)blue(px[i]);
        }
        menu_board_image = (Image){SCREEN_W, CONSOLE_H, rgb};
    }
    free(px);
    return rgb != NULL;
}

static void load_dos_board(void) {
    static const uint8_t metal[3] = {74, 66, 70};
    uint8_t palette[768], *px = load_art(rt_cfg.cd_dir, "OPTBKG", palette), *rgb = malloc(SCREEN_PIXELS * 3);
    int i, size = 1;
    if (!px || !rgb) {
        free(px);
        free(rgb);
        return;
    }
    for (i = 0; i < SCREEN_PIXELS; i++) {
        uint8_t *o = rgb + 3 * i;
        uint32_t better;
        memcpy(o, palette + 3 * px[i], 3);
        if (enhance_pixel("OPTBKG", i % SCREEN_W, i / SCREEN_W, &better)) {
            o[0] = (uint8_t)red(better);
            o[1] = (uint8_t)green(better);
            o[2] = (uint8_t)blue(better);
        }
        if (i / SCREEN_W >= 166 && o[0] + o[1] + o[2] < 24) memcpy(o, metal, 3); /* the holes for the three buttons */
    }
    free(px);
    for (; size < 4; size *= 2) {
        uint8_t *larger = twice_rgb(rgb, size * SCREEN_W, size * SCREEN_H);
        if (!larger) break;
        free(rgb);
        rgb = larger;
    }
    menu_board_image = (Image){size * SCREEN_W, size * SCREEN_H, rgb};
}

void menu_art_load(void) {
    static int done;
    Sprite gun;
    if (done) return;
    done = 1;
    load_dos_gun();
    gun = sprites_named("pt", 0); /* the PlayStation's, as in the pause menu */
    if (enhance_use[USE_PICTURES] && gun.px) take_gun(gun.w, gun.h, gun.px, gun.palette);
    if (!load_console_board()) load_dos_board();
}
