/* The players as the PlayStation version has them: the same drawings, with the outlines and light the DOS version lost. */
#pragma once
#include <stdint.h>
void chars_init(const char *psx_dir);
extern int chars_there;
const uint8_t *chars_pal(void);                     /* the palette when it last stood still, or NULL */
void chars_palette(void);                           /* once a picture: is the palette settled? */
/* The DOS picture px (w x h, `stride` apart; 0 = nothing) as the PlayStation has it, in the colours of the DOS palette. NULL = not known.
 * It covers left, top, ... more pixels than the DOS picture on each side (0 to 3). */
typedef struct { int w, h, left, top; const uint8_t *px; } CharPicture;
const CharPicture *chars_find(const uint8_t *px, int w, int h, int stride);
