/* A picture to paint on, together with the game's screen that it shows. */
#pragma once
#include <stdint.h>

typedef struct {
    uint32_t *out; /* w pixels wide, per_line rows for each of the screen's 200 */
    int w, per_line;
    const uint8_t *screen;   /* 320 x 200, what the game drew */
    const uint32_t *palette; /* its colours at this moment */
} Canvas;

#define ON_SCREEN(x, y) ((x) >= 0 && (x) < 320 && (y) >= 0 && (y) < 200)

/* One pixel of the screen, at = y * 320 + x. */
static inline void canvas_put(const Canvas *c, int at, uint32_t rgb) {
    uint32_t *o = c->out + at / 320 * c->per_line * c->w + at % 320;
    int row;
    for (row = 0; row < c->per_line; row++, o += c->w) *o = rgb;
}

static inline uint32_t canvas_colour(const uint8_t *palette, int c) { /* of a palette of red, green, blue */
    const uint8_t *p = palette + 3 * c;
    return 0xff000000u | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
}

static inline uint32_t canvas_dim(uint32_t rgb, int light) { /* light: of 256 */
    const uint32_t l = (uint32_t)light;
    return 0xff000000u | (rgb >> 16 & 255) * l >> 8 << 16 | ((rgb >> 8 & 255) * l >> 8) << 8 | (rgb & 255) * l >> 8;
}

/* The floor under a shadow. */
#define SHADOW_LEFT 22 /* of 100: how much of it a see-through one lets show */
extern int shadows_solid;

static inline uint32_t canvas_shadow(uint32_t rgb) {
    if (shadows_solid) return 0xff0a0a0au;
    return 0xff000000u | (rgb >> 16 & 255) * SHADOW_LEFT / 100 << 16 | (rgb >> 8 & 255) * SHADOW_LEFT / 100 << 8 |
           (rgb & 255) * SHADOW_LEFT / 100;
}

/* How far the game has faded something: the brightness of its pixels, against what the console's have. Above `least`
 * of 256 it is only another choice of colours. */
typedef struct {
    long dos, console;
} Brightness;

static inline long canvas_bright(uint32_t c) {
    return (long)(c >> 16 & 255) * 3 + (long)(c >> 8 & 255) * 4 + (long)(c & 255) * 2;
}

static inline void brightness_add(Brightness *b, uint32_t dos, uint32_t console) {
    b->dos += canvas_bright(dos);
    b->console += canvas_bright(console);
}

static inline int brightness_light(const Brightness *b, int least) {
    const int light = b->console > 0 ? (int)((int64_t)b->dos * 256 / b->console) : 256;
    return light > least ? 256 : light;
}
