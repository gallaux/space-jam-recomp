/* The test host: the game without a window. See "Testing" in docs/how-it-works.md.
 *
 *     sj_headless DATA SAVES OUT FRAMES EVERY [options] [FRAME:KEY[:LENGTH] ...]
 *
 * Runs FRAMES frames, writes a picture every EVERY of them and all the sound to OUT, and prints a checksum. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define sleep_ms(n) Sleep(n)
#else
#include <unistd.h>
#define sleep_ms(n) usleep((n) * 1000)
#endif
#include "cpu.h"
#include "rt.h"
#include "costumes.h"
#include "enhance.h"
#include "film.h"
#include "input.h"
#include "net.h"
#include "online_ui.h"
#include "snap.h"
#include "sound.h"
#include "sprites.h"
#include "wide.h"

#define FNV_START 2166136261u
#define FNV_PRIME 16777619u
#define MAX_POKES 16

static unsigned frame, max_frames, every;
static uint32_t game_sum = FNV_START, picture_sum = FNV_START, sound_sum = FNV_START;
static const char *out_dir, *memory_file;
static int hash_only; /* pictures and sound are only added up, not written */

static uint32_t hashed(uint32_t sum, const void *data, size_t n) {
    const uint8_t *p = data;
    while (n--) sum = (sum ^ *p++) * FNV_PRIME;
    return sum;
}

static double now_ms(void) {
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

void host_message(const char *title, const char *text) { fprintf(stderr, "%s: %s\n", title, text); }

/* --pace: how many new pictures there were in each second */
static int pace_wanted;

static void count_pictures(void) {
    static uint32_t before;
    static unsigned n;
    const uint32_t sum = hashed(FNV_START, M + VGA_BASE, 64000);
    n += sum != before;
    before = sum;
    if (frame % 60 == 59) {
        fprintf(stderr, "[pace] frame %u: %u\n", frame, n);
        n = 0;
    }
}

/* ------------------------------------------------------------------ files */
static void put32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }

/* One picture, 0xRRGGBB: added to the checksum, and written as 24-bit OUT/<name>.bmp. */
static void save_picture(const char *name, const uint32_t *px, int w, int h) {
    static const uint8_t padding[4];
    const size_t line = (size_t)w * 3, row = (line + 3) & ~(size_t)3;
    uint8_t header[54] = {'B', 'M'};
    char path[700];
    FILE *f;
    int x, y;
    for (x = 0; x < w * h; x++) {
        uint32_t rgb = px[x] & 0xffffff;
        picture_sum = hashed(picture_sum, &rgb, 3);
    }
    if (hash_only) return;
    snprintf(path, sizeof path, "%s/%s.bmp", out_dir, name);
    if (!(f = fopen(path, "wb"))) return;
    put32(header + 2, (uint32_t)(sizeof header + row * (size_t)h));
    header[10] = sizeof header;
    header[14] = 40;
    put32(header + 18, (uint32_t)w);
    put32(header + 22, (uint32_t)h);
    header[26] = 1;
    header[28] = 24;
    fwrite(header, 1, sizeof header, f);
    for (y = h - 1; y >= 0; y--) {
        for (x = 0; x < w; x++) fwrite(&px[y * w + x], 1, 3, f);
        fwrite(padding, 1, row - line, f);
    }
    fclose(f);
}

/* The game's own picture (f), the one from the consoles (e, with what it is) and the wide one (x). */
static void save_pictures(void) {
    static uint32_t plain[64000], better[ENH_W * ENH_H], wide[WIDE_W * 200];
    char name[64];
    int i, w;
    for (i = 0; i < 64000; i++) {
        const uint8_t *c = vga_dac + 3 * M[VGA_BASE + i];
        plain[i] = (uint32_t)(c[0] * 255 / 63) << 16 | (uint32_t)(c[1] * 255 / 63) << 8 | (uint32_t)(c[2] * 255 / 63);
    }
    snprintf(name, sizeof name, "f%05u", frame);
    save_picture(name, plain, 320, 200);
    if (enhance_picture(better)) {
        snprintf(name, sizeof name, "e%05u_%s", frame, enhance_what);
        save_picture(name, better, ENH_W, ENH_H);
    }
    if ((w = wide_picture(wide))) {
        snprintf(name, sizeof name, "x%05u", frame);
        save_picture(name, wide, w, 200);
    }
}

static FILE *wav;
static uint32_t wav_bytes, loudest;

static void wav_begin(void) {
    static const uint8_t room_for_header[44];
    char path[700];
    if (hash_only) return;
    snprintf(path, sizeof path, "%s/sound.wav", out_dir);
    if ((wav = fopen(path, "wb"))) fwrite(room_for_header, 1, sizeof room_for_header, wav);
}

static void wav_end(void) {
    uint8_t header[44] = "RIFF....WAVEfmt ";
    if (!wav) return;
    put32(header + 4, 36 + wav_bytes);
    header[16] = 16;
    header[20] = 1;
    header[22] = 2;
    put32(header + 24, SOUND_RATE);
    put32(header + 28, SOUND_RATE * 4);
    header[32] = 4;
    header[34] = 16;
    memcpy(header + 36, "data", 4);
    put32(header + 40, wav_bytes);
    fseek(wav, 0, SEEK_SET);
    fwrite(header, 1, sizeof header, wav);
    fclose(wav);
}

static void save_memory(void) {
    FILE *f = memory_file ? fopen(memory_file, "wb") : NULL;
    if (!f) return;
    fwrite(M, 1, 32u << 20, f);
    fclose(f);
}

/* ------------------------------------------------------------------ --rewind N
 * Every N frames go back 1 to 9 frames and run them again, first with wrong controls, then with the real ones.
 * The run must end exactly as one without it. */
static unsigned rewind_every;

typedef struct {
    double ms;
    unsigned n;
} Timing;

static Timing snapshots, rewinds, steps;

static void timed(Timing *t, double since) {
    t->ms += now_ms() - since;
    t->n++;
}

static void take_snapshot(unsigned f) {
    double start = now_ms();
    snap_take(f);
    timed(&snapshots, start);
}

static void spoil(InputFrame *in, unsigned f) {
    int p;
    for (p = 0; p < NPADS; p++) in->pad[p] ^= f * 2654435761u >> (20 + p) & 0x7f;
    input_set(in, KEY(0xe048 + f % 3));
    if (f % 7 == 0) input_set(in, KEY(0x01));
}

/* The game is as it was at frame `from`, before its controls. */
static void run_again(unsigned from, unsigned to, int with_wrong_controls) {
    static int16_t pcm[2 * SOUND_MAX_FRAMES];
    unsigned f;
    for (f = from; f < to; f++) {
        InputFrame in = {{0}};
        double start;
        input_script_add(f, &in);
        if (with_wrong_controls) spoil(&in, f);
        if (f != from) take_snapshot(f);
        start = now_ms();
        input_frame(&in);
        rt_rehearsing = f + 1 < to;
        game_step();
        rt_rehearsing = 0;
        sound_quiet = 1;
        sound_mix(pcm, sound_due());
        sound_quiet = 0;
        timed(&steps, start);
    }
}

static void rewind_test(void) {
    static uint32_t random = 1;
    if (frame > SNAPS && frame % rewind_every == 0) {
        unsigned back;
        double start;
        random = random * 1103515245u + 12345u;
        back = 1 + (random >> 16) % 9;
        if (snap_back(frame - back)) run_again(frame - back, frame, 1);
        start = now_ms();
        if (!snap_back(frame - back)) rt_fatal("no snapshot to go back to");
        timed(&rewinds, start);
        run_again(frame - back, frame, 0);
    }
    take_snapshot(frame);
}

/* ------------------------------------------------------------------ reaching a place quickly */
static struct {
    unsigned frame, address, value;
} pokes[MAX_POKES];

static int n_pokes;

static void poke_memory(void) {
    int i;
    for (i = 0; i < n_pokes; i++)
        if (pokes[i].frame == frame) WR32(G(pokes[i].address), pokes[i].value);
}

/* --win: 900 frames into each match, its last seconds, 50 points ahead. --half: first those before half-time. */
#define WIN_AFTER     900
#define ANOTHER_MATCH 400 /* frames without one before it */

static enum { PLAY, WIN, WIN_BY_HALF_TIME } winning;

static unsigned half_from;

static void win_match(void) {
    static unsigned began, seen;
    static int half;
    int second_quarter;
    if (!winning || !input_can_pause()) return;
    if (frame - seen > ANOTHER_MATCH) began = frame;
    seen = frame;
    if (half_from && frame >= half_from) winning = WIN_BY_HALF_TIME;
    if (frame - began != WIN_AFTER) return;
    half = !half;
    second_quarter = winning == WIN_BY_HALF_TIME && half;
    WR32(G(0x151744u), 50);                                /* points */
    if (RD32(G(0x138748u)) > 100) WR32(G(0x138748u), 100); /* clock */
    WR32(G(0x138744u), second_quarter ? 1 : 3);            /* quarter, from 0 */
    fprintf(stderr, "[win] frame %u: quarter %d\n", frame, second_quarter ? 2 : 4);
}

/* ------------------------------------------------------------------ online */
static NetOptions net = {0, 2, 1, 0, 1, 0, "127.0.0.1", 0, 0, 0};
static int online;
static unsigned random_players;

void host_text_begin(const char *now, int max) {
    (void)now;
    (void)max;
}

int host_text(char *out, int max) {
    snprintf(out, (size_t)max, "127.0.0.1");
    return frame % 60 != 0;
}

static int join_match(const char *data_dir) {
    int state = 0;
    minigame_online = minigame_wanted;
    minigame_wanted = 0;
    if (net_open(&net, data_dir)) {
        while (!(state = net_waiting())) sleep_ms(5);
        if (state > 0) return 1;
    }
    fprintf(stderr, "%s\n", net_text());
    return 0;
}

/* Keeps the pace of a real game: 60 frames a second. In the script "p1:FRAME:BITS:LENGTH" is what the first
 * person here holds, p2 the second. */
static unsigned hitches; /* frames that came late: two pictures' time after the one before */

static void online_step(void) {
    enum { HITCH = 30 }; /* ms */

    static double due, last;
    uint16_t held[2] = {0};
    InputFrame in = {{0}};
    if (net_booting()) {
        sound_quiet = 0;
        net_ready();
        net_frame(held);
        if (!net_booting()) {
            frame = 0;
            due = now_ms();
        }
        return;
    }
    if (options_wanted) fprintf(stderr, "[online] options opened here, frame %u\n", frame);
    options_wanted = 0;
    input_script_add(frame, &in);
    held[0] = (uint16_t)in.pad[0];
    held[1] = (uint16_t)in.pad[1];
    if (random_players && frame > (minigame_online ? 700u : 2600u)) {
        static uint32_t random = 7;
        if (frame % 9 == 0) random = random * 1103515245u + random_players;
        held[0] |= (uint16_t)(random >> 16 & 0xff);
    }
    due += 1000.0 / 60 + net_slower();
    while (now_ms() < due) sleep_ms(1);
    if (now_ms() > due + 100) due = now_ms();
    while (!net_ready()) sleep_ms(1);
    hitches += last && now_ms() - last > HITCH;
    last = now_ms();
    net_frame(held);
}

static void online_report(void) {
    uint32_t at, sum = net_last_hash(&at);
    int ping, behind, back;
    net_stats(&ping, &behind, &back);
    fprintf(stderr, "[online] ping %d ms, %u hitches, state at frame %u: %08x%s%s\n", ping, hitches, at, sum,
            net_ended() ? ", ended: " : "", net_ended() ? net_ended() : "");
    net_close();
}

/* ------------------------------------------------------------------ the run */
void host_exit(int code) {
    if (net_on()) online_report();
    wav_end();
    save_memory();
    if (rewinds.n)
        fprintf(stderr, "[rewind] %u rewinds, %u frames run again; ms per snapshot %.2f, rewind %.2f, frame %.2f\n",
                rewinds.n, steps.n, snapshots.ms / snapshots.n, rewinds.ms / rewinds.n, steps.ms / steps.n);
    fprintf(stderr,
            "exit code %d, frame %u, speed %.0f %%, virtual %.1f s, sounds %u, peak %u, sound %08x, pictures %08x, "
            "checksum %08x\n",
            code, frame, 100.0 * speed_ticks / (speed_frames ? speed_frames : 1), clock_now() / 1e6, sound_started,
            loudest, sound_sum, picture_sum, game_sum);
    exit(code);
}

static void hear(void) {
    static int16_t pcm[2 * SOUND_MAX_FRAMES];
    int i, n = sound_due();
    sound_mix(pcm, n);
    for (i = 0; i < 2 * n; i++) {
        uint32_t a = (uint32_t)abs(pcm[i]);
        if (a > loudest) loudest = a;
    }
    if (wav) {
        fwrite(pcm, 4, (size_t)n, wav);
        wav_bytes += (uint32_t)n * 4;
    }
    sound_sum = hashed(sound_sum, pcm, 4 * (size_t)n);
    game_sum = sound_hash(game_sum);
}

void host_frame(void) {
    InputFrame in = {{0}};
    int code;
    hear();
    if (frame % 10 == 0) game_sum = hashed(game_sum, M + VGA_BASE, 64000);
    if (pace_wanted) count_pictures();
    if (every && frame % every == 0 && vga_mode == 0x13) {
        save_pictures();
        if (rt_cfg.verbose && movie_playing >= 0)
            fprintf(stderr, "[pic] %u %d %d\n", frame, movie_playing, movie_frame());
    }
    if (rt_cfg.verbose && frame % 60 == 0) movie_debug();
    win_match();
    poke_memory();
    if (++frame >= max_frames) host_exit(0);
    if (net_on()) {
        online_step();
        return;
    }
    if (game_left(&code)) host_exit(code);
    if (rewind_every) rewind_test();
    input_script_add(frame, &in);
    input_frame(&in);
}

/* ------------------------------------------------------------------ options */
static const char *consoles; /* the folder with saturn/ and psx/ */

/* An option sets one thing: a flag to `value`, or the number or text that follows it. */
typedef struct {
    const char *name;

    enum { FLAG, NUMBER, TEXT } kind;

    void *to;
    int value;
} Option;

static const Option options[] = {
    {"-v", FLAG, &rt_cfg.verbose, 1},
    {"-m", TEXT, &memory_file, 0},
    {"--better", TEXT, &consoles, 0},
    {"--check", FLAG, &snap_check, 1},
    {"--cheats", NUMBER, &cheats, 0},
    {"--costumes", FLAG, &costumes_on, 1},
    {"--delay", NUMBER, &net.delay, 0},
    {"--film", FLAG, &film_wanted, 1},
    {"--half", FLAG, &winning, WIN_BY_HALF_TIME},
    {"--hash", FLAG, &hash_only, 1},
    {"--letters", FLAG, &letters_on, 1},
    {"--mini", NUMBER, &minigame_wanted, 0},
    {"--names", FLAG, &names_on, 1},
    {"--name", TEXT, &net.name, 0},
    {"--outlines", FLAG, &outlines_on, 1},
    {"--pace", FLAG, &pace_wanted, 1},
    {"--people", NUMBER, &net.people, 0},
    {"--port", NUMBER, &net.port, 0},
    {"--ps-pads", FLAG, &enhance_pads, 1},
    {"--random", NUMBER, &random_players, 0},
    {"--rewind", NUMBER, &rewind_every, 0},
    {"--sat-pads", FLAG, &enhance_pads, 2},
    {"--soft", FLAG, &outlines_on, 2},
    {"--solid", FLAG, &shadows_solid, 1},
    {"--wide", FLAG, &wide_on, 1},
    {"--win", FLAG, &winning, WIN},
};

static int simple_option(const char *name, const char *next, int *used) {
    size_t i;
    for (i = 0; i < sizeof options / sizeof *options; i++) {
        const Option *o = &options[i];
        if (strcmp(o->name, name)) continue;
        if (o->kind == FLAG) {
            *(int *)o->to = o->value;
            return 1;
        }
        if (!next) return 0;
        if (o->kind == NUMBER)
            *(uint32_t *)o->to = (uint32_t)strtoul(next, NULL, 0);
        else
            *(const char **)o->to = next;
        *used = 1;
        return 1;
    }
    return 0;
}

/* The ones that take several numbers, or set two things. */
static int special_option(const char *name, const char *next) {
    if (!next) return 0;
    if (!strcmp(name, "--ships")) return sscanf(next, "%d,%d", &race_ship[0], &race_ship[1]) == 2;
    if (!strcmp(name, "--net")) return sscanf(next, "%d,%d,%d", &net.lag, &net.jitter, &net.loss) == 3;
    if (!strcmp(name, "--poke"))
        return n_pokes < MAX_POKES &&
               sscanf(next, "%u:%x:%u", &pokes[n_pokes].frame, &pokes[n_pokes].address, &pokes[n_pokes].value) == 3 &&
               ++n_pokes;
    if (!strcmp(name, "--movie")) {
        rt_cfg.test_movie = 1 + atoi(next);
        return 1;
    }
    if (!strcmp(name, "--half-from")) {
        winning = WIN;
        half_from = (unsigned)atoi(next);
        return 1;
    }
    if (!strcmp(name, "--host")) {
        online = net.hosting = 1;
        net.players = atoi(next);
        return 1;
    }
    if (!strcmp(name, "--join")) {
        online = 1;
        net.address = next;
        return 1;
    }
    return 0;
}

static int read_options(int argc, char **argv) {
    int i;
    for (i = 0; i < argc; i++) {
        const char *next = i + 1 < argc ? argv[i + 1] : NULL;
        int used = 0;
        if (argv[i][0] != '-') {
            if (input_script(argv[i])) continue;
        } else if (simple_option(argv[i], next, &used)) {
            i += used;
            continue;
        } else if (special_option(argv[i], next)) {
            i++;
            continue;
        }
        fprintf(stderr, "what is \"%s\"?\n", argv[i]);
        return 0;
    }
    return 1;
}

int main(int argc, char **argv) {
    if (argc < 6 || !read_options(argc - 6, argv + 6)) {
        fprintf(stderr, "sj_headless DATA SAVES OUT FRAMES EVERY [options] [FRAME:KEY[:LENGTH] ...]\n");
        return 2;
    }
    rt_cfg.date = 1798200000; /* 25 December 2026, whatever the day: the game's chance depends on it */
    rt_cfg.save_dir = argv[2];
    out_dir = argv[3];
    max_frames = (unsigned)atoi(argv[4]);
    every = (unsigned)atoi(argv[5]);
    online_forward = 0; /* tests leave the router alone */
    wav_begin();
    if (consoles) enhance_init(consoles, argv[1]);
    if (online && !join_match(argv[1])) return 1;
    return game_run(argv[1], argv[2]);
}
