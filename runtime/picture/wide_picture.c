/* What is on the screen in a match, out of our wide drawing of it: with the game's fades, its pause menu, and
 * whatever else it has put on the screen since. */
#include <string.h>
#include "enhance.h"
#include "input.h"
#include "match.h"
#include "match_art.h"
#include "sprites.h"

/* The game's own pixels, over ours. */
static uint8_t px[WIDE_PIXELS], covered[WIDE_PIXELS];

typedef struct {
    int there;
    const uint8_t *on;
    const uint32_t *colour;
} Sign; /* one of the pop-up signs */

static int in_middle(int x, int y) { return y * drawing.w + x + (drawing.w - SCREEN_W) / 2; }

/* ------------------------------------------------------------------ the light */
static void find_light(int light[3]) { /* as light or dark as the game has it now */
    const uint8_t *unfaded = palette_unfaded();
    int now[3] = {0}, then[3] = {1, 1, 1}, i;
    for (i = 0; i < 768; i++) {
        now[i % 3] += vga_dac[i];
        then[i % 3] += unfaded ? unfaded[i] : 0;
    }
    for (i = 0; i < 3; i++) {
        if (!unfaded)
            light[i] = now[i] > 5120 ? 256 : now[i] / 20; /* the first fade: about */
        else
            light[i] = now[i] * 256 / then[i] > 250 ? 256 : now[i] * 256 / then[i];
    }
}

static uint32_t lit(uint32_t rgb, const int light[3]) {
    return 0xff000000u | (rgb >> 16 & 255) * (uint32_t)light[0] >> 8 << 16 |
           ((rgb >> 8 & 255) * (uint32_t)light[1] >> 8) << 8 | (rgb & 255) * (uint32_t)light[2] >> 8;
}

static uint32_t mixed(uint32_t a, uint32_t b, uint32_t part) { /* part: of b, of 256 */
    const uint32_t rest = 256 - part;
    return 0xff000000u | (((a & 0xff00ffu) * rest + (b & 0xff00ffu) * part) >> 8 & 0xff00ffu) |
           (((a & 0xff00u) * rest + (b & 0xff00u) * part) >> 8 & 0xff00u);
}

/* ------------------------------------------------------------------ what the game has put on the screen since */
static int is_new(const Pause *p, int paused, const Sign *sign, const uint8_t *screen, int x, int y) {
    const int at = y * SCREEN_W + x, was = wide.shown[at];
    if (paused && pause_in_menu(p, x, y, 0)) return 1;
    if (paused && front_on[at]) return 0;
    if (screen[at] == p->to[was]) return 0;
    if (paused && p->unsure[was] && !pause_is_pointer(p, x, y, screen[at])) return 0;
    return !sign->there || !sign->on[at];
}

static void cover(int to, uint8_t c) {
    px[to] = c;
    covered[to] = 1;
}

static void cover_new(const Pause *p, int paused, const Sign *sign, const uint8_t *screen) {
    int x, y;
    for (y = 0; y < SCREEN_H; y++)
        for (x = 0; x < SCREEN_W; x++)
            if (is_new(p, paused, sign, screen, x, y)) cover(in_middle(x, y), screen[y * SCREEN_W + x]);
}

static int can_be_in_front(const Pause *p, int x, int y) {
    return drawing.w > SCREEN_W || !pause_in_menu(p, x, y, 0);
}

static void cover_front(const Pause *p) { /* the scoreboard, which comes down when it pauses */
    int x, y;
    for (y = 0; y < SCREEN_H; y++)
        for (x = 0; x < SCREEN_W; x++) {
            const int at = y * SCREEN_W + x;
            if (front_on[at] && !front_hidden[at] && can_be_in_front(p, x, y))
                cover(wide_place(x, y), p->to[front_is[at]]);
        }
}

/* ------------------------------------------------------------------ painting */
static void paint_match(uint32_t *out, const uint32_t *palette, const Pause *p) {
    const int court = wide.has_court && palette_unfaded();
    int i;
    for (i = 0; i < SCREEN_H * drawing.w; i++) {
        uint32_t c;
        if (covered[i]) {
            out[i] = palette[px[i]];
            continue;
        }
        if (wide.art[i])
            c = lit(wide.art[i], p->light);
        else if (court && wide.court[i] && px[i] == wide.bare_court[i])
            c = lit(wide.court[i], p->light);
        else
            c = palette[p->to[px[i]]];
        if (wide.shade[i]) c = canvas_shadow(c);
        if (wide.glass_part[i]) {
            const uint32_t glass =
                wide.glass_rgb[i] ? lit(wide.glass_rgb[i], p->light) : palette[p->to[wide.glass[i]]];
            c = mixed(c, glass, wide.glass_part[i]);
        }
        if (wide.front[i]) {
            const uint32_t front = lit(wide.front[i], p->light);
            c = wide.front[i] >> 24 == 255 ? front
                                           : 0xff000000u | (((c & 0xfefefeu) >> 1) + ((front & 0xfefefeu) >> 1));
        }
        out[i] = c;
    }
}

static void paint_front(uint32_t *out, const Pause *p) {
    int x, y;
    for (y = 0; y < SCREEN_H; y++)
        for (x = 0; x < SCREEN_W; x++) {
            const uint32_t c = front_colour[y * SCREEN_W + x];
            if (c && can_be_in_front(p, x, y)) out[wide_place(x, y)] = lit(c, p->light);
        }
}

static void paint_sign(uint32_t *out, const Sign *s, const Pause *p) {
    int x, y;
    for (y = 0; y < SCREEN_H; y++)
        for (x = 0; x < SCREEN_W; x++) {
            const uint32_t c = s->colour[y * SCREEN_W + x];
            if (c) out[in_middle(x, y)] = lit(c, p->light);
        }
}

int wide_picture(uint32_t *out) {
    enum { STEP = 7, SAMPLES = (SCREEN_PIXELS + STEP - 1) / STEP };

    const uint8_t *screen = M + VGA_BASE;
    const int better = enhance_use[USE_PICTURES];
    Pause p = {{0}, {0}, {256, 256, 256}, 0, 0, 0, 0};
    Sign sign = {0, NULL, NULL};
    uint32_t palette[256];
    int i, same = 0, paused = 0, has_gun = 0;
    if (!wide.there || vga_mode != 0x13) return 0;
    for (i = 0; i < 256; i++) p.to[i] = (uint8_t)i;
    /* not after the match: "Good Job" and the credits are no pause menu */
    if (input_can_pause() && memcmp(screen, wide.shown, SCREEN_PIXELS)) paused = pause_look(&p, screen);
    if (!paused) find_light(p.light);
    for (i = 0; i < SCREEN_PIXELS; i += STEP) same += screen[i] == p.to[wide.shown[i]];
    if (same < SAMPLES / 2) return 0; /* something else is on the screen */
    sign.there = better && art_sign(screen, &sign.on, &sign.colour);
    memcpy(px, wide.px, (size_t)(SCREEN_H * drawing.w));
    memset(covered, 0, sizeof covered);
    if (same < SAMPLES) cover_new(&p, paused, &sign, screen);
    if (paused) cover_front(&p);
    if (paused && better) has_gun = pause_take_pointer(&p, screen, px, covered);
    for (i = 0; i < 256; i++) {
        const uint8_t *c = vga_dac + 3 * i;
        palette[i] = 0xff000000u | (uint32_t)(c[0] * 255 / 63) << 16 | (uint32_t)(c[1] * 255 / 63) << 8 |
                     (uint32_t)(c[2] * 255 / 63);
    }
    paint_match(out, palette, &p);
    if (!paused) names_paint(out, drawing.w, 1);
    if (paused) paint_front(out, &p);
    if (sign.there) paint_sign(out, &sign, &p);
    if (paused && better) pause_paint_panel(&p, out);
    if (has_gun) pause_put_pointer(out);
    return drawing.w;
}
