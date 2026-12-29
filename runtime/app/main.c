/* The playable program. The game runs on virtual time (clock.c); host_frame() is called 60 times per virtual second
 * and waits for the real clock there. Sound is mixed on the same clock and queued; its queue length gently steers the
 * pace. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define make_dir(path) _mkdir(path)
#else
#include <sys/stat.h>
#define make_dir(path) mkdir(path, 0755)
#endif
#include "cpu.h"
#include "rt.h"
#include "console_sound.h"
#include "costumes.h"
#include "enhance.h"
#include "film.h"
#include "net.h"
#include "online_ui.h"
#include "sound.h"
#include "sprites.h"
#include "video.h"
#include "wide.h"
#include "app.h"

#define TITLE "Space Jam (unofficial recompilation)"

SDL_Window *window;
unsigned frame;
char base_dir[600];
static uint32_t checksum = 2166136261u; /* scripted runs: the same as sj_headless */

double now_ms(void) { return (double)SDL_GetPerformanceCounter() * 1000.0 / (double)SDL_GetPerformanceFrequency(); }

void host_message(const char *title, const char *text) {
    fprintf(stderr, "%s: %s\n", title, text);
    if (!script_frames) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, text, window);
}

/* ------------------------------------------------------------------ settings */
static void set_bits(uint32_t *flags, uint32_t mask, uint32_t bits) { *flags = (*flags & ~mask) | bits; }

void host_apply(int s) {
    enum { NO_LOADING_BIT = 24, WHICH_COURT = 17 };

    const int now = setting[s];
    switch (s) {
    case S_FILTER: screen_apply_filter(); break;
    case S_FULLSCREEN:
        SDL_SetWindowFullscreen(window, now ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
        SDL_ShowCursor(!now);
        break;
    case S_VSYNC:
        if (screen_has_menu()) video_vsync(now);
        break;
    case S_PICTURES: enhance_use[USE_PICTURES] = !now; break;
    case S_MUSIC: enhance_use[USE_MUSIC] = !now; break;
    case S_SPEECH: enhance_use[USE_SPEECH] = !now; break;
    case S_PADS: enhance_pads = now; break;
    case S_LETTERS: letters_on = now; break;
    case S_SHADOWS: shadows_solid = now; break;
    case S_OUTLINES: outlines_on = now; break;
    case S_NAMES: names_on = now; break;
    case S_COSTUMES: costumes_on = now; break;
    case S_SHIPS: race_ship[0] = race_ship[1] = now ? 0 : ANY_SHIP; break;
    case S_SONG: menu_song = now; break;
    case S_WIDE: wide_on = !now; break;
    case S_LOADING: set_bits(&cheats, 1u << NO_LOADING_BIT, (uint32_t)(now != 0) << NO_LOADING_BIT); break;
    case S_CHEAT + CHEAT_COURTS:
        set_bits(&cheats, 1u << CHEAT_COURTS | 15u << WHICH_COURT,
                 now ? 1u << CHEAT_COURTS | (uint32_t)now << WHICH_COURT : 0);
        break;
    default:
        if (s >= S_CHEAT) set_bits(&cheats, 1u << (s - S_CHEAT), (uint32_t)(now != 0) << (s - S_CHEAT));
    }
}

static void apply_all(void) {
    int s;
    for (s = 0; s < NSETTING; s++) /* the first ones are not off when they are 0 */
        if (s == S_VSYNC || s == S_WIDE || s == S_SHIPS || setting[s]) host_apply(s);
}

/* ------------------------------------------------------------------ online */
#define SAID_FRAMES 360
#define PATIENCE_MS 400

static char said[200];
static unsigned said_until;

void say(const char *text) {
    snprintf(said, sizeof said, "%s", text);
    said_until = frame + SAID_FRAMES;
    fprintf(stderr, "[online] %s\n", text);
}

void host_to_menu(void) {
    if (!net_on()) {
        net_search(0);
        net_close();
    }
    if (!input_at_main_menu()) game_restart(1);
}

static void leave_online(const char *why) {
    net_close();
    online_leave = 0;
    if (why) say(why);
    game_restart(1);
}

void online_frame(const uint16_t held[2]) {
    const double from = now_ms();
    while (!net_ready()) {
        SDL_Delay(1);
        if (now_ms() - from < PATIENCE_MS) continue;
        screen_present("WAITING FOR THE OTHER PLAYERS");
        events();
    }
    net_frame(held);
}

/* In a mini-game, when a team has more people than can play. */
static void say_who_plays(void) {
    static int before;
    const int now = minigame_people[0] | minigame_people[1] << 8;
    NetPlayer players[NPADS];
    char names[2][20], text[60];
    int i, n;
    if (now && !before) {
        n = net_on() ? net_players(players) : 0;
        for (i = 0; i < 2; i++) {
            const int who = minigame_people[i];
            if (who < 1)
                snprintf(names[i], sizeof names[i], "COMPUTER");
            else if (who <= n)
                snprintf(names[i], sizeof names[i], "%.18s", players[who - 1].name);
            else
                snprintf(names[i], sizeof names[i], "PLAYER %d", who);
        }
        snprintf(text, sizeof text, "%s AGAINST %s", names[0], names[1]);
        say(text);
    }
    before = now;
}

static void say_if_ended(void) {
    static int before;
    const char *why = net_ended();
    if (why && !before) say(why);
    before = why != NULL;
}

static void show_ping(void) {
    char title[160];
    int ping, back, deep;
    net_stats(&ping, &back, &deep);
    if (ping >= 0) snprintf(title, sizeof title, "Space Jam - online, %d ms", ping);
    SDL_SetWindowTitle(window, ping >= 0 ? title : TITLE);
}

static int has_focus(void) { return (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0; }

static void next_online(void) {
    static const InputFrame nothing;
    uint16_t held[2] = {0};
    if (script_frames) script_step();
    if (has_focus() || script_frames) controls_read_online(held);
    if (online_leave || (net_ended() && input_at_main_menu())) {
        leave_online(online_leave ? NULL : net_ended());
        input_frame(&nothing);
        return;
    }
    say_if_ended();
    online_frame(held);
    if (frame % 120 == 0) show_ping();
}

/* ------------------------------------------------------------------ keeping time */
static double due;         /* when the next frame is to be shown */
static double shown_at;    /* when the last one was; 0 = it does not count */
static uint64_t last_time; /* of the game's clock */
static double busy_ms, worst_ms;
static unsigned late_frames;

static void time_starts_again(void) {
    due = now_ms();
    shown_at = 0;
}

static void wait_until_due(void) {
    enum { HITCH = 100, TOO_EARLY = 500 };

    const uint64_t time = clock_now();
    double now = now_ms();
    if (shown_at) {
        busy_ms += now - shown_at;
        if (now - shown_at > worst_ms) worst_ms = now - shown_at;
    }
    due += (double)(time - last_time) / 1000.0;
    last_time = time;
    if (now > due + HITCH || due > now + TOO_EARLY) { /* after a hitch, do not rush to catch up */
        late_frames += frame > 0;
        due = now;
    }
    while ((now = now_ms()) < due) SDL_Delay(due - now > 2 ? (Uint32)(due - now - 1) : 0);
    shown_at = now_ms();
}

/* ------------------------------------------------------------------ one frame */
/* The game starts over: unseen and at full speed. */
static void hurry(void) {
    static const uint16_t nothing[2];
    InputFrame in = {{0}};
    if (net_on()) {
        net_ready();
        net_frame(nothing);
        if (!net_booting()) say("CONNECTED");
    } else {
        input_boot(&in, 0);
        input_frame(&in);
    }
    if (frame % 64 == 0) {
        events();
        screen_rest();
    }
    frame += !script_frames;
    last_time = clock_now();
    time_starts_again();
}

static void add_to_checksum(void) {
    int i;
    checksum = sound_hash(checksum);
    if (frame % 10 == 0)
        for (i = 0; i < 64000; i++) checksum = (checksum ^ M[VGA_BASE + i]) * 16777619u;
}

static void next_here(void) {
    InputFrame in = {{0}};
    if (typing_now()) {
        input_frame(&in);
        return;
    }
    if (script_frames) {
        input_script_add(frame, &in);
        script_step();
        controls_read(&in, script_keys());
    } else if (has_focus())
        controls_read(&in, SDL_GetKeyboardState(NULL));
    if (main_menu_clicked()) input_set(&in, KEY(0x1c));
    if (setting[S_FULLSCREEN] && !input_at_main_menu() && SDL_ShowCursor(SDL_QUERY)) SDL_ShowCursor(0);
    input_frame(&in);
}

void host_frame(void) {
    static int16_t pcm[2 * SOUND_MAX_FRAMES];
    const int samples = sound_due();
    double slower;
    int code;
    sound_mix(pcm, samples);
    if (game_left(&code)) {
        if (!net_on()) host_exit(code);
        if (net_final()) {
            leave_online("The match was ended.");
            return;
        }
    }
    if (game_quick() || net_booting()) {
        hurry();
        return;
    }
    if (script_frames) add_to_checksum();
    slower = net_slower();
    due += slower + audio_play(pcm, samples, slower);
    screen_present(frame < said_until ? said : NULL);
    wait_until_due();
    if (++frame == script_frames) host_exit(0);
    events();
    if (menu_run_if_wanted()) time_starts_again();
    say_who_plays();
    if (net_on())
        next_online();
    else
        next_here();
}

/* ------------------------------------------------------------------ the end and the beginning */
void host_exit(int code) {
    if (frame) {
        fprintf(
            stderr,
            "exit code %d, frame %u, sounds %u, checksum %08x; per frame: average %.2f ms, worst %.2f ms; late %u\n",
            code, frame, sound_started, checksum, busy_ms / frame, worst_ms, late_frames);
        audio_report();
    }
    fflush(stderr);
    net_close();
    audio_close();
    SDL_Quit();
    exit(code);
}

static int find_data(char *out, size_t size) {
    static const char *const places[] = {"data", "../data", "../../data"};
    size_t i;
    for (i = 0; i < sizeof places / sizeof *places; i++) {
        char path[700];
        FILE *f;
        snprintf(out, size, "%s%s", base_dir, places[i]);
        snprintf(path, sizeof path, "%s/SJ.EXE", out);
        if (!(f = fopen(path, "rb"))) continue;
        fclose(f);
        return 1;
    }
    return 0;
}

/* The DOS game's own icon, from the player's disc: one picture, 32 x 32 in 256 colours, last line first. */
static void set_icon(const char *data_dir) {
    enum { SIZE = 32, FILE_HEAD = 22, HEAD = 40, COLOURS = 1024, LINE_OF_MASK = SIZE / 8 };

    uint8_t file[FILE_HEAD + HEAD + COLOURS + SIZE * SIZE + SIZE * LINE_OF_MASK];
    const uint8_t *head = file + FILE_HEAD, *palette = head + HEAD, *px = palette + COLOURS, *mask = px + SIZE * SIZE;
    uint32_t argb[SIZE * SIZE];
    char path[720];
    SDL_Surface *surface;
    FILE *f;
    size_t got;
    int x, y;
    snprintf(path, sizeof path, "%s/SJAM.ICO", data_dir);
    if (!(f = fopen(path, "rb"))) return;
    got = fread(file, 1, sizeof file, f);
    fclose(f);
    if (got != sizeof file || file[2] != 1 || file[18] != FILE_HEAD || head[0] != HEAD || head[4] != SIZE ||
        head[14] != 8)
        return;
    for (y = 0; y < SIZE; y++)
        for (x = 0; x < SIZE; x++) {
            const int line = SIZE - 1 - y;
            const uint8_t *c = palette + 4 * px[line * SIZE + x];
            const int clear = mask[line * LINE_OF_MASK + x / 8] >> (7 - x % 8) & 1;
            argb[y * SIZE + x] = clear ? 0 : 0xff000000u | (uint32_t)c[2] << 16 | (uint32_t)c[1] << 8 | c[0];
        }
    surface = SDL_CreateRGBSurfaceWithFormatFrom(argb, SIZE, SIZE, 32, SIZE * 4, SDL_PIXELFORMAT_ARGB8888);
    if (!surface) return;
    SDL_SetWindowIcon(window, surface);
    SDL_FreeSurface(surface);
}

static struct {
    int full_screen, mute, dos_only;
    char save_dir[700];
} options;

static void read_options(int argc, char **argv) {
    int i;
    snprintf(options.save_dir, sizeof options.save_dir, "%ssaves", base_dir);
    for (i = 1; i < argc; i++) {
        const char *option = argv[i], *next = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(option, "--fullscreen"))
            options.full_screen = 1;
        else if (!strcmp(option, "--mute"))
            options.mute = 1;
        else if (!strcmp(option, "--silent"))
            audio_silent = 1;
        else if (!strcmp(option, "--dos-only"))
            options.dos_only = 1;
        else if (next && !strcmp(option, "--saves"))
            snprintf(options.save_dir, sizeof options.save_dir, "%s", argv[++i]);
        else if (next && !strcmp(option, "--test"))
            script_frames = (unsigned)atoi(argv[++i]);
        else if (next && !strcmp(option, "--shots"))
            script_shots = argv[++i];
        else
            script_argument(option);
    }
}

int main(int argc, char **argv) {
    static char data_dir[700], path[760];
    char *base = SDL_GetBasePath();
    snprintf(base_dir, sizeof base_dir, "%s", base ? base : "");
    SDL_free(base);
    read_options(argc, argv);
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, script_frames ? "1" : "0"); /* people play in front */
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER)) {
        host_message("Cannot start SDL", SDL_GetError());
        return 1;
    }
    make_dir(options.save_dir);
    snprintf(path, sizeof path, "%s/log.txt", options.save_dir);
    if (!freopen(path, "w", stderr)) return 1;
    if (!find_data(data_dir, sizeof data_dir)) {
        host_message("Game files not found", "Run build.py with your own Space Jam (DOS) ISO first.");
        return 1;
    }
    settings_load(options.save_dir);
    if (script_frames) online_forward = 0; /* tests leave the router alone */
    if (options.full_screen) setting[S_FULLSCREEN] = 1;
    if (!screen_open()) {
        host_message("Cannot open the window", SDL_GetError());
        return 1;
    }
    SDL_SetWindowTitle(window, TITLE);
    set_icon(data_dir);
    snprintf(path, sizeof path, "%s/..", data_dir);
    if (!options.dos_only) enhance_init(path, data_dir);
    apply_all();
    film_wanted = 1;
    script_open_pads();
    if (!options.mute) audio_open();
    return game_run(data_dir, options.save_dir);
}
