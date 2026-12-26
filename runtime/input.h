/* Keyboard as the game sees it: one set of held keys per frame, turned into PC scancodes. */
#pragma once
#include <stdint.h>
#define KEY(sc) ((sc) & 0x7f | ((sc) >> 8 == 0xe0 ? 0x80 : 0))   /* scancode 0x1c or 0xe04b -> index 0..255 */
#define PAUSE_KEY 0xff
#define NPADS 4
/* pad state bits, as the game's Gravis GrIP driver returned them */
enum { PAD_UP = 1, PAD_DOWN = 2, PAD_LEFT = 4, PAD_RIGHT = 8, PAD_PASS = 0x10, PAD_TURBO = 0x20, PAD_SWITCH = 0x40, PAD_SHOOT = 0x1000000 };
typedef struct { uint8_t held[32]; uint32_t pad[NPADS]; uint8_t pads, keyed; } InputFrame;   /* keyboard, pads, mask of connected pads, and of those that are really keyboard players 3 and 4 */
static inline void input_set(InputFrame *f, int k) { f->held[k >> 3] |= (uint8_t)(1 << (k & 7)); }
static inline int input_get(const InputFrame *f, int k) { return f->held[k >> 3] >> (k & 7) & 1; }
extern int movie_playing;
int movie_frame(void);                                   /* its current picture, or -1 */
void movie_debug(void);                                /* overrides.c: number of the video on screen, or -1 */
void input_menu_polled(void);
void pads_start(void);
uint32_t pads_read(int device);
int pads_keyed(void);                                    /* mask: pads that stand for keyboard players 3 (the last pad) and 4 */
int player_number(int device);                           /* 0 to 3: controllers first, then the keyboard players; devices as in read_device */
void input_frame(const InputFrame *f);                    /* apply this frame's keys */
int input_script(const char *arg);                        /* "frame:scancode[:length]" for tests; 1 if accepted */
void input_script_add(unsigned frame, InputFrame *f);
/* online (net.cpp): what each player holds, RAW_ bits, into what the game is given on this very screen */
void input_from_raw(const uint16_t *raw, int players, InputFrame *f);
void input_raw_reset(void);
int input_at_main_menu(void);
void input_back_polled(int loses);
int input_can_go_back(void);                             /* Select Team, player selection: 1 Esc leaves for the main menu, -1 that would lose a tournament: no button for it */
int input_boot(InputFrame *f, int players);
int input_in_menu(void);                                  /* the menus use their own keys */
int input_paused(void);
int input_can_pause(void);                              /* in a match or mini-game, where Esc opens the pause menu */
uint16_t input_binding(int player, int action);           /* scancode for this action on the current screen */
