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
int enhance_speech(int bank_size, int number, uint32_t pos, int vol, int16_t *add, int frames);
extern int enhance_pads;                                          /* 1 = the PlayStation controller where the game shows the Saturn one */
extern int enhance_use[3];                                        /* the player's choice: pictures, music, commentary */
extern const char *enhance_what;                    /* tests: what is being replaced */
