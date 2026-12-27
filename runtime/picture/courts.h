/* The courts as the PlayStation and Saturn versions have them: the same places, in 250 colours of their own
 * instead of 50 to 110. */
#pragma once
#include <stdint.h>

typedef struct {
    int w, h;
    uint32_t *rgb;
    int filled, filled_to;
} Court; /* 0xffRRGGBB; the rows where black was filled in, see courts.c */

void courts_init(const char *psx_dir, const char *saturn_dir); /* "" = not there */
extern int courts_there;
/* the DOS picture px (w x h, colours pal, 0 to 63 each): floor or what is behind it. NULL = not known. */
const Court *courts_find(const uint8_t *px, int w, int h, const uint8_t *pal, int floor);
