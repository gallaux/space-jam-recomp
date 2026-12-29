/* The pictures of a match: 0x2761c and its like draw one at a place, larger or smaller, mirrored or not. A drawing of
 * ours moves them, and may draw something else instead: a player in a costume, a console's ball. Then the dark line
 * around the players, as on the PlayStation; the DOS version's drawings have it in places only. */
#include <string.h>
#include "costumes.h"
#include "match.h"
#include "match_art.h"
#include "pause_options.h"
#include "recomp_sj.h"
#include "sprites.h"

int outlines_on;

/* ------------------------------------------------------------------ outlines
 * Each player is drawn over two different backgrounds: what is the same on both is the player. */
static void outlined(void (*draw)(void)) {
    static uint8_t below[SCREEN_PIXELS], once[SCREEN_PIXELS];
    uint8_t *to = M + TARGET;
    const Cpu was = cpu;
    int x, y, at;
    memcpy(below, to, sizeof below);
    memset(to, 0, sizeof below);
    draw();
    memcpy(once, to, sizeof once);
    cpu = was;
    memset(to, 255, sizeof below);
    draw();
#define IS_PLAYER(at) (once[at] == to[at])
    for (y = 0, at = 0; y < SCREEN_H; y++)
        for (x = 0; x < SCREEN_W; x++, at++) {
            if (IS_PLAYER(at)) {
                below[at] = once[at];
                notes.outline[at] = 0;
            } else if ((x > 0 && IS_PLAYER(at - 1)) || (x < SCREEN_W - 1 && IS_PLAYER(at + 1)) ||
                       (y > 0 && IS_PLAYER(at - SCREEN_W)) || (y < SCREEN_H - 1 && IS_PLAYER(at + SCREEN_W))) {
                if (outlines_on == OUTLINES_SOFT) {
                    notes.below_outline[at] = below[at];
                    notes.outline[at] = 1;
                } else
                    below[at] = palette_darkest();
            }
        }
#undef IS_PLAYER
    memcpy(to, below, sizeof below);
}

static int is_called_for_player(void) {
    static const uint32_t calls[] = {0x253e8, 0x2541f, 0x254aa, 0x254da, 0x258e0, 0x25914, 0x259bb, 0x259ec};
    const uint32_t from = RD32(R(4)) - G(0);
    size_t i;
    for (i = 0; i < sizeof calls / sizeof *calls; i++)
        if (from == calls[i]) return 1;
    return 0;
}

/* ------------------------------------------------------------------ where */
#define WHOLE 256
#define SMALL 80 /* somebody's player who is out of sight, next to an arrow at the edge */

/* The game's arguments: EAX the picture; EDX, EBX where; ECX and the first word on the stack how wide and high, of
 * 256; the next two how much further, before that. */
typedef struct {
    uint32_t picture;
    int x, y, w, h; /* w, h: of 256 */
    int mirrored;
} Place;

static Place place_of(int scaled, int mirrored) {
    Place p = {R(0), (int32_t)R(2), (int32_t)R(3), WHOLE, WHOLE, mirrored};
    if (scaled) {
        const int further = (int32_t)RD32(R(4) + 8);
        p.w = (int32_t)R(1);
        p.h = (int32_t)RD32(R(4) + 4);
        p.x += (mirrored ? -((int)RD16(p.picture) + further) : further) * p.w / WHOLE;
        p.y += (int32_t)RD32(R(4) + 12) * p.w / WHOLE;
    }
    return p;
}

static int size_now(int scaled) { return scaled ? (int)RD32(G(0xb5830u)) : WHOLE; }

static void move_it(int size) { /* the small ones to the wide picture's edge */
    if (!drawing.on) return;
    if (!drawing.plain && size == SMALL)
        R(2) += (uint32_t)(drawing.left + ((int32_t)R(2) < 160 ? 0 : drawing.w - SCREEN_W));
    R(2) -= (uint32_t)drawing.moved;
}

/* ------------------------------------------------------------------ what is drawn */
static int needs_outline(int size) { return outlines_on && size > SMALL && is_called_for_player(); }

static int drew_costume(const Place *p, int size) {
    if (!art_costume(p->picture, p->x, p->y, p->w, p->mirrored)) return 0;
    if (needs_outline(size))
        outlined(art_draw_costume);
    else
        art_draw_costume();
    return 1;
}

static int drew_console_picture(const Place *p) {
    if (p->mirrored || p->w <= 16 || p->h <= 16) return 0;
    if (art_turned(p->picture, p->x, p->y, p->w, p->h)) {
        if (outlines_on)
            outlined(art_draw_turned);
        else
            art_draw_turned();
        return 1;
    }
    return art_sprite(p->picture, p->x, p->y, p->w, p->h);
}

/* The ball in the hands of somebody in a costume is elsewhere. 1: it is in their picture. */
static int is_in_costume(int scaled, int mirrored) {
    enum { MOVED = 1, NOT_DRAWN = 2 };

    const int size = scaled ? (int32_t)R(1) : WHOLE;
    int dx, dy, what;
    if (!art_costumes || !(what = art_ball_moved(R(0), R(5), &dx, &dy))) return 0;
    if (what == NOT_DRAWN) return 1;
    R(2) += (uint32_t)((mirrored ? -dx : dx) * size / WHOLE);
    R(3) += (uint32_t)(dy * size / WHOLE);
    return 0;
}

static void draw_picture(void (*as_the_game)(void), int scaled, int mirrored) {
    const int size = size_now(scaled);
    int done;
    if (!drawing.on && race_is_drawn()) {
        race_draws(as_the_game, !scaled && !mirrored);
        return;
    }
    move_it(size);
    if (!(done = is_in_costume(scaled, mirrored)) && (art_wanted || art_costumes)) {
        const Place p = place_of(scaled, mirrored);
        done = drew_costume(&p, size) || drew_console_picture(&p);
    }
    if (done)
        RET(scaled ? 12 : 0);
    else if (drawing.on && !drawing.plain && needs_outline(size))
        outlined(as_the_game);
    else
        as_the_game();
}

static void draw_shadow(void (*as_the_game)(void), int scaled, int mirrored) {
    int done = drawing.on && art_no_shadow(R(0));
    if (!done) {
        move_it(size_now(scaled));
        if (art_costumes) {
            const Place p = place_of(scaled, mirrored);
            done = art_costume_shadow(p.picture, p.x, p.y, p.w, mirrored);
        }
    }
    if (done)
        RET(scaled ? 12 : 0);
    else
        as_the_game();
}

void F_00027fd0(void) { draw_picture(F_00027fd0_orig, 0, 0); }

void F_00028398(void) { draw_picture(F_00028398_orig, 0, 1); }

void F_0002761c(void) { draw_picture(F_0002761c_orig, 1, 0); }

void F_00027870(void) { draw_picture(F_00027870_orig, 1, 1); }

void F_000280dc(void) { draw_shadow(F_000280dc_orig, 0, 0); }

void F_00028230(void) { draw_shadow(F_00028230_orig, 0, 1); }

void F_00027ad0(void) { draw_shadow(F_00027ad0_orig, 1, 0); }

void F_00027d34(void) { draw_shadow(F_00027d34_orig, 1, 1); }

/* The rest that has its x in EDX: the court, and two kinds of signs. */
static void draw_moved(void (*as_the_game)(void)) {
    if (drawing.on) R(2) -= (uint32_t)drawing.moved;
    as_the_game();
}

void F_0002718c(void) {
    if (!pause_draws_panel()) draw_moved(F_0002718c_orig);
}

void F_00026be8(void) { draw_moved(F_00026be8_orig); }

void F_00026d38(void) { draw_moved(F_00026d38_orig); }
