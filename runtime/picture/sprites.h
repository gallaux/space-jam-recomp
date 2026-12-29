/* The small pictures of the menus and mini-games as the consoles have them: full colours, whole outlines, shadows.
 * Each kind says whether any of it is on the screen, and paints it on a picture of that screen.
 *
 *     sprites.c           the consoles' pictures; what the game drew; most of the menus
 *     player_shadows.c    under the players on the player selection
 *     trophy_furniture.c  Daffy's trophy room
 *     locker_room.c       what is in the locker room
 *     space_race.c        other ships
 *     menu_letters.c      the PlayStation's lettering
 *     menu_pads.c         the DOS version's controllers in the players' colours */
#pragma once
#include <stdint.h>
#include "canvas.h"

/* ------------------------------------------------------------------ the consoles' pictures */
extern int sprites_there;
void sprites_init(const char *dir); /* once for each console disc */

typedef struct {
    int w, h;
    const uint8_t *px, *palette; /* px NULL: there is none. Colour 0 is empty */
    int dx, dy;                  /* where its corner goes, from the DOS picture's */
} Sprite;

Sprite sprites_named(const char *name, int number);

enum { FILE_FLUFF, FILE_TUNE, FILE_HALL, FILE_TOURN, FILE_MAIN, FILE_SHOOTOUT, FILE_LOCKER, FILE_TROPHY, FILE_FRONT };

Sprite sprites_twin(int file, int set, int frame); /* for this one of the DOS version (sprites.inc) */

/* ------------------------------------------------------------------ what the game drew */
void sprites_file(const char *name); /* a picture file (smack\\NAME.csf) was opened */

#define MOST_DRAWN 160

typedef struct {
    int file, set, frame;
    int x, y, w, h;
    uint8_t *px;
    int room; /* bytes at px */
} Drawn;

typedef struct {
    Drawn all[MOST_DRAWN];
    int n;
} DrawnList;

/* The last two times round: the game may be ahead of the screen. back: 0 = the last one, 1 = the one before. */
const DrawnList *sprites_drawn(int back);
int drawn_is(const Drawn *d, int file, int set);

/* ------------------------------------------------------------------ painting */
int sprites_seen(const uint8_t *screen);
void sprites_paint(const Canvas *canvas);

int is_figure(const Drawn *d); /* a player on the player selection, who needs a shadow */
void add_player_shadow(uint8_t *shade, const Drawn *d, const Sprite *console); /* shade: 320 x 200, 1 = in it */

void furniture_paint(const Canvas *canvas);

int locker_seen(const uint8_t *screen);
/* room: the bare room's colour, 0 = not known */
void locker_paint(const Canvas *canvas, uint32_t (*room)(int x, int y));

/* The rocket and the car of Space Race: 0 = as they are, 1 to 7 = a ship of the PlayStation's, 8 = another each time.
 */
#define ANY_SHIP 8
extern int race_ship[2];
void race_file(const char *name); /* a file was opened: does a race begin, or something else? */
int race_is_drawn(void);          /* with the PlayStation's pictures */
void race_draws(void (*as_the_game)(void), int is_plain); /* the game is about to draw something */
void race_done(void);                                     /* its picture is about to be shown */
int race_picture(uint32_t *out, const uint8_t *screen);
int race_paused(uint32_t *out); /* SCREEN_PIXELS of them */

extern int letters_on;
void letters_init(const char *psx_dir);
int letters_seen(const uint8_t *screen);
void letters_paint(const Canvas *canvas);

int pads_seen(const uint8_t *screen);
void pads_paint(const Canvas *canvas);

/* The game chooses a picture of a row of videos (0x2a1f0) before it draws it: its place in the row, or -1. row: where
 * the game keeps their addresses. */
int chosen_video(uint32_t row, int videos, int *frame);
void furniture_chosen(void);
void locker_chosen(void);
void locker_begins(void);
