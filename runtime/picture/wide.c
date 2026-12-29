/* The game draws a match (0x1753c) as pictures at places on a 320 pixel screen, out of a court of 912. When it has
 * finished a frame, its own drawing is run again with every picture moved, twice, so that other parts of the court
 * come into the 320 pixels; the parts are put together here, and all that this changed in the game's memory is put
 * back. The game never knows: a machine with this and one without play the same match. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "costumes.h"
#include "courts.h"
#include "enhance.h"
#include "match.h"
#include "match_art.h"
#include "recomp_sj.h"
#include "sprites.h"
#include "snap.h"

#define NO_FLOOR  RD32(G(0x138738u)) /* the court is only a picture */
#define NO_CAMERA (CAMERA_X == -9999)

int wide_on;
Drawing drawing = {0, 0, 0, WIDE_W, 0};
PartNotes notes;
WideFrame wide;

int floor_x(int row) {
    const int middle = CAMERA_X - 15 - (int32_t)RD32(G(0x1390acu)) / 2 + 160;
    return middle * row / (2 * (int32_t)RD32(G(0x13a520u))) + CAMERA_X;
}

/* ------------------------------------------------------------------ the memory as it was
 * A copy, kept up to date by what has been written since. */
#define PAGE    4096u
#define PAGES   (MEM_SIZE / PAGE)
#define WRITTEN 2 /* in touched[] */

static uint8_t *copy;

static uint32_t next_written(uint32_t page) { /* from this one on; PAGES = none */
    for (; page < PAGES; page++) {
        uint64_t eight;
        if (!(page & 7)) {
            memcpy(&eight, touched + page, sizeof eight);
            if (!eight) {
                page += 7;
                continue;
            }
        }
        if (touched[page] & WRITTEN) return page;
    }
    return PAGES;
}

static void copy_written(uint8_t *to, const uint8_t *from) {
    uint32_t page;
    for (page = next_written(0); page < PAGES; page = next_written(page + 1)) {
        memcpy(to + page * PAGE, from + page * PAGE, PAGE);
        touched[page] &= (uint8_t)~WRITTEN;
    }
}

static int keep_memory(void) {
    uint32_t page;
    if (copy) {
        copy_written(copy, M);
        return 1;
    }
    if (!(copy = malloc(MEM_SIZE))) return 0;
    memcpy(copy, M, MEM_SIZE);
    for (page = 0; page < PAGES; page++) touched[page] &= (uint8_t)~WRITTEN;
    return 1;
}

static void put_memory_back(void) { copy_written(M, copy); }

/* ------------------------------------------------------------------ one part of the court */
static void call(void (*f)(void), uint32_t from) {
    PUSH32(G(from));
    f();
}

static void draw_behind(void) {
    const uint32_t behind = BEHIND;
    R(0) = behind;
    R(2) = (uint32_t)-CAMERA_X;
    R(3) = (uint32_t)(CAMERA_Y - (int)RD16(behind + 2));
    call(F_0002718c, 0x1784e);
}

static void draw_floor(void) { /* 0x263d4 */
    const uint32_t floor = FLOOR, px = RD32(floor + 8), to = TARGET;
    const int w = RD16(floor);
    int row, y;
    for (row = 0; CAMERA_Y + row < FLOOR_END; row++) {
        int from = floor_x(row) + drawing.moved, x = 0, n = SCREEN_W;
        y = CAMERA_Y + row;
        if (y < 0 || y >= SCREEN_H) continue;
        if (from < 0) {
            x = -from;
            n += from;
            from = 0;
        }
        if (from + n > w) n = w - from;
        if (n <= 0) continue;
        memcpy(M + ((to + (uint32_t)(y * SCREEN_W + x)) & MEM_MASK),
               M + ((px + (uint32_t)(row * w + from)) & MEM_MASK), (size_t)n);
        touch(to + (uint32_t)(y * SCREEN_W + x), (uint32_t)n);
    }
    for (y = FLOOR_END; y > SCREEN_H / 2 && y < SCREEN_H; y++) {
        memcpy(M + to + y * SCREEN_W, M + to + (2 * FLOOR_END - 2 - y) * SCREEN_W, SCREEN_W);
        touch(to + (uint32_t)(y * SCREEN_W), SCREEN_W);
    }
}

static void draw_everybody(void) {
    if (NO_FLOOR)
        call(F_00025f38, 0x178a6);
    else {
        call(F_00029438, 0x17892);
        call(F_00025ffc, 0x1789f);
    }
    call(F_00023af8, 0x178b7);
}

/* The court from `moved` pixels right of the screen's left edge. */
static void draw_part(int moved, int only_court) {
    memset(notes.in_mark, 0, sizeof notes.in_mark);
    memset(notes.mark, 0, sizeof notes.mark);
    memset(notes.outline, 0, sizeof notes.outline);
    art_part();
    drawing.moved = moved;
    memset(M + TARGET, 0, SCREEN_PIXELS);
    touch(TARGET, SCREEN_PIXELS);
    if (!NO_FLOOR) {
        draw_behind();
        if (!drawing.plain) court_fill_black();
    }
    draw_floor();
    if (!only_court) draw_everybody();
}

/* ------------------------------------------------------------------ the whole */
static void put_glass(int to, uint8_t colour, int part, uint32_t rgb) {
    wide.glass[to] = colour;
    wide.glass_part[to] = (uint8_t)part;
    wide.glass_rgb[to] = rgb;
}

static void put_pixel(int to, int at, uint8_t c) { /* with what was noted about it */

    enum { HALF = 128, SOFT = 140 };

    const int is_mark = notes.mark[at] && c == notes.mark_colour[at] && enhance_use[USE_PICTURES];
    wide.px[to] = c;
    wide.glass_part[to] = 0;
    wide.art[to] = art_colour(at, c);
    wide.shade[to] = (uint8_t)art_shade(at, c);
    if (notes.in_mark[at] && c == notes.mark_colour[at]) {
        wide.px[to] = notes.below_mark[at];
        put_glass(to, notes.mark_colour[at], HALF, is_mark ? rgb_of_player(notes.mark[at]) : 0);
    } else if (is_mark) {
        wide.art[to] = rgb_of_player(notes.mark[at]);
        wide.shade[to] = 0;
    }
    if (notes.outline[at] && c == notes.below_outline[at]) put_glass(to, palette_darkest(), SOFT, 0);
}

/* Columns from..to of the whole, out of the part that begins at `moved`, which has them `further` to the left. */
static void put_columns(int from, int to, int moved, int further, int only_court) {
    const uint8_t *part = M + TARGET;
    int x, y;
    draw_part(moved, only_court);
    for (y = 0; y < SCREEN_H; y++)
        for (x = from; x < to; x++) {
            const int at = y * SCREEN_W + x - further, whole = y * drawing.w + x;
            if (only_court)
                wide.bare_court[whole] = part[at];
            else
                put_pixel(whole, at, part[at]);
        }
}

static void draw_whole(int only_court) {
    const int more = drawing.w - SCREEN_W, half = drawing.w / 2;
    if (!more) {
        put_columns(0, SCREEN_W, drawing.left, 0, only_court);
        return;
    }
    put_columns(0, half, drawing.left, 0, only_court);
    put_columns(half, drawing.w, drawing.left + more, more, only_court);
}

/* What the game drew over the court: what a drawing of its own 320 pixels does not have. */
static int find_overlay(uint8_t *over) {
    const uint8_t *part = M + TARGET;
    int n = 0, i;
    draw_part(0, 0);
    for (i = 0; i < SCREEN_PIXELS; i++) n += over[i] = wide.shown[i] != part[i];
    return n;
}

/* The faces, the scoreboard and the shot clock go to the sides, the rest stays in the middle. */
int wide_place(int x, int y) {
    const int more = drawing.w - SCREEN_W;
    const int right = y < 174 && !front_corner[y * SCREEN_W + x] ? more / 2 : x < SCREEN_W / 2 ? 0 : more;
    return y * drawing.w + x + right;
}

static void put_front(const uint8_t *over) {
    int x, y;
    memset(wide.front, 0, sizeof wide.front);
    for (y = 0; y < SCREEN_H; y++)
        for (x = 0; x < SCREEN_W; x++) {
            const int at = y * SCREEN_W + x, to = wide_place(x, y);
            if (front_colour[at]) wide.front[to] = front_colour[at];
            if (!over[at] || front_hidden[at]) continue;
            if (y >= FLOOR_END && !front_corner[at]) continue; /* the game leaves there what was there before */
            if (flag_at(at)) {
                put_glass(to, wide.shown[at], 128, 0);
                continue;
            }
            wide.px[to] = wide.shown[at];
            wide.glass_part[to] = 0;
            wide.court[to] = wide.art[to] = 0;
            wide.shade[to] = 0;
        }
}

/* ------------------------------------------------------------------ how far it can go */
static int can_be_wider(int w) {
    return !NO_FLOOR && !NO_CAMERA && FLOOR && BEHIND && RD32(G(0x13a520u)) && RD16(FLOOR) >= w;
}

/* The left edge. Where the court ends there is more of the other side. */
static int find_left(int w) {
    const int more = w - SCREEN_W, floor_w = RD16(FLOOR), last_row = RD16(FLOOR + 2) - 1;
    int rows = SCREEN_H - 1 - CAMERA_Y, least = -CAMERA_X, most = (int)RD16(BEHIND) - w - CAMERA_X, left = -more / 2,
        i;
    if (rows > last_row) rows = last_row;
    for (i = 0; i < 2 && rows >= 0; i++) { /* the first row and the last one on the screen */
        const int x = floor_x(i ? rows : 0);
        if (-x > least) least = -x;
        if (floor_w - w - x < most) most = floor_w - w - x;
    }
    if (left > most) left = most;
    if (left < least) left = least;
    return left < -more ? -more : left > 0 ? 0 : left;
}

/* ------------------------------------------------------------------ */
static void draw_again(void) {
    static uint8_t over[SCREEN_PIXELS];
    const Cpu was = cpu;
    const int was_there = wide.there;
    const void *regions;
    unsigned changed;
    int drawn_over;
    wide.there = 0;
    drawing.w = wide_on ? WIDE_W : SCREEN_W;
    if (!can_be_wider(drawing.w)) return;
    if (was_there &&
        !memcmp(wide.shown, M + TARGET, sizeof wide.shown)) { /* the game draws the same picture many times */
        wide.there = 1;
        return;
    }
    drawing.left = find_left(drawing.w);
    memcpy(wide.shown, M + TARGET, sizeof wide.shown);
    if (!keep_memory()) return;
    palette_watch();
    regions = snap_regions();
    drawing.on = rt_no_time = 1;
    wide.has_court = 0;
    names_begin();
#define START_AGAIN() (cpu = was, put_memory_back())
    drawing.plain = 1;
    drawn_over = find_overlay(over);
    START_AGAIN();
    drawing.plain = 0;
    art_palette(palette_unfaded(), palette_number());
    art_wanted = enhance_use[USE_PICTURES];
    art_costumes = costumes_worn();
    draw_whole(0);
    art_wanted = art_costumes = 0;
    START_AGAIN();
    if (courts_there && enhance_use[USE_PICTURES]) {
        draw_whole(1);
        START_AGAIN();
        court_colours();
    }
    drawing.on = rt_no_time = 0;
    changed = (unsigned)snap_regions_back(regions);
    put_front(over);
    flag_done();
    wide.there = drawn_over < SCREEN_PIXELS / 2;
    if (rt_cfg.verbose)
        fprintf(stderr, "[wide] camera %d,%d from %d, %d pixels over the court; regions changed %x\n", CAMERA_X,
                CAMERA_Y, drawing.left, drawn_over, changed);
}

void F_00028698(void) { /* it copies the finished picture to the screen */

    enum { IN_MATCH = 0x178e3, IN_RACE = 0x4e560 };

    const uint32_t caller = RD32(R(4)) - REBASE;
    if (caller == IN_MATCH && !rt_rehearsing) {
        if (wide_on || enhance_use[USE_PICTURES] || outlines_on || costumes_worn()) {
            draw_again();
            art_front_done();
        } else
            wide.there = 0;
    }
    if (caller == IN_MATCH) shoot_out_done();
    if (caller == IN_RACE) race_done();
    F_00028698_orig();
    if (caller == IN_MATCH || caller == IN_RACE) rt_wait_for_tick();
}
