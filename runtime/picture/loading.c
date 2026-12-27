/* Before a match the DOS game is black for some three seconds, from when it opens its players. The PlayStation shows
 * a picture meanwhile (tools/psx.py), where the ray gun's tube fills with time, from below. */
#include <stdio.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "consoles.h"
#include "enhance.h"
#include "input.h"

#define TIME 2500000 /* microseconds */
/* the tube, of 320 x 240 */
#define TUBE_LEFT   263
#define TUBE_RIGHT  269
#define TUBE_BOTTOM 168
#define TUBE_LENGTH 95
#define TUBE_COLOUR 0xff009696u

static uint32_t *px;
static uint64_t since; /* 0 = nothing is loading */
static int shown;

void loading_init(void) {
    int i;
    px = load_screen("p:LOADING");
    for (i = 0; px && i < CONSOLE_PIXELS; i++) px[i] |= 0xff000000u;
}

void loading_file(const char *name) {
    if (same_ending(name, "main.csf")) {
        since = clock_now();
        shown = 0;
    }
    trophy_room_file(name);
}

int loading_picture(uint32_t *out, const uint8_t *screen) {
    const int64_t time = (int64_t)(clock_now() - since);
    int i, x, y, lit = 0, full;
    if (!since || !px || NO_LOADING(cheats_now())) return 0;
    for (i = 0; i < SCREEN_PIXELS; i += 7) lit += (palette_now[screen[i]] & 0xf8f8f8) != 0;
    if (time < 0 || time > 3 * TIME || (lit > 40 && shown)) {
        since = 0;
        return 0;
    }
    if (lit > 40) return 0; /* the screen before is still there */
    if (rt_cfg.verbose && !shown) fprintf(stderr, "[better] loading screen after %d ms\n", (int)(time / 1000));
    shown = 1;
    enhance_what = "loading";
    full = time >= TIME ? TUBE_LENGTH : (int)(time * TUBE_LENGTH / TIME);
    for (y = 0; y < ENH_H; y++, out += SCREEN_W) {
        const int line = y / ENH_PER_CONSOLE_LINE;
        memcpy(out, px + line * SCREEN_W, SCREEN_W * sizeof *out);
        if (line >= TUBE_BOTTOM - full && line < TUBE_BOTTOM)
            for (x = TUBE_LEFT; x < TUBE_RIGHT; x++) out[x] = TUBE_COLOUR;
    }
    return 1;
}

int enhance_loading(uint32_t *out) {
    if (!since || !consoles_there() || !enhance_use[USE_PICTURES] || vga_mode != 0x13 || movie_playing >= 0) return 0;
    read_palette();
    return loading_picture(out, M + VGA_BASE);
}
