/* The marks under people's players, and what is in front of the match: the game's scoreboard, faces, signs, and the
 * ray gun with the shot clock's flag. What one sees through, as on the PlayStation, is put aside while the game
 * draws, and mixed in at the end: its picture has 256 colours. */
#include <stdlib.h>
#include <string.h>
#include "enhance.h"
#include "input.h"
#include "match.h"
#include "match_art.h"
#include "pause_options.h"
#include "recomp_sj.h"
#include "sprites.h"

/* ------------------------------------------------------------------ the players' colours
 * The mark under a person's player has another colour than their controller on Select Team, which is cyan, red,
 * yellow or green (F_0002d47c in overrides.c): it gets that one. */
const uint8_t player_colour[5][3] = {{0}, {65, 180, 164}, {238, 90, 90}, {238, 246, 49}, {57, 246, 65}};

#define KEYBOARD_1 6 /* devices: controllers 1 to 4, two keyboards at 6 and 7 */
#define KEYBOARD_2 7

static uint32_t game_colour(int device) { /* the game's for its mark */
    static const uint32_t at[KEYBOARD_2 + 1] = {0,         0x14e7fcu, 0x14e7f8u, 0x14e7e8u,
                                                0x14e7f4u, 0,         0x14e7e4u, 0x14e7ecu};
    return RD32(G(at[device]));
}

int player_of_mark(uint32_t colour) {
    int device;
    for (device = 1; device <= KEYBOARD_2; device++)
        if (device != 5 && colour == game_colour(device)) return 1 + (player_number(device) & 3);
    return 0;
}

static uint32_t drawn_colour(int player) { /* the game's that is nearest to theirs */
    static const uint32_t at[4] = {0x14e7fcu, 0x14e7e4u, 0x14e7f4u, 0x14e7e8u};
    return RD32(G(at[player - 1]));
}

uint32_t rgb_of_player(int player) {
    const uint8_t *c = player_colour[player];
    return 0xff000000u | (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2];
}

uint32_t mark_colour(int device) {
    int player;
    if (device < 1 || device > KEYBOARD_2 || device == 5) return 0;
    player = player_of_mark(game_colour(device));
    return player ? rgb_of_player(player) : 0;
}

/* ------------------------------------------------------------------ the marks
 * The DOS game marks a person's player with a diamond. The PlayStation has an oval of 36 x 21, empty, or full for the
 * one with the ball. */
int mark_part(int x, int y) { /* from its middle */
    static const uint8_t half_w[MARK_HALF_H + 1] = {18, 18, 18, 17, 17, 16, 15, 14, 12, 9, 6};
    const int row = abs(y), outer = row > MARK_HALF_H ? 0 : half_w[row];
    int inner = row >= MARK_HALF_H ? 0 : half_w[row + 1] - 1;
    if (inner > outer - 2) inner = outer - 2;
    if (x < -outer || x >= outer) return MARK_OUTSIDE;
    return x < -inner || x >= inner ? MARK_EDGE : MARK_INSIDE;
}

static void draw_oval(int middle_x, int middle_y, uint8_t colour, int full, int player) {
    const uint32_t to = TARGET;
    int i, j;
    for (j = -MARK_HALF_H; j <= MARK_HALF_H; j++) {
        const int y = middle_y + j;
        if (y < 0 || y >= SCREEN_H) continue;
        for (i = -MARK_HALF_W; i < MARK_HALF_W; i++) {
            const int x = middle_x + i, at = y * SCREEN_W + x, part = mark_part(i, j);
            if (x < 0 || x >= SCREEN_W || part == MARK_OUTSIDE || (part == MARK_INSIDE && !full)) continue;
            if (part == MARK_EDGE)
                notes.in_mark[at] = 0;
            else if (!notes.in_mark[at]) {
                notes.below_mark[at] = M[to + (uint32_t)at];
                notes.in_mark[at] = 1;
            }
            notes.mark_colour[at] = M[to + (uint32_t)at] = colour;
            notes.mark[at] = (uint8_t)player;
        }
        touch(to + (uint32_t)(y * SCREEN_W), SCREEN_W);
    }
}

/* Whether the one whose mark it is has the ball: the last one who had it (0x151818), and whether they still do
 * (0x14e834). The player's number is first in their record; where that is, is in the caller's memory. */
static int has_ball(uint32_t from) {
    if (from <= 0x24a00u || from >= 0x24d00u || RD16(G(0x14e834u)) != 1) return 0;
    return RD16(G(0x151818u)) == (RD16(G(0x150678u) + RD32(R(4) + 4 + 0x1d4)) & 255);
}

/* The arrow at the edge: what it changes there is its own. */
static void draw_arrow(int player) {
    static uint8_t was[SCREEN_PIXELS];
    const uint32_t to = TARGET;
    const int y = (int32_t)R(2), top = y < 24 ? 0 : y > 176 ? 152 : y - 24, from = top * SCREEN_W;
    const int end = from + 48 * SCREEN_W;
    const uint8_t colour = (uint8_t)R(3);
    int at;
    memcpy(was + from, M + to + from, (size_t)(end - from));
    F_000235d0_orig();
    for (at = from; at < end; at++)
        if (M[to + (uint32_t)at] == colour && was[at] != colour) {
            notes.mark[at] = (uint8_t)player;
            notes.mark_colour[at] = colour;
            notes.in_mark[at] = 0;
        }
}

void F_000235d0(void) { /* EAX, EDX where, EBX its colour */
    const int ours = drawing.on && !drawing.plain, player = ours ? player_of_mark(R(3)) : 0;
    if (!drawing.on && shoot_out_is_on() && !rt_rehearsing) {
        shoot_out_mark(F_000235d0_orig, player_of_mark(R(3)), has_ball(RD32(R(4)) - G(0)));
        return;
    }
    if (drawing.on) R(0) -= (uint32_t)drawing.moved;
    if (player) R(3) = drawn_colour(player);
    if (ours && enhance_use[USE_PICTURES]) {
        const int x = (int32_t)R(0) + 3, y = (int32_t)R(2) - 1;
        if (x >= -14 && x < SCREEN_W + 14) { /* else at the edge, an arrow */
            names_place(player, x + drawing.moved - drawing.left, y);
            draw_oval(x, y > 192 ? 192 : y, (uint8_t)R(3), has_ball(RD32(R(4)) - G(0)), player);
            R(0) = 0;
            RET(0);
            return;
        }
    }
    if ((int32_t)R(2) > 195) R(2) = 195; /* further down the game draws the lower half of the arrow only */
    if (player && enhance_use[USE_PICTURES])
        draw_arrow(player);
    else
        F_000235d0_orig();
}

/* ------------------------------------------------------------------ in front of the match */
static uint8_t flag[SCREEN_PIXELS], in_flag[SCREEN_PIXELS]; /* the colour there, and whether it is the flag */
static int any_flag;

int flag_at(int at) { return any_flag && in_flag[at] && flag[at] == wide.shown[at]; }

void flag_done(void) {
    if (any_flag) memset(in_flag, 0, sizeof in_flag);
    any_flag = 0;
}

static int is_flag_colour(uint8_t c) { /* red, or its black figures */
    const uint8_t *p = vga_dac + 3 * c;
    return p[1] < 12 && p[2] < 12 && (p[0] > 24 || p[0] < 8);
}

/* The gun is the right 33 pixels of the picture, the flag what is before. */
static void find_flag(uint32_t e, int left, int top, const uint8_t *was) {
    const uint32_t to = TARGET;
    const int w = RD16(e) - 33, h = RD16(e + 2);
    int x, y;
    for (y = top < 0 ? 0 : top; y < top + h && y < SCREEN_H; y++)
        for (x = left < 0 ? 0 : left; x < left + w && x < SCREEN_W; x++) {
            const int at = y * SCREEN_W + x;
            const uint8_t c = M[to + (uint32_t)at];
            if (c == was[at] || !is_flag_colour(c)) continue;
            flag[at] = c;
            in_flag[at] = 1;
            any_flag = 1;
        }
}

void F_00026918(void) { /* EAX a picture; EDX, EBX where */

    enum { GUN = 0x2939c, SIGN = 0x298aa }; /* by who asks for it */

    static uint8_t was[SCREEN_PIXELS];
    const uint32_t e = R(0), from = RD32(R(4)) - G(0);
    const int x = (int32_t)R(2), y = (int32_t)R(3), wanted = !drawing.on && enhance_use[USE_PICTURES];
    int i;
    pause_moves_pointer();
    if (wanted && from == GUN) memcpy(was, M + TARGET, sizeof was);
    F_00026918_orig();
    if (wanted) art_front(e, x, y, from);
    if (wanted && from == GUN) find_flag(e, x, y, was);
    /* The game draws a sign and copies the screen again and again until its time is over. Fewer times will do. */
    if (!drawing.on && from == SIGN)
        for (i = 0; i < 8; i++) rt_poll();
}

static int device_of_face(uint32_t from) { /* the caller has the player's record, and in it what they play with */
    uint32_t player = 0;
    if (from == 0x290e2u) player = RD32(R(4) + 4 + 0x30);
    if (from == 0x2925du) player = RD32(R(4) + 4 + 0x2c);
    return player > 0x1000 && player < MEM_SIZE - 0x200 ? (int)RD16(player + 0xcc) : 0;
}

void F_00026a7c(void) { /* a face, in the same way */
    const uint32_t e = R(0);
    const int x = (int32_t)R(2), y = (int32_t)R(3), device = device_of_face(RD32(R(4)) - G(0));
    F_00026a7c_orig();
    if (drawing.on) return;
    if (enhance_use[USE_PICTURES]) art_portrait(e, x, y, device);
    if (!enhance_use[USE_PICTURES] || !sprites_there) art_head(e, x, y);
}
