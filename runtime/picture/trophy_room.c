/* Daffy's trophy room. The DOS game keeps the bare room (trophyrm.smk, 320 x 240 unpacked) in memory and puts the
 * furniture on it, piece by piece. So that picture is looked for there, once; where the screen still shows it, the
 * PlayStation's room of the same shape is shown. */
#include <stdio.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "consoles.h"
#include "enhance.h"
#include "sprites.h"

#define SAMPLES    64
#define SURE       58 /* of the samples */
#define MOST_TRIES 5  /* then it is not there */

static uint32_t *px;
static int inside; /* the game is in this room */
static int found, tries;
static uint8_t bare[CONSOLE_PIXELS], bare_palette[768];
static int first_line; /* of the 240, on the screen's top */

void trophy_room_init(void) { px = load_screen("p:TROPHYBG"); }

void trophy_room_file(const char *name) {
    if (same_ending(name, "trophyrm.smk")) {
        inside = 1;
        tries = 0;
    } else if (same_ending(name, ".csf"))
        inside = 0;
}

static int still_fading(void) {
    static uint8_t before[768];
    int lit = 0, i;
    if (memcmp(before, vga_dac, 768)) {
        memcpy(before, vga_dac, 768);
        return 1;
    }
    for (i = 0; i < 256; i++) lit += furthest_channel(palette_now[i], 0) > 100;
    return lit < 60;
}

/* Where in the game's memory is a picture whose colours are the console's, at places taken at random? */
static uint32_t look_for_room(uint32_t *fitting) {
    static uint8_t fits[SAMPLES][256];
    uint16_t at[SAMPLES];
    uint32_t a, where = 0;
    int i, c, n;
    for (i = 0; i < SAMPLES; i++) {
        do at[i] = (uint16_t)(30 * SCREEN_W + sample_random() % 56000u);
        while (furthest_channel(px[at[i]], 0) < 60);
        for (c = 0; c < 256; c++) fits[i][c] = furthest_channel(palette_now[c], px[at[i]]) < 40;
    }
    *fitting = 0;
    for (a = 0x100000; a < 0x1000000 && *fitting < SAMPLES; a++) {
        const uint8_t *m = M + a;
        if (fits[0][m[at[0]]] + fits[1][m[at[1]]] + fits[2][m[at[2]]] + fits[3][m[at[3]]] < 3) continue;
        for (n = i = 0; i < SAMPLES; i++) {
            n += fits[i][m[at[i]]];
            if (i == 15 && n < 12) break;
        }
        if (i == SAMPLES && (uint32_t)n > *fitting) {
            *fitting = (uint32_t)n;
            where = a;
        }
    }
    return where;
}

static int find_room(void) {
    static int pictures;
    uint32_t fitting, where;
    if (++pictures % 10 || still_fading()) return 0;
    where = look_for_room(&fitting);
    if (rt_cfg.verbose) fprintf(stderr, "[better] the bare trophy room: %u of %d at %x\n", fitting, SAMPLES, where);
    if (fitting < SURE) {
        if (++tries > MOST_TRIES) inside = 0;
        return 0;
    }
    memcpy(bare, M + where, sizeof bare);
    memcpy(bare_palette, vga_dac, 768);
    first_line = 0;
    return 1;
}

static int alike(const uint8_t *screen, int up) { /* of 1048 */
    int n = 0, i;
    for (i = 97; i < SCREEN_PIXELS; i += 61) n += screen[i] == bare[i + up * SCREEN_W];
    return n;
}

static int on_screen(const uint8_t *screen) { /* and how far up it is, which may have changed */
    int best = alike(screen, first_line), up;
    if (best < 600)
        for (up = 0; up <= CONSOLE_H - SCREEN_H; up++) {
            int n = alike(screen, up);
            if (n > best) {
                best = n;
                first_line = up;
            }
        }
    return best >= 300;
}

static void light_now(int light[3]) {
    int now[3] = {0}, whole[3] = {1, 1, 1}, i;
    for (i = 0; i < 768; i++) {
        now[i % 3] += vga_dac[i];
        whole[i % 3] += bare_palette[i];
    }
    for (i = 0; i < 3; i++) {
        light[i] = now[i] * 256 / whole[i];
        if (light[i] > 245 && light[i] < 268) light[i] = 256;
    }
}

static int left_out(uint32_t rgb) { /* pure green, or nothing */
    return !(rgb & 0xffffff) || ((rgb >> 8 & 255) > 200 && (rgb >> 16 & 255) < 60);
}

int trophy_room_picture(uint32_t *out, const uint8_t *screen) {
    uint32_t *o = out;
    int light[3], x, y;
    if (!inside || !px || (!found && !(found = find_room())) || !on_screen(screen)) return 0;
    light_now(light);
    enhance_what = "trophy";
    for (y = 0; y < ENH_H; y++) {
        const int line = y / ENH_PER_DOS_LINE;
        const uint8_t *now = screen + line * SCREEN_W, *room = bare + (line + first_line) * SCREEN_W;
        const uint32_t *there = px + (line + first_line) * SCREEN_W;
        for (x = 0; x < SCREEN_W; x++)
            *o++ = now[x] == room[x] && !left_out(there[x]) ? faded(there[x], light) : palette_now[now[x]];
    }
    furniture_paint(&(Canvas){out, ENH_W, ENH_PER_DOS_LINE, screen, palette_now});
    return 1;
}
