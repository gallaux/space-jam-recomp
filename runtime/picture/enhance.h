/* Better pictures, videos and music from the Saturn and PlayStation discs, when build.py found them.
 * Presentation only: this layer reads the game's memory and never writes to it, so a game with it and one without it
 * stay identical (needed for online play). */
#pragma once
#include <stdint.h>

/* The size of these pictures: 6 x 200 lines of DOS = 5 x 240 of a console, so both fit exactly. */
#define ENH_W                320
#define ENH_H                1200
#define ENH_PER_DOS_LINE     6
#define ENH_PER_CONSOLE_LINE 5

/* dir holds saturn/ and psx/, or only one, or neither */
void enhance_init(const char *dir, const char *data_dir);

/* 1 = out (ENH_W x ENH_H, 0xffRRGGBB) replaces the plain picture */
int enhance_picture(uint32_t *out);
/* The same, only while a match loads: comes before the wide picture, which is ready but still dark */
int enhance_loading(uint32_t *out);
void loading_file(const char *name); /* a file was opened: a match begins to load? */

/* 1 = the console's pixel for this one of ART/<art>.BMP */
int enhance_pixel(const char *art, int x, int y, uint32_t *rgb);
/* A whole screen, 320 x 240, "p:NAME" or "s:NAME", to be freed; NULL without that disc */
uint32_t *enhance_screen(const char *name);

/* main_menu.c */
void main_menu_init(const char *data_dir, const uint32_t *background);
int main_menu_picture(uint32_t *out);
/* 320 x 240: the same without words, for our own menu. 0 = no console's there, 1 = without the buttons, 2 = with them
 */
int main_menu_frame(uint32_t *to);

/* credits.c */
void credits_init(void);
int credits_picture(uint32_t *out);

/* What the player chose. */
enum { USE_PICTURES, USE_MUSIC, USE_SPEECH };

extern int enhance_use[3];

enum { PADS_DOS, PADS_PSX, PADS_SATURN };

extern int enhance_pads; /* whose controllers are shown */

extern int names_on;             /* under the players, online (player_names.c) */
extern const char *enhance_what; /* tests: what is being replaced */
