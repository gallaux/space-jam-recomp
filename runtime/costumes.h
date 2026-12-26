/* Seven players in matches as they are in Looney Tunes B-Ball on the SNES (tools/snes.py). Presentation only: the game never knows. */
#pragma once
#include <stdint.h>
typedef struct { int w, h; const uint8_t *px, *pal; } Cloth;                /* pal: 256 colours of 3 */
extern int costumes_on;                             /* the player's choice */
void costumes_init(const char *dir);
int costumes_worn(void);                            /* chosen, and the file is there */
int costume_player(int set);                        /* who that is, for one of main.csf's sets, or -1: no costume */
int costume_pose(int who, int frame, Cloth *c, int *dx, int *dy);           /* instead of the DOS version's picture: from its corner */
int costume_head(int face, Cloth *c);               /* for the corner of the screen: face = number in the game's list of them */
int costume_ball(int who, int frame, int *x, int *y);       /* where they hold the ball, from their feet: 0 = where the DOS version's player does, 2 = it is in their picture */
