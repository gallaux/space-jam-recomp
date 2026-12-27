/* Widescreen matches: the court to the left and right of what the DOS game shows. Presentation only. */
#pragma once
#include <stdint.h>
#define WIDE_W 426 /* x 200 lines: 16:9 where 320 is 4:3 */

enum { OUTLINES_OFF, OUTLINES_SOLID, OUTLINES_SOFT };

extern int outlines_on;          /* a dark line around the players; soft: one sees through it */
extern int wide_on;              /* the player's choice */
int wide_picture(uint32_t *out); /* a match: out (200 lines, 0xffRRGGBB) is what is on the screen, or more of
                                    it; how wide, or 0 */
