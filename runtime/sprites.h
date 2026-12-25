/* Small pictures of the menus and mini-games as the Saturn version has them: full colours, whole outlines, shadows. */
#pragma once
#include <stdint.h>
extern int sprites_there;
extern int shadows_solid;                          /* the players' shadows on the player selection: black, or the floor shows through */
void sprites_init(const char *dir);                /* once for each console disc */
void sprites_file(const char *name);                /* a picture file (smack\NAME.csf) was opened */
int sprites_seen(const uint8_t *v);                 /* is anything of theirs, or a player that needs a shadow, on the screen v? */
void sprites_paint(uint32_t *out, int w, int per_line, const uint8_t *v, const uint32_t *now_pal);   /* over a picture of the screen v, per_line rows for each of its 200 */
int star_seen(const uint8_t *v);                     /* the basketball star of the locker room */
void star_paint(uint32_t *out, int w, int per_line, const uint8_t *v, const uint32_t *now_pal);
void pieces_paint(uint32_t *out, int w, int per_line, const uint8_t *v, const uint32_t *now_pal);      /* the furniture of the trophy room */
extern int letters_there, letters_on;               /* the PlayStation's lettering in the menus: found, wanted */
void letters_init(const char *psx_dir);
int letters_seen(const uint8_t *v);
void letters_paint(uint32_t *out, int w, int per_line, const uint8_t *v, const uint32_t *now_pal);
