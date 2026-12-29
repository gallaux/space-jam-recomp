/* The court in a console's colours: where a pixel is still the bare court's, the console's pixel of the same place.
 * And the match's own colours, when it does not fade. */
#include <stdlib.h>
#include <string.h>
#include "courts.h"
#include "enhance.h"
#include "match.h"

/* ------------------------------------------------------------------ the palette when it stands still */
#define PALETTE 768

static uint8_t seen[PALETTE], unfaded[PALETTE], darkest;
static int still;
static unsigned number; /* 0: it has not yet */

static uint8_t find_darkest(const uint8_t *palette) {
    int i, best = 1;
#define SUM(i) (palette[3 * (i)] + palette[3 * (i) + 1] + palette[3 * (i) + 2])
    for (i = 2; i < 255; i++)
        if (SUM(i) < SUM(best)) best = i;
#undef SUM
    return (uint8_t)best;
}

void palette_watch(void) {
    enum { LONG_ENOUGH = 8 }; /* pictures */

    if (memcmp(seen, vga_dac, PALETTE)) {
        memcpy(seen, vga_dac, PALETTE);
        still = 0;
        return;
    }
    if (++still < LONG_ENOUGH) return;
    if (!number || memcmp(unfaded, seen, PALETTE)) {
        number++;
        memcpy(unfaded, seen, PALETTE);
        darkest = find_darkest(seen);
    }
}

const uint8_t *palette_unfaded(void) { return number ? unfaded : NULL; }

unsigned palette_number(void) { return number; }

uint8_t palette_darkest(void) { return darkest; }

/* ------------------------------------------------------------------ which court it is */
enum { IS_BEHIND, IS_FLOOR };

static const Court *known_court(int which, uint32_t at) { /* the game loads one for a match and keeps it */

    static struct {
        uint32_t at, sum;
        uint8_t palette[PALETTE];
        const Court *court;
    } last[2], *l;

    const uint8_t *palette = palette_unfaded();
    const int w = RD16(at), h = RD16(at + 2);
    const uint32_t px = RD32(at + 8);
    uint32_t sum = 0;
    int i;
    if (!palette || !w || !h || px > MEM_SIZE - 200000 || w * h > 200000) return NULL;
    for (i = 0; i < w * h; i += 97) sum = sum * 31 + M[px + (uint32_t)i];
    l = &last[which];
    if (l->at != at || l->sum != sum || memcmp(l->palette, palette, PALETTE)) {
        l->at = at;
        l->sum = sum;
        memcpy(l->palette, palette, PALETTE);
        l->court = courts_find(M + px, w, h, palette, which);
    }
    return l->court;
}

static int top_of_behind(void) { return CAMERA_Y - (int)RD16(BEHIND + 2); }

/* Where the console's court has something instead of black: a number of its own, or black parts of people there would
 * be taken for it. */
static uint8_t nearly_black(const uint8_t *palette) {
    enum { DARK_GREY = 9 };

    int i, best = 0, least = 999;
    for (i = 1; i < 255; i++) {
        const uint8_t *c = palette + 3 * i;
        const int d = abs(c[0] - DARK_GREY) + abs(c[1] - DARK_GREY) + abs(c[2] - DARK_GREY);
        if (d >= least) continue;
        least = d;
        best = i;
    }
    return (uint8_t)best;
}

void court_fill_black(void) {
    const uint8_t *palette = palette_unfaded();
    const Court *c;
    uint8_t instead;
    int x, y;
    if (!enhance_use[USE_PICTURES] || !courts_there || !(c = known_court(IS_BEHIND, BEHIND)) || !c->filled) return;
    instead = nearly_black(palette);
    for (y = top_of_behind() + c->filled; y < top_of_behind() + c->filled_to; y++) {
        uint8_t *line = M + TARGET + y * SCREEN_W;
        if (y < 0 || y >= SCREEN_H) continue;
        for (x = 0; x < SCREEN_W; x++) {
            const uint8_t *p = palette + 3 * line[x];
            if (p[0] + p[1] + p[2] < 6) line[x] = instead;
        }
    }
}

/* ------------------------------------------------------------------ its colours */
static uint32_t court_pixel(const Court *c, int x, int y) {
    return c && x >= 0 && y >= 0 && x < c->w && y < c->h ? c->rgb[y * c->w + x] : 0;
}

void court_colours(void) {
    const Court *behind = known_court(IS_BEHIND, BEHIND), *floor = known_court(IS_FLOOR, FLOOR);
    const int floor_w = RD16(FLOOR), floor_h = RD16(FLOOR + 2), left = CAMERA_X + drawing.left, top = top_of_behind();
    int x, y;
    wide.has_court = behind || floor;
    if (!wide.has_court) return;
    for (y = 0; y < SCREEN_H; y++) {
        uint32_t *line = wide.court + y * drawing.w;
        const int below = y - CAMERA_Y, row = below < floor_h ? below : 2 * floor_h - 2 - below;
        const int from = row >= 0 && row < floor_h ? floor_x(row) + drawing.left : 0;
        for (x = 0; x < drawing.w; x++) {
            const int on_floor = row >= 0 && row < floor_h && from + x >= 0 && from + x < floor_w;
            line[x] = on_floor ? court_pixel(floor, from + x, row) : court_pixel(behind, left + x, y - top);
        }
    }
}
