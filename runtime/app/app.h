/* The program: a window, sound, keyboard and controllers, on SDL2. What its files share.
 *
 *     main.c      starting, one frame, keeping time, online play's side here
 *     controls.c  keyboard and controllers, for the game
 *     screen.c    the picture in the window
 *     glass.c     what a filter does to straight lines
 *     audio.c     the sound device
 *     events.c    window events, the settings menu while it is open
 *     typing.c    names and addresses on the online screens
 *     script.c    scripted runs, for tests */
#pragma once
#include <SDL.h>
#include <stdint.h>
#include "input.h"
#include "settings.h"

/* ------------------------------------------------------------------ main.c */
extern SDL_Window *window;
extern unsigned frame;
extern char base_dir[600];
double now_ms(void);
void say(const char *text); /* a few seconds over the picture */
/* The wait for the others, then this frame's controls. */
void online_frame(const uint16_t held[2]);

/* ------------------------------------------------------------------ controls.c */
void controls_plugged(int index); /* SDL's device events */
void controls_unplugged(SDL_JoystickID id);
SDL_GameController *controls_pad(int player); /* NULL: none */
void controls_key(SDL_Scancode key);          /* pressed: counts even if it is released before the next frame */
void controls_ignore_held(void);              /* what is held now is not for the game until it is released */
int controls_has_pc_key(SDL_Scancode key);
void controls_read(InputFrame *in, const Uint8 *keys);
void controls_read_online(uint16_t held[2]); /* RAW_ bits of net.h, for one or two people here */
int controls_open_menu(SDL_JoystickID id, int button);

/* ------------------------------------------------------------------ screen.c */
int screen_open(void);                 /* 0: SDL_GetError() */
int screen_has_menu(void);             /* with OpenGL only */
void screen_take(void);                /* the game's picture as it is now */
void screen_present(const char *text); /* both, and shown, with this over it (or NULL) */
void screen_rest(void);                /* the last picture again, while the game hurries */
void screen_menu(const char *shot);
void screen_apply_filter(void);
void screen_shot(const uint32_t *rgba, int w, int h, const char *name);
/* From a place in the window to one of the game's 320 x 200, through a filter's curve. 0: there is no window. */
int screen_to_game(int x, int y, float *game_x, float *game_y);
int screen_to_pixels(int x, int y, float *across, float *down); /* window coordinates to drawn pixels */

/* ------------------------------------------------------------------ glass.c */
/* The filter that is on, for a picture w pixels wide shown at `where` of a window W x H. Kept until that changes.
 * NULL: it leaves lines straight. */
typedef struct {
    Glass glass;
    int key[7];
} GlassMemory;

const Glass *glass_of(GlassMemory *memory, int w, SDL_Rect where, int W, int H);

/* ------------------------------------------------------------------ audio.c */
extern int audio_silent; /* tests: a real device, at no volume */
void audio_open(void);
void audio_close(void);
void audio_pause(int on);
double audio_play(int16_t *pcm, int frames, double slower); /* slower: net_slower(). Returns ms by which the next
                                                               frame should come later, to keep the queue even */
void audio_menu_goes_on(void);                              /* the main menu's music, while our menu is open there */
void audio_report(void);

/* ------------------------------------------------------------------ events.c */
void events(void);
void menu_wanted(void);
int menu_run_if_wanted(void); /* 1 = it was open */
void main_menu_mouse(int clicked, int x, int y);
int main_menu_clicked(void); /* 1 = Enter, for the game */
void show_cursor(int in_menu);

/* ------------------------------------------------------------------ typing.c */
int typing_now(void);
int typing_event(const SDL_Event *e); /* 1 = it was for the text */

/* ------------------------------------------------------------------ script.c */
extern unsigned script_frames; /* 0 = played by people */
extern const char *script_shots;
int script_argument(const char *argument); /* 1 = one of its own */
void script_open_pads(void);
void script_step(void);
const Uint8 *script_keys(void);
const char *script_menu(void); /* what to press in our menu, once, at its frame */
