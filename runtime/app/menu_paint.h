/* Painting the settings menu: its pictures (menu_art.c) and how they and its words go onto the window (menu_paint.c).
 * Everything is placed on the television, 1280 x 960, however large that is in the window. */
#pragma once
#include <stdint.h>

/* ------------------------------------------------------------------ pictures */
typedef struct {
    int w, h;
    uint8_t *px;
} Image;

void menu_art_load(void);
extern Image menu_gun;         /* red, green, blue, alpha */
extern Image menu_board_image; /* red, green, blue. 240 lines: a console's, else the DOS version's, larger */
extern int menu_board_buttons; /* it has the three buttons */

/* ------------------------------------------------------------------ the window */
#define BOARD_W 1280
#define BOARD_H 960
extern const float menu_button_x[3]; /* the middles of the three buttons */
#define MENU_BUTTON_Y (menu_board_buttons ? 864 : 885)

typedef struct {
    float x, y, w, h;
} Area;

void paint_on(uint32_t *rgba, int w, int h);
int paint_inside(const Area *a, float x, float y); /* is this place of the window in it? */
void paint_through_glass(float *x, float *y);      /* a place of the window, as the filter bends it */

void paint_television(void);

/* What is written between these is in large pixels: so many from left to right on the television. It appears when it
 * is all there, through the filter's glass if there is one. */
#define MENU_PIXELS      320 /* as the main menu */
#define MENU_FINE_PIXELS 640 /* for small letters */
void paint_words_begin(int across);
void paint_words_end(void);

/* ------------------------------------------------------------------ words
 * The lettering of the game's own options screen (capitals) and of the main menu's buttons (small letters too). */
typedef struct {
    float body[3], light[3],
        shade[3]; /* red, green, blue: the letters, their upper left edges, their lower right ones */
    int small;    /* small letters are small, not capitals */
} Ink;

extern const Ink INK_LIT, INK_DIM, INK_HELP, INK_BUTTON_LIT,
    INK_BUTTON_DIM; /* the first two and the last: the game's */

/* A letter (menu_font.c), GLYPH_FINE pixels for a capital's height. */
#define GLYPH_FINE 56
#define GLYPH_EDGE 12 /* pixels around */

typedef struct {
    float w; /* of a capital's height; the next one begins there */
    int fine_w, fine_h;
    float *distance; /* of each pixel to the outline; less than 0: inside */
    float *light;    /* 1: the light is full on it; -1: in the shade */
} Glyph;

const Glyph *menu_glyph(int c, int small); /* NULL: a space */

float text_width(const char *s, float size); /* in capitals */
float text_width_of(const char *s, float size, int small);
void text(float x, float y, float size, const Ink *ink, const char *s); /* size: of a capital; y: its foot */
void text_middle(float x, float y, float size, const Ink *ink, const char *s);

/* A text in lines no wider than w, at x or with their middles there. Returns how many; ink NULL: only counts them. */
typedef struct {
    float x, y, w, size, step;
    int centred, most;
} TextBlock;

int text_wrapped(const TextBlock *b, const Ink *ink, const char *s);

void paint_box(float x, float y, float w, float h, const float *rgb, float opacity);
void paint_gun(float x, float y,
               float room); /* its middle; it moves a little. room: for the DOS version's, wider, gun */

/* The middle of the picture `from`, as large as it is there, put at x, y. */
void paint_sample(const uint32_t *from, float x, float y, float w, float h);
void paint_fade(const uint32_t *from, uint32_t part); /* part: of 256, how much of the menu */
