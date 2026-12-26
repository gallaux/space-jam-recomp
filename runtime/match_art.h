/* The consoles' ball, crowd, portraits, clocks and signs in a match, and the referee's shadow. wide.c draws the match; this says what else is drawn. */
#pragma once
#include <stdint.h>
extern int art_wanted;                              /* a drawing of wide.c's own: its pictures may be others than the game's */
void art_palette(const uint8_t *pal, unsigned number);    /* the match's colours when it is not fading; another number = they changed */
void art_part(void);                                /* a part of the court is about to be drawn */
int art_sprite(uint32_t e, int x, int y, int xs, int ys);     /* 1 = drawn: a console's picture instead of the one at e */
int art_turned(uint32_t e, int x, int y, int xs, int ys);   /* 1 = e is the referee and the ball is to his left: art_draw_turned draws him the other way round, there */
void art_draw_turned(void);
int art_no_shadow(uint32_t e);                      /* the referee's own, which cannot be seen on a dark floor */
uint32_t art_colour(int at, uint8_t now);           /* what goes on pixel `at` of the part, 0 = nothing; now: the pixel at the end of the drawing */
int art_shade(int at, uint8_t now);
void art_front(uint32_t e, int x, int y, uint32_t from);      /* the game put the picture e in front of the match */
void art_portrait(uint32_t e, int x, int y, int device);
extern uint32_t front_colour[64000];                /* 0xAARRGGBB, 0 = nothing */
extern uint8_t front_hidden[64000], front_corner[64000];
extern uint8_t front_on[64000], front_is[64000];    /* where the game drew any of it, and what */
void art_front_done(void);
uint32_t mark_colour(int device);                     /* wide.c: of the mark under the player of this device (1 to 4 controllers, 6 and 7 keyboards); 0 = nobody's */
int art_sign(const uint8_t *v, const uint8_t **on, const uint32_t **colour);     /* 1 = one of the pop-up signs is on the screen v */
