/* Better pictures, videos and music from the Saturn and PlayStation discs, when build.py found them. Presentation only: this layer reads the game's
 * memory and never writes to it, so a game with it and one without it stay identical (needed for online play). */
#pragma once
#include <stdint.h>
#define ENH_W 320
#define ENH_H 1200                                  /* 6 x 200 DOS lines = 5 x 240 Saturn lines: both fit exactly */
void enhance_init(const char *dir, const char *data_dir);        /* dir holds saturn/ and psx/, or only one, or neither */
int enhance_pixel(const char *bmp, int x, int y, uint32_t *rgb);      /* 1 = the console's pixel for this one of ART/bmp.BMP */
int enhance_loading(uint32_t *out);                 /* the same, only while a match loads: comes before the wide picture, which is ready but still dark */
void loading_file(const char *name);                 /* a file was opened: a match begins to load? */
int enhance_picture(uint32_t *out);                 /* 1 = out (ENH_W x ENH_H, 0xffRRGGBB) replaces the plain picture */
/* 1 = add (stereo) replaces the game's; pos: frames since it began, which may go back (net.cpp) */
int enhance_music(int track, uint32_t pos, int vol, int16_t *add, int frames);
int enhance_menu_song(uint32_t pos, int vol, int16_t *add, int frames);      /* a whole song where the menus repeat 2.5 seconds */
const int16_t *enhance_match_sound(int number, int *frames);        /* the PlayStation's, at CONSOLE_RATE, or NULL */
#define CONSOLE_RATE 15762                          /* a pitch of 1464, of 4096 for 44100 */
extern int menu_song;                                             /* 0 to 4, 5 = as it was */
int enhance_speech(int bank_size, int number, uint32_t pos, int vol, int16_t *add, int frames);
void main_menu_init(const char *data_dir, const uint32_t *background);      /* main_menu.c */
int main_menu_picture(uint32_t *out);
int main_menu_frame(uint32_t *to);                  /* 320 x 240: the same without words, for our own menu. 0 = no console's there, 1 = without the buttons, 2 = with them */
extern int enhance_pads;                                          /* 1 = the PlayStation controller where the game shows the Saturn one */
uint32_t *enhance_screen(const char *name);        /* a whole one, 320 x 240, "p:NAME" or "s:NAME"; NULL without that disc */
extern int enhance_use[3];                                        /* the player's choice: pictures, music, commentary */
extern const char *enhance_what;                    /* tests: what is being replaced */
