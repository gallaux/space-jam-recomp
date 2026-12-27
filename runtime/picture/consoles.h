/* What the console discs hold (build.py unpacks them), and colours: shared by everything that shows it. */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define SCREEN_W       320
#define SCREEN_H       200 /* the game's own screen */
#define SCREEN_PIXELS  (SCREEN_W * SCREEN_H)
#define CONSOLE_H      240 /* a console's screen is as wide, but has more lines */
#define CONSOLE_PIXELS (SCREEN_W * CONSOLE_H)

extern char saturn_dir[600], psx_dir[600]; /* "" without that disc */
void consoles_find(const char *dir);       /* the folder that holds saturn/ and psx/, or one of them */
int consoles_there(void);

uint8_t *load_file(const char *path, long *size); /* NULL, or to be freed */
uint32_t le32(const uint8_t *p);
uint32_t le16(const uint8_t *p);

/* A whole screen, 320 x 240 0xAARRGGBB, "s:NAME" of the Saturn or "p:NAME" of the PlayStation. NULL without it.
 * Alpha is 0 where the console leaves a pixel out. */
uint32_t *load_screen(const char *name);
/* A PlayStation picture of any size. */
uint32_t *load_psx_picture(const char *name, int w, int h);

/* The 8-bit picture of a file of ART, 320 x 200 from the top, and its palette (768 bytes, or NULL). */
uint8_t *load_art(const char *data_dir, const char *name, uint8_t *palette);

extern uint32_t palette_now[256]; /* what the game's colours look like at this moment */
void read_palette(void);
uint32_t faded(uint32_t rgb, const int light[3]); /* light: of 256, for red, green and blue */
int furthest_channel(uint32_t a, uint32_t b);     /* the largest difference of the three */
int colour_distance(uint32_t a, uint32_t b);      /* their sum */

uint32_t sample_random(void); /* always the same sequence */

/* The parts of enhance.c. Each says 1 if it filled out (ENH_W x ENH_H). They are asked in turn. */
void backgrounds_init(const char *data_dir);
int background_picture(uint32_t *out, const uint8_t *screen);
int pause_picture(uint32_t *out, const uint8_t *screen); /* pause_menu.c: a mini-game's */
int title_card_picture(uint32_t *out, const uint8_t *screen);
int video_picture(uint32_t *out, const uint8_t *screen);
void loading_init(void);
int loading_picture(uint32_t *out, const uint8_t *screen);
void trophy_room_init(void);
void trophy_room_file(const char *name); /* a file was opened */
int trophy_room_picture(uint32_t *out, const uint8_t *screen);
void rooms_init(void);
int room_picture(uint32_t *out, const uint8_t *screen);
uint32_t locker_room_pixel(int x, int y); /* of the whole, 448 x 320, room */
void controllers_init(const char *data_dir);
int controllers_wanted(void);
/* Takes the game's controllers off its screen: 1 = screen_without is one without them. Then puts ours on. */
int controllers_lift(const uint8_t *screen, uint8_t *screen_without);
void controllers_put(uint32_t *out);
int same_ending(const char *path, const char *ending); /* whatever the case */
