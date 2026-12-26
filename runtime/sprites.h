/* Small pictures of the menus and mini-games as the Saturn version has them: full colours, whole outlines, shadows. */
#pragma once
#include <stdint.h>
extern int sprites_there;
const uint8_t *sprites_twin(int file, int set, int frame, int *w, int *h, int *dx, int *dy, const uint8_t **pal);      /* the console's picture for one of sprites.inc, or NULL */
const uint8_t *sprites_picture(const char *name, int number, int *w, int *h, const uint8_t **pal);
#define SHADOW_LEFT 22                              /* of 100: how much of the floor a see-through shadow lets show */
extern int shadows_solid;                          /* the players' shadows on the player selection: black, or the floor shows through */
void sprites_init(const char *dir);                /* once for each console disc */
void sprites_file(const char *name);                /* a picture file (smack\NAME.csf) was opened */
int sprites_seen(const uint8_t *v);                 /* is anything of theirs, or a player that needs a shadow, on the screen v? */
void sprites_paint(uint32_t *out, int w, int per_line, const uint8_t *v, const uint32_t *now_pal);   /* over a picture of the screen v, per_line rows for each of its 200 */
extern int race_ship[2];                            /* the rocket and the car of Space Race: 0 = as they are, 1 to 7 = a ship of the PlayStation's, 8 = another one each time */
void ship_drawn(uint32_t e, int x, int y);          /* the game is about to draw the picture e */
int ships_seen(const uint8_t *v);
void ships_paint(uint32_t *out, int w, int per_line, const uint8_t *v, const uint32_t *now_pal);
int locker_seen(const uint8_t *v);                   /* the locker room, with anything of the consoles' in it */
void locker_paint(uint32_t *out, int w, int per_line, const uint8_t *v, const uint32_t *now_pal, uint32_t (*room)(int x, int y));      /* room: the bare room's colour, 0 = not known */
void pieces_paint(uint32_t *out, int w, int per_line, const uint8_t *v, const uint32_t *now_pal);      /* the furniture of the trophy room */
extern int letters_there, letters_on;               /* the PlayStation's lettering in the menus: found, wanted */
void letters_init(const char *psx_dir);
int letters_seen(const uint8_t *v);
void letters_paint(uint32_t *out, int w, int per_line, const uint8_t *v, const uint32_t *now_pal);
typedef struct { int x, y, w, h, set, frame; const uint8_t *px; } SpriteSeen;       /* set of FLUFF, or -1 */
int sprites_seen_at(int list, int i, SpriteSeen *s);        /* list 0 or 1: the last two times round; 0 = no more */
int pads_seen(const uint8_t *v);                      /* the DOS version's controllers are on the screen v */
void pads_paint(uint32_t *out, int w, int per_line, const uint8_t *v, const uint32_t *now_pal);      /* their outlines in the players' colours */
