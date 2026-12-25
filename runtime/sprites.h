/* Small pictures of the menus and mini-games as the Saturn version has them: full colours, whole outlines, shadows. */
#pragma once
#include <stdint.h>
extern int sprites_there;
void sprites_init(const char *saturn_dir);
void sprites_file(const char *name);                /* a picture file (smack\NAME.csf) was opened */
int sprites_seen(const uint8_t *v);                 /* is anything of theirs on the screen v? */
void sprites_paint(uint32_t *out, int w, int per_line, const uint8_t *v, const uint32_t *now_pal);   /* over a picture of the screen v, per_line rows for each of its 200 */
extern int letters_there, letters_on;               /* the PlayStation's lettering in the menus: found, wanted */
void letters_init(const char *psx_dir);
int letters_seen(const uint8_t *v);
void letters_paint(uint32_t *out, int w, int per_line, const uint8_t *v, const uint32_t *now_pal);
