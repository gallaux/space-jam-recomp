/* A match drawn again by us, wider and with more colours than the game's 256: what the files that do it share.
 *
 *     wide.c           draws the game's frame again, moved, and puts the parts together
 *     wide_picture.c   what is on the screen now, out of that
 *     match_figures.c  the players: outlines, costumes, a console's ball, crowd and referee in their place
 *     match_marks.c    the marks under the players, and the shot clock's flag
 *     match_court.c    the court in a console's colours
 *     match_art.c      which console picture stands for which
 *     match_front.c    what is in front: scoreboard, signs, faces
 *     pause_menu.c     what the game does to its colours when it pauses, and its menu */
#pragma once
#include <stdint.h>
#include "canvas.h"
#include "consoles.h"
#include "cpu.h"
#include "rt.h"
#include "wide.h"

#define WIDE_PIXELS (WIDE_W * SCREEN_H)

/* ------------------------------------------------------------------ the game's own */
#define TARGET   (RD32(G(0x138704u)) & MEM_MASK) /* the picture it draws on */
#define FLOOR    RD32(G(0x138708u))              /* width, height, 0, pixels */
#define BEHIND   RD32(G(0x138ec8u))              /* what is behind the floor, the same */
#define CAMERA_X ((int32_t)RD32(G(0x138714u)))
#define CAMERA_Y ((int32_t)RD32(G(0x138718u)))

/* The first row below the floor. When the ground shakes the floor can end above the screen's edge: its last rows
 * are repeated from there, backwards. */
#define FLOOR_END (CAMERA_Y + (int)RD16(FLOOR + 2))

/* Where the floor's row begins: each somewhat further, for the perspective. */
int floor_x(int row);

/* ------------------------------------------------------------------ this drawing */
typedef struct {
    int on;    /* it is ours, not the game's */
    int plain; /* exactly as the game does it: for finding what it has drawn over the court */
    int moved; /* everything goes this much to the left */
    int w;     /* of the whole picture: WIDE_W or SCREEN_W */
    int left;  /* its left edge, from the screen's */
} Drawing;

extern Drawing drawing;

/* What 256 colours cannot say about the 320 x 200 being drawn, by pixel. */
typedef struct {
    uint8_t mark[SCREEN_PIXELS];        /* a mark is drawn there, by this player */
    uint8_t mark_colour[SCREEN_PIXELS]; /* as the number that was drawn */
    uint8_t in_mark[SCREEN_PIXELS];     /* one sees through it there: */
    uint8_t below_mark[SCREEN_PIXELS];
    uint8_t outline[SCREEN_PIXELS]; /* so does one through this outline: */
    uint8_t below_outline[SCREEN_PIXELS];
} PartNotes;

extern PartNotes notes;

/* The whole picture. */
typedef struct {
    uint8_t px[WIDE_PIXELS];         /* in the game's colours */
    uint8_t bare_court[WIDE_PIXELS]; /* the same without anybody */
    uint32_t court[WIDE_PIXELS];     /* the console's colour where it is still the bare court; 0 = none */
    int has_court;
    uint32_t art[WIDE_PIXELS];       /* a console's colour of something in the match */
    uint8_t shade[WIDE_PIXELS];      /* a shadow is on it */
    uint8_t glass[WIDE_PIXELS];      /* a colour of the game's that one sees through, */
    uint8_t glass_part[WIDE_PIXELS]; /* how much of it, of 256, */
    uint32_t glass_rgb[WIDE_PIXELS]; /* and which exactly, or 0 */
    uint32_t front[WIDE_PIXELS];     /* a console's colour of what is in front of the match */
    uint8_t shown[SCREEN_PIXELS];    /* the game's own picture that it goes with */
    int there;
} WideFrame;

extern WideFrame wide;
int wide_place(int x, int y); /* where a pixel goes of what the game has in front of the match */

/* ------------------------------------------------------------------ the parts */
uint32_t rgb_of_player(int player);

#define MARK_HALF_W 18
#define MARK_HALF_H 10

enum { MARK_OUTSIDE, MARK_EDGE, MARK_INSIDE };

int mark_part(int x, int y); /* of the oval under a player */
void names_begin(void);      /* a new picture: nobody is anywhere yet */
void names_place(int player, int x, int y);
void names_paint(uint32_t *out, int w, int rows);
int shoot_out_is_on(void);
void shoot_out_mark(void (*as_the_game)(void), int player, int full); /* the game draws one there */
void shoot_out_done(void);
int shoot_out_lift(const uint8_t *screen, uint8_t *without);
void shoot_out_put(const Canvas *c);
int player_of_mark(uint32_t colour); /* 1 to 4, 0 = nobody's */
int flag_at(int at);                 /* the shot clock's flag is there in the game's own picture */
void flag_done(void);

void palette_watch(void);
const uint8_t *palette_unfaded(void); /* the match's 256 colours when it is not fading, or NULL */
unsigned palette_number(void);        /* another one: they changed */
uint8_t palette_darkest(void);

void court_fill_black(void); /* behind the floor: where the console's court has something, not black */
void court_colours(void);    /* wide.court */

/* The game has given every colour another number, for its menu's, and a darker palette. */
typedef struct {
    uint8_t to[256];              /* what each has become */
    uint8_t unsure[256];          /* it is rare in the picture: the nearest */
    int light[3];                 /* of 256 */
    int left, right, top, bottom; /* the menu's panel */
} Pause;

int pause_look(Pause *p, const uint8_t *screen);
int pause_in_menu(const Pause *p, int x, int y, int more); /* more: so much around it too */
int pause_is_pointer(const Pause *p, int x, int y, uint8_t colour);
int pause_take_pointer(const Pause *p, const uint8_t *screen, uint8_t *px, uint8_t *covered);
void pause_put_pointer(uint32_t *out);
void pause_paint_panel(const Pause *p, uint32_t *out);
