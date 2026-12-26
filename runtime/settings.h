/* What the player chose (saves/settings.ini) and the settings menu (F1, or the controller's Select or Guide button). */
#pragma once
#include <SDL.h>
#include <stdint.h>
enum { S_FILTER, S_SCALING, S_SHAPE, S_WHOLE, S_FULLSCREEN, S_VSYNC, S_PICTURES, S_MUSIC, S_SPEECH, S_VOLUME, S_PADS, S_WIDE, S_UPSCALE, S_LETTERS, S_SHADOWS, S_OUTLINES, S_SHIPS, S_SONG, S_LOADING, S_COSTUMES, S_CHEAT, NSETTING = S_CHEAT + 17 };
extern int setting[NSETTING]; extern const int setting_default[NSETTING];
enum { ACT_UP, ACT_RIGHT, ACT_DOWN, ACT_LEFT, ACT_PASS, ACT_SHOOT, ACT_TURBO, ACT_SWITCH, NACT };      /* the game's own order */
#define NKEYS 4                                         /* people at the keyboard */
extern int key_bind[NKEYS][NACT];                           /* SDL scancode, or 0 = as in the game's Controller Config */
enum { BTN_PASS, BTN_SHOOT, BTN_TURBO, BTN_SWITCH, BTN_PAUSE, NBTN };
#define BIND_TRIGGER 100                                /* + SDL axis; below: 1 + SDL button; 0 = the usual ones */
extern int pad_bind[4][NBTN];
void settings_load(const char *save_dir);
void settings_save(void);
const char *settings_shader(void);                      /* preset file under shaders/ for the filter or the upscaling chosen, NULL for none */
int settings_filters(void);
int settings_percent(void);                             /* volume */
/* the host's side */
void host_apply(int s);                                 /* a setting changed */
int host_key_of(int player, int action);                /* SDL scancode the game itself has for it */
void host_to_menu(void);                                /* leave what is going on for the main menu */
int host_has_pad(void);                                 /* a controller is plugged in */
void host_menu_sound(int which);                        /* 0 = move, 1 = choose */
enum { P_MAIN, P_GAME, P_DISPLAY, P_LOOKS, P_VERSIONS, P_SOUND, P_CONTROLS, P_CHEATS, P_MINI, NPAGE };
typedef struct { int page; const char *title, *text; const char *const *choices; } Feature;       /* no choices: off or on */
extern const Feature feature[NSETTING];
/* the menu (game_menu.c) */
enum { MENU_UP = 1, MENU_DOWN = 2, MENU_LEFT = 4, MENU_RIGHT = 8, MENU_CONFIRM = 16, MENU_BACK = 32, MENU_NEXT = 64, MENU_LAST = 128 };      /* the next section, the one before */
enum { MENU_MOUSE_MOVE, MENU_MOUSE_CLICK, MENU_MOUSE_BACK, MENU_MOUSE_WHEEL_UP, MENU_MOUSE_WHEEL_DOWN };
extern int menu_still;                                  /* tests: no fading in */
int menu_is_open(void);
void menu_open(void);
void menu_close(void);
void menu_note(const char *text);
enum { MENU_STAY, MENU_QUIT };
int menu_press(unsigned held);                          /* MENU_ bits held now; repeats by itself */
int menu_mouse(int what, float x, float y);
int menu_capturing(void);                               /* 0, 1 = a key, 2 = a controller button */
void menu_captured(int code);                           /* what was pressed; 0 = given up */
void menu_draw(uint32_t *rgba, int w, int h);
const uint32_t *menu_board(int w, int h, int *x, int *y, int *bw, int *bh);
void menu_television(const uint32_t *rgba);
/* how a filter shows the rectangle x y w h of the window W H: from where each pixel comes (across and down, 1/16 pixels), and how bright GLASS_LIGHT is there */
#define GLASS_LIGHT 200
typedef struct { int x, y, w, h, W, H, lines_w; int16_t *from; uint32_t *light; } Glass;
void menu_glass(const Glass *g);                        /* for what is written from now on; NULL: as it is */
