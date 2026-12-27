/* The credits: 23 pictures, one after the other. The Saturn has most of them as they were drawn, 352 x 240 in
 * 15-bit colour; on DOS they are 320 x 200 in 256 colours. Each version names its own team: where the names are
 * not the same people, the DOS version's picture stays. They wrote the program that is running. */
#include <stdlib.h>
#include "cpu.h"
#include "recomp_sj.h"
#include "rt.h"
#include "snap.h"
#include "enhance.h"

#define FIRST_PICTURE 0x118 /* in SMACK/FLUFF */
#define PAGES         23
#define PAGE_TICKS    300 /* how long one stays */

/* The Saturn's picture for each page. The first artists fill two of them there: the second one follows. */
static const char *const saturn_page[PAGES] = {
    [3] = "s:AE",  [4] = "s:AF",  [5] = "s:AH",  [6] = "s:AI",  [7] = "s:AJ",  [8] = "s:AK",
    [10] = "s:AP", [13] = "s:AV", [14] = "s:AU", [15] = "s:AT", [16] = "s:AW", [17] = "s:AS",
};
#define TWO_PART_PAGE 4
static const char second_part[] = "s:AG";

static int page = -1;

void credits_init(void) { snap_region(&page, sizeof page); }

/* void show_credits_picture(int number, int fade_in, int fade_out) */
void F_00017cec(void) {
    page = (int)R(0) - FIRST_PICTURE;
    F_00017cec_orig();
    page = -1;
}

/* The picture for now, 320 x 240, kept until the next one is wanted. NULL: the DOS version's stays. */
static const uint32_t *console_picture(void) {
    static const char *loaded;
    static uint32_t *px;
    const char *name = page >= 0 && page < PAGES ? saturn_page[page] : NULL;
    if (page == TWO_PART_PAGE && RD32(G(0x13875cu)) >= PAGE_TICKS * 2 / 3) name = second_part;
    if (name != loaded) {
        free(px);
        px = name ? enhance_screen(name) : NULL;
        loaded = name;
    }
    return px;
}

/* The game fades by holding every colour below a limit that rises or falls. There is white on every page, so the
 * brightest colour now is that limit. */
static uint32_t light_limit(void) {
    int i, most = 0;
    for (i = 0; i < 768; i++)
        if (vga_dac[i] > most) most = vga_dac[i];
    return (uint32_t)most * 255 / 63;
}

static uint32_t limited(uint32_t rgb, uint32_t limit) {
    uint32_t r = rgb >> 16 & 255, g = rgb >> 8 & 255, b = rgb & 255;
    return 0xff000000u | (r < limit ? r : limit) << 16 | (g < limit ? g : limit) << 8 | (b < limit ? b : limit);
}

int credits_picture(uint32_t *out) {
    const uint32_t *px = console_picture();
    uint32_t limit;
    int x, y;
    if (!px) return 0;
    limit = light_limit();
    for (y = 0; y < ENH_H; y++) {
        const uint32_t *line = px + y * 240 / ENH_H * 320;
        for (x = 0; x < 320; x++) out[y * 320 + x] = limited(line[x], limit);
    }
    return 1;
}
