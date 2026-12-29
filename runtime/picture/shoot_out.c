/* The mark under your player in Shoot Out: the oval of a match (match_marks.c) instead of the DOS version's diamond.
 * The game draws it, then the players over it. What it covers is remembered, so that it can be taken away again from
 * the finished picture. */
#include <stdlib.h>
#include <string.h>
#include "enhance.h"
#include "match.h"
#include "recomp_sj.h"

enum { NOTHING, DIAMOND, OVAL_EDGE = 2, OVAL_INSIDE = 4 }; /* the first and one of the others can be together */

typedef struct {
    uint8_t what[SCREEN_PIXELS], player[SCREEN_PIXELS];
    uint8_t below[SCREEN_PIXELS]; /* without the diamond */
    uint8_t with[SCREEN_PIXELS];  /* right after it was drawn */
    int x[5], y[5];               /* of each player */
    int there;
} Marks;

static Marks now, shown;

int shoot_out_is_on(void) { return RD32(G(0x138738u)) != 0; } /* the court is only a picture */

/* EAX, EDX where, EBX its colour. */
void shoot_out_mark(void (*as_the_game)(void), int player, int full) {
    static uint8_t before[SCREEN_PIXELS];
    const uint8_t *to = M + TARGET;
    const int x = (int32_t)R(0) + 3, y = (int32_t)R(2) - 1;
    int at, i, j;
    if (!now.there) {
        memset(now.what, 0, sizeof now.what);
        memset(now.x, 0, sizeof now.x);
    }
    now.there = 1;
    memcpy(before, to, sizeof before);
    as_the_game();
    for (at = 0; at < SCREEN_PIXELS; at++) {
        if (before[at] == to[at]) continue;
        if (!(now.what[at] & DIAMOND)) now.below[at] = before[at];
        now.what[at] |= DIAMOND;
        now.with[at] = to[at];
    }
    if (!player || x < 0 || x >= SCREEN_W) return; /* an arrow at the edge */
    now.x[player] = x;
    now.y[player] = y;
    for (j = -MARK_HALF_H; j <= MARK_HALF_H; j++)
        for (i = -MARK_HALF_W; i < MARK_HALF_W; i++) {
            const int part = mark_part(i, j);
            if (part == MARK_OUTSIDE || (part == MARK_INSIDE && !full) || !ON_SCREEN(x + i, y + j)) continue;
            at = (y + j) * SCREEN_W + x + i;
            if (!(now.what[at] & DIAMOND)) now.below[at] = now.with[at] = to[at];
            now.what[at] |= part == MARK_EDGE ? OVAL_EDGE : OVAL_INSIDE;
            now.player[at] = (uint8_t)player;
        }
}

void shoot_out_done(void) { /* the picture goes to the screen */
    if (now.there) shown = now;
    shown.there = now.there;
    now.there = 0;
}

/* The screen without the diamonds. 0: there are none. */
int shoot_out_lift(const uint8_t *screen, uint8_t *without) {
    int at, n = 0;
    if (!shown.there || !shoot_out_is_on() || !enhance_use[USE_PICTURES]) return 0;
    for (at = 0; at < SCREEN_PIXELS; at++) {
        const int is_mark = (shown.what[at] & DIAMOND) && screen[at] == shown.with[at];
        without[at] = is_mark ? shown.below[at] : screen[at];
        n += is_mark;
    }
    return n > 0;
}

void shoot_out_put(const Canvas *c) {
    int at, row, player;
    for (at = 0; at < SCREEN_PIXELS; at++) {
        const int what = shown.what[at] & ~DIAMOND;
        uint32_t rgb;
        if (!what || c->screen[at] != shown.with[at]) continue; /* or somebody stands on it */
        rgb = rgb_of_player(shown.player[at]);
        for (row = 0; row < c->per_line; row++) {
            uint32_t *o = c->out + (at / SCREEN_W * c->per_line + row) * c->w + at % SCREEN_W;
            *o = what & OVAL_EDGE ? rgb : 0xff000000u | ((*o >> 1 & 0x7f7f7fu) + (rgb >> 1 & 0x7f7f7fu));
        }
    }
    names_begin();
    for (player = 1; player <= 4; player++)
        if (shown.x[player]) names_place(player, shown.x[player], shown.y[player]);
    names_paint(c->out, c->w, c->per_line);
}
