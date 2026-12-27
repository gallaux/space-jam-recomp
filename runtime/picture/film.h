/* The film that opens a tournament, from the PlayStation: 30 seconds where the DOS one has 16. */
#pragma once
#include <stdint.h>

extern int film_wanted; /* 0 = the DOS one: the only improvement that takes time from the game */

void film_init(void);
void film_starts(int movie); /* the game is about to play this video */
void film_ends(void);
int film_holds(uint32_t picture, uint32_t of);      /* 1 = too early for the DOS video's next one */
int film_picture(void);                             /* the picture to show now, from 0; -1 = no film */
const int16_t *film_sound(int *samples, int *rate); /* all of it, on one channel */
