/* Loads SJ.EXE into the emulated memory and runs it; shared by all hosts. */
#include <stdio.h>
#include <stdlib.h>
#include "coro.h"
#include "snap.h"
#include "net.h"
#include "input.h"
#include "cpu.h"
#include "rt.h"
#include "enhance.h"
#include "recomp_sj.h"

static void backtrace_sj(void) {
    uint32_t a, n = 0;
    fprintf(stderr,
            "  eax=%08x ebx=%08x ecx=%08x edx=%08x esi=%08x edi=%08x ebp=%08x esp=%08x\n  stack code addresses:",
            R(0), R(3), R(1), R(2), R(6), R(7), R(5), R(4));
    for (a = R(4); n < 24 && a < R(4) + 2048; a += 4) {
        uint32_t v = RD32(a);
        if (v > G(0x10000) && v < G(0xaf000)) {
            fprintf(stderr, " %x", v - REBASE);
            n++;
        }
    }
    fprintf(stderr, "\n");
}

void rt_fatal(const char *why) {
    fprintf(stderr, "FATAL: %s\n", why);
    backtrace_sj();
    fflush(stderr);
    host_message("The game stopped on an error", why);
    host_exit(99);
}

/* The game leaves: it stays as it is, and the host ends the program once that frame is not to be run again
 * (net.cpp). */
static int leaving, leave_code;

void rt_exit(int code) {
    fflush(stdout);
    leaving = 1;
    leave_code = code;
    for (;;) coro_to_host();
}

static void game_main(int arg) {
    (void)arg;
    SJ_ENTRY();
    rt_exit(0);
}

static char exe[600];
static int restart, quick;

static int boot(void) {
    uint32_t entry, stack;
    dos_reset();
    machine_reset();
    fpu_reset();
    if (!load_le_image(exe, &entry, &stack)) {
        host_message("Game files not found", exe);
        return 0;
    }
    dos_init("C:\\ACCLAIM\\SPACEJAM\\SJ.EXE");
    cur_fn_table = sj_fn_table;
    cur_fn_count = sj_fn_count;
    set_seg(S_CS, SEL_CODE);
    set_seg(S_DS, SEL_DATA);
    set_seg(S_SS, SEL_DATA);
    set_seg(S_ES, SEL_PSP);
    set_seg(S_FS, 0);
    set_seg(S_GS, 0);
    R(4) = stack;
    set_eflags(0x202);
    PUSH32(0);
    if (!coro_new(CORO_GAME, game_main, 0)) {
        host_message("Cannot start", "not enough memory");
        return 0;
    }
    return 1;
}

/* The game's own cheats, given on its command line in 1996 (0x1a5b0): each one is a number, 0 or 1. Online
 * everybody has the host's. */
uint32_t cheats;
static const uint32_t cheat_at[CHEATS] = {0x150530u, 0x15052cu, 0x150534u, 0x150528u, 0x150538u, 0x15053cu,
                                          0x15054cu, 0x150554u, 0x150558u, 0x150548u, 0x150544u, 0x1386f8u,
                                          0x150540u, 0x150560u, 0x150550u, 0x138f14u, 0x15055cu};

/* Which court: bits 17 to 20. 0 and 1 = any of the seven hidden ones, as in 1996; 2 = or the usual one; 3 to
 * 9 = that one. */
uint32_t cheats_now(void) { return net_on() ? net_cheats() : cheats; }

/* The game keeps its options as it writes them to sj.cfg, and once more where it uses them; those of a match
 * are only put there on the main menu. */
/* Before a match the game sleeps for a second, then counts from -120 to 0, two seconds, in the dark: time for
 * a computer of 1996 to have everything ready. Here half a second and those two, 2.5, with the loading screen
 * (enhance.c); or none: from 3, as before the later quarters. */
void F_00048df2(void) {
    if (RD32(R(4)) == G(0x1a83eu)) R(0) = NO_LOADING(cheats_now()) ? 1 : 500;
    F_00048df2_orig();
}

void loading_count(void) {
    if (NO_LOADING(cheats_now()) && RD32(G(0x138724u)) == 0xffffff88u) WR32(G(0x138724u), 3);
}

int options_wanted;
static int options_new;
#define OPTIONS_AT 0x13bb30u

static const struct {
    uint32_t kept, used;
} option_at[NOPTION] = {{0x13bb3au, 0x151f28u}, {0x13bb34u, 0},         {0x13bb3cu, 0x151f2cu},
                        {0x13bb38u, 0x151f24u}, {0x13bb30u, 0x151f14u}, {0x13bbb0u, 0x138e64u},
                        {0x13bb46u, 0xb50f4u},  {0x13bb44u, 0xb50f0u}};

int game_option(int o) {
    int m = (int16_t)RD16(G(option_at[GAME_MINUTES].kept));
    return m < 1 || m > 5 ? -1 : (int16_t)RD16(G(option_at[o].kept));
}

void game_option_set(int o, int v) {
    int before = game_option(o);
    if (before < 0 || net_on()) return;
    WR16(G(option_at[o].kept), v);
    if (o >= GAME_SPEAKER)
        WR16(G(option_at[o].used), v);
    else
        options_new = 1;
    if (o == GAME_MUSIC) sound_music_volume(before, v);
    dos_save_file("SJ.CFG", M + G(OPTIONS_AT), 130);
}

static void put_options(void) {
    int i;
    if (!options_new || !input_at_main_menu()) return;
    options_new = 0;
    for (i = 0; i < GAME_SPEAKER; i++)
        if (option_at[i].used) WR32(G(option_at[i].used), RD16(G(option_at[i].kept)));
}

static void put_cheats(void) {
    uint32_t c = cheats_now();
    int i;
    minigames_frame();
    put_options();
    for (i = 0; i < CHEATS; i++)
        if (!(i == CHEAT_COURTS && (c >> i & 1u) && COURT(c) == 2) && RD32(G(cheat_at[i])) != (c >> i & 1u))
            WR32(G(cheat_at[i]), c >> i & 1u);
}

int game_run(const char *data_dir, const char *save_dir) {
    rt_cfg.cd_dir = data_dir;
    rt_cfg.save_dir = save_dir;
    snprintf(exe, sizeof exe, "%s/SJ.EXE", data_dir);
    snap_region(&leaving, sizeof leaving);
    snap_region(&leave_code, sizeof leave_code);
    clock_init();
    tasks_init();
    cpu_init();
    fpu_init();
    dos_state_init();
    machine_init();
    sound_init();
    input_init();
    overrides_init();
    credits_init();
    minigames_init();
    snap_begin();
    if (!boot()) return 1;
    for (;;) {
        put_cheats();
        coro_to_game();
        if (restart) {
            restart = 0;
            {
                int mini = net_on() ? 0 : minigame_wanted;
                snap_restart();
                minigame_wanted = mini;
            }
            dos_forget_files();
            if (net_on()) net_put_files();
            if (!boot()) return 1;
            continue;
        }
        host_frame();
    }
}

void game_restart(int to_menu) {
    restart = 1;
    quick = to_menu;
}

int game_quick(void) {
    if (quick && input_at_main_menu()) quick = 0;
    return quick;
}

void game_step(void) {
    put_cheats();
    coro_to_game();
}

int game_left(int *code) {
    *code = leave_code;
    return leaving;
}
