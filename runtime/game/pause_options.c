/* "Options" in the pause menu, after "Resume Play": it opens our menu. The game's own menu (0x16f78) has three lines,
 * or two in a mini-game, which leaves the middle one empty; they are words in one picture, and the line chosen is a
 * number on its stack. Every time round it draws the picture, then the pointer: there the line is put right, and both
 * are drawn for one line more. Part of the game: online it is the same on every machine. */
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "disc_pictures.h"
#include "input.h"
#include "pause_options.h"
#include "recomp_sj.h"
#include "rt.h"
#include "snap.h"

#define IN_MINIGAME (RD32(G(0x13baa4u)) != 0)
#define IS_PAUSED   0x138cecu
#define LAST_KEY    0x138ce8u

/* On the stack of 0x16f78. */
#define HELD   0x314 /* bits: 1 up, 2 down */
#define CHOSEN 0x318 /* 0 resume, 1 abort, 2 quit */

static struct {
    int on_options; /* the game's own line is 0 then */
    int was;        /* its line the last time round */
    int confirmed;  /* it is about to leave */
    int answered;   /* and has been answered, but the button is still held */
} menu;

PauseDrawn pause_drawn;

void pause_options_init(void) { snap_region(&menu, sizeof menu); }

void F_00016f78(void) {
    memset(&menu, 0, sizeof menu);
    F_00016f78_orig();
    pause_drawn.there = 0;
}

void F_0002e710(void) { /* a sound */
    if (RD32(R(4)) == G(0x172abu)) menu.confirmed = 1;
    F_0002e710_orig();
}

/* ------------------------------------------------------------------ the line */
static uint32_t line_after(void) { return IN_MINIGAME ? 2 : 1; } /* the game's, after ours */

static void move(uint32_t stack) {
    const int goes_down = (RD32(stack + HELD) & 2) != 0;
    int now = (int)RD32(stack + CHOSEN);
    if (now == menu.was) return;
    if (menu.on_options) {
        menu.on_options = 0;
        now = goes_down ? (int)line_after() : 0;
    } else if (goes_down ? menu.was == 0 : menu.was == (int)line_after()) {
        menu.on_options = 1;
        now = 0;
    }
    menu.was = now;
    WR32(stack + CHOSEN, (uint32_t)now);
}

static void answer(void) {
    if (!menu.on_options || !menu.confirmed)
        menu.answered = 0;
    else {
        WR32(G(IS_PAUSED), 1);
        WR32(G(LAST_KEY), 0);
        if (!menu.answered) options_chosen();
        menu.answered = 1;
    }
    menu.confirmed = 0;
}

/* ------------------------------------------------------------------ the picture */
#define LINE_H 14 /* of the words, with the tail of the J */
#define FIRST  12 /* the first line, and so on: the last one stays where it is */
#define LAST   84
#define LEFT   10 /* the glass */
#define RIGHT  180
#define GLASS  243 /* its colour */

static int line_y(int line) { return FIRST + line * (LAST - FIRST) / (IN_MINIGAME ? 2 : 3); }

static void copy_line(uint8_t *to, const uint8_t *from, int to_y, int from_y) {
    int y;
    for (y = 0; y < LINE_H; y++)
        memcpy(to + (to_y + y) * PANEL_W + LEFT, from + (from_y + y) * PANEL_W + LEFT, RIGHT - LEFT);
}

/* From the disc's large letters, 14 or 15 lines high, to the 10 that these words have. */
#define LETTER_LINES(h) ((h) * 11 / 15)

static uint8_t shade(int filled) { /* of 256: from the glass to white, by the game's colours */
    static const uint8_t shades[] = {243, 244, 245, 247, 248, 249, 251, 252, 254, 255};
    return shades[filled * (int)(sizeof shades - 1) / 256];
}

static int filled_part(const DiscPicture *p, int x, int y, int w, int h) { /* of the pixel x, y of w x h, of 256 */

    enum { STEPS = 8 };

    int i, j, n = 0;
    for (j = 0; j < STEPS; j++)
        for (i = 0; i < STEPS; i++) {
            const int u = (x * STEPS + i) * p->w / (w * STEPS), v = (y * STEPS + j) * p->h / (h * STEPS);
            n += p->px[v * p->w + u] != 0;
        }
    return n * 256 / (STEPS * STEPS);
}

static void write_options(uint8_t *panel, int top) {
    enum { FIRST_LETTER = 78, GAP = 1 };

    static const char word[] = "OPTIONS";
    DiscPicture letters[sizeof word - 1];
    int i, x, y, width = 0, left;
    memset(letters, 0, sizeof letters);
    for (i = 0; word[i]; i++)
        if (disc_picture(FIRST_LETTER + word[i] - 'A', &letters[i])) width += LETTER_LINES(letters[i].w) + GAP;
    left = (PANEL_W - width) / 2;
    for (i = 0; word[i]; i++) {
        const int w = LETTER_LINES(letters[i].w), h = LETTER_LINES(letters[i].h);
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
                panel[(top + 1 + y) * PANEL_W + left + x] = shade(filled_part(&letters[i], x, y, w, h));
        if (w) left += w + GAP;
        free(letters[i].px);
    }
}

static const uint8_t *panel_with_options(const uint8_t *own) {
    static uint8_t panels[2][PANEL_W * PANEL_H];
    static int made[2];
    const int which = IN_MINIGAME;
    uint8_t *panel = panels[which];
    int y;
    if (made[which]) return panel;
    made[which] = 1;
    memcpy(panel, own, sizeof panels[0]);
    for (y = FIRST; y < LAST + LINE_H; y++) memset(panel + y * PANEL_W + LEFT, GLASS, RIGHT - LEFT);
    copy_line(panel, own, line_y(0), FIRST);
    if (!which) copy_line(panel, own, line_y(2), (FIRST + LAST) / 2);
    copy_line(panel, own, LAST, LAST);
    write_options(panel, line_y(1));
    return panel;
}

int pause_draws_panel(void) {
    const uint32_t from = RD32(R(4)), picture = R(0), to = RD32(G(0x138704u)) & MEM_MASK;
    const int x = (int32_t)R(2), top = (int32_t)R(3);
    const uint8_t *panel;
    int y;
    if (from != G(0x17446u) || RD16(picture) != PANEL_W || RD16(picture + 2) != PANEL_H || x < 0 || top < 0 ||
        x + PANEL_W > 320 || top + PANEL_H > 200)
        return 0;
    move(R(4) + 4);
    answer();
    panel = panel_with_options(M + (RD32(picture + 8) & MEM_MASK));
    memcpy(pause_drawn.behind, M + to, sizeof pause_drawn.behind);
    pause_drawn.panel = panel;
    pause_drawn.x = x;
    pause_drawn.y = top;
    for (y = 0; y < PANEL_H; y++) {
        const uint32_t line = to + (uint32_t)((top + y) * 320 + x);
        memcpy(M + line, panel + y * PANEL_W, PANEL_W);
        touch(line, PANEL_W);
    }
    RET(0);
    return 1;
}

void pause_moves_pointer(void) {
    enum { TOP = 0x49 }; /* the first line */

    int line;
    if (RD32(R(4)) != G(0x1747cu)) return;
    line = menu.on_options ? 1 : menu.was == 0 ? 0 : menu.was == 1 ? 2 : IN_MINIGAME ? 2 : 3;
    R(3) = (uint32_t)(TOP + line_y(line) - FIRST);
    pause_drawn.gun_x = (int32_t)R(2);
    pause_drawn.gun_y = (int32_t)R(3);
    pause_drawn.gun_w = RD16(R(0));
    pause_drawn.gun_h = RD16(R(0) + 2);
    pause_drawn.there = 1;
}
