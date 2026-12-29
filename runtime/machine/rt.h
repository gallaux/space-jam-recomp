/* Everything that stands in for DOS, DOS/4GW, the BIOS and the PC of 1996. */
#pragma once
#include <stddef.h>
#include <stdint.h>

/* ------------------------------------------------------------------ memory */
#define PSP_BASE    0x00008000u /* PSP DOS (256 bytes) */
#define ENV_BASE    0x00008200u /* environment and the program's name */
#define LOWMEM_BASE 0x00009000u /* "conventional memory" (DPMI 0x100) */
#define LOWMEM_END  0x0009f000u
#define VGA_BASE    0x000a0000u
#define TASK_STACKS 0x03b00000u /* 300 task stacks of 16 KB (tasks.c), above the heap */
#define REBASE \
    0x00100000u /* the game's image is loaded this much above the addresses in its file (tools/recomp.py) */
#define G(a)      ((a) + REBASE) /* address in the file (as shown by tools/sjdis.py) -> address in M */
#define IMAGE_END G(0x00164000u)
#define HEAP_BASE 0x00280000u /* DPMI heap: above the image, up to TASK_STACKS */

/* selectors (any value will do) */
#define SEL_CODE 0x0170u
#define SEL_DATA 0x0178u
#define SEL_PSP  0x0024u
#define SEL_ENV  0x002cu

void rt_fatal(const char *why);
void rt_exit(int code);
uint32_t sel_base(uint16_t sel);
uint16_t sel_alloc(uint32_t base, uint32_t limit);

typedef struct {
    const char *cd_dir;   /* the DOS disc's files, only read */
    const char *save_dir; /* what the game writes */
    int verbose;
    int test_movie; /* tests: play movie N-1 in place of the first one */
    int virtual_files;
    long long date; /* online: what the game writes stays in memory, and the date is the same for all */
} RtConfig;

extern RtConfig rt_cfg;
int load_le_image(const char *path, uint32_t *entry, uint32_t *stack);

/* DOS */
void dos_int21(void);
void dos_init(const char *exe_dos); /* the program's DOS name, for the environment */
void dos_reset(void);
void machine_reset(void);
void fpu_reset(void);

/* DPMI, interrupts */
void dpmi_int31(void);
extern uint32_t pm_vec_off[256];
extern uint16_t pm_vec_sel[256];
void rt_raise_irq(int irq);
void rt_game_timer(uint32_t callback, uint32_t hz); /* 0 = stop */
void rt_callback(uint32_t addr);                    /* a call as from an interrupt: the processor's state is kept */

/* BIOS */
void bios_int10(void);
void bios_int16(void);
void mouse_int33(void);

/* hardware */
extern uint8_t vga_dac[768]; /* 6 bits a colour */
extern int vga_mode;
extern uint32_t pit_reload; /* PIT counter 0 (0 = 65536) */
uint32_t ports_in(uint32_t port, int size);
void ports_out(uint32_t port, uint32_t v, int size);

/* virtual time (clock.c) */
#define CPU_US_PER_POLL 5      /* emulated CPU speed: virtual time spent per poll */
#define FRAME_US        16667u /* host_frame() period: the game's own timer runs at 60 Hz */
uint64_t host_time_us(void);
/* each module names its part of the game's state (snap.c), once */
void clock_init(void);
void tasks_init(void);
void cpu_init(void);
void fpu_init(void);
void dos_state_init(void);
void machine_init(void);
void sound_init(void);
void input_init(void);
void overrides_init(void);
uint32_t dos_heap_top(void);
void dos_put_file(const char *name, const void *data, size_t n); /* a file of the game's own folder, in memory only */
size_t dos_get_file(const char *name, void *data, size_t max);
int game_left(int *code); /* the game has ended itself */
void game_restart(
    int to_menu); /* at the end of this frame the game starts over; to_menu: hurry to the main menu, unseen */
/* which of the game's animations are pictures of controllers (enhance.c shows others in their place) */
#define PAD_PICTURES    8
#define PADS_CORNER_SET 27 /* of FLUFF: the small one in the corner of the player selection */

typedef struct {
    int slot, set, number, colour;
} PadPicture; /* colour: 1 cyan, 2 red, 3 yellow, 4 green; 0 = unused */

extern const uint8_t player_colour[5][3]; /* the PlayStation's (CIRCLES.HUF), by that number */
extern PadPicture pad_picture[PAD_PICTURES];
int game_quick(void); /* 1 while it hurries */
void dos_forget_files(void);
void game_step(void);     /* run the game to its next frame, from outside it */
extern int rt_no_time;    /* 1 = no time passes and nothing interrupts (wide.c draws) */
extern int rt_rehearsing; /* 1 = a frame is run again and another follows at once: nobody will see it */
extern unsigned speed_ticks, speed_frames; /* of the game's clock at 60 Hz: as many of one as of the other */
uint64_t clock_now(void);
void host_sleep_us(uint64_t us);

/* host: window (app/screen.c) or tests (headless.c) */
void host_frame(void); /* once per frame of virtual time: sound, picture, input */
void host_message(const char *title, const char *text);
void host_exit(int code);            /* does not return */
int host_key_pop(uint8_t *scancode); /* input.c */
int host_key_peek(uint8_t *scancode);
int game_run(const char *data_dir, const char *save_dir);
int dos_map_path(const char *dos, char *out, size_t n, int for_write);
int path_nocase(char *path);

/* keyboard */
extern uint8_t kbd_port60;
#define CHEATS       17
#define CHEAT_COURTS 15
#define COURT(c)     ((c) >> 17 & 15u)
uint32_t cheats_now(void);
extern uint32_t cheats; /* one bit each, in the order of settings.c */

/* minigames.c */
enum { MINI_SHOOTOUT = 1, MINI_HALL, MINI_RACE, MINI_LOCKER, MINI_ESSENCE, MINI_TROPHY };

/* the game's own options (sj.cfg), shown in our menu */
enum { GAME_TYPE, GAME_MINI, GAME_MINUTES, GAME_GOALTEND, GAME_LEVEL, GAME_SPEAKER, GAME_MUSIC, GAME_SFX, NOPTION };

int game_option(int o); /* -1 = not known yet */
void game_option_set(int o, int v);
void dos_save_file(const char *name, const void *data, size_t n);
void sound_music_volume(int before, int now);
extern int main_menu_point,
    main_menu_at;          /* its buttons, by mouse: Play Game, Online Play, Intergalactic Tournament, Options */
extern int options_wanted; /* "Options" was chosen: our menu is to open */
void options_chosen(void); /* online_ui.c */
extern int minigame_wanted, minigame_online; /* now; as the first game of an online match (0 = a match) */
extern int16_t minigame_people[2];           /* who plays, 1 to 4, of a team with several people */
extern const char *const minigame_name[6];
#define NO_LOADING(c) ((c) >> 24 & 1u) /* no wait before a match: everybody's time must be the same */
void loading_count(void);
#define MINI_OF(c) ((int)((c) >> 21 & 7u)) /* in the number everybody online agrees on, above the cheats */
void minigames_init(void);
void minigames_frame(void);
