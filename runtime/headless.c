/* Headless test host: sj_headless DATA_DIR SAVE_DIR OUT_DIR FRAMES EVERY [-v] [-m FILE: dump 16 MB of memory at the end] [frame:scancode[:length] ...]
 * Writes a picture every EVERY frames, all the sound to OUT_DIR/sound.wav, and a checksum of the whole run. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "costumes.h"
#include "cpu.h"
#include "rt.h"
#include "input.h"
#include "snap.h"
#include <time.h>
#include "net.h"
#include "online_ui.h"
#include "wide.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define sleep_ms(n) Sleep(n)
#else
#include <unistd.h>
#define sleep_ms(n) usleep((n) * 1000)
#endif
#include "sound.h"
#include "enhance.h"
#include "sprites.h"

static unsigned frame, max_frames, every, crc = 2166136261u;
static unsigned half_from;
static int winning;                                  /* --win: every match is won soon; --half: by way of half-time */
static unsigned poke[16][3]; static int npoke;               /* frame, address, value: to reach a place in the game quickly */
static const char *outdir;
static FILE *wav;
static uint32_t wav_bytes, loud;
static const char *mem_file, *saturn;

static void p32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static void hash(const void *d, size_t n) { const uint8_t *p = d; while (n--) crc = (crc ^ *p++) * 16777619u; }

void host_message(const char *title, const char *text) { fprintf(stderr, "%s: %s\n", title, text); }
static unsigned rewind_every; static double t_take, t_back, t_step; static unsigned n_take, n_back, n_step;
static unsigned net_random;
void host_exit(int c) {
    if (net_on()) { uint32_t f, h = net_last_hash(&f); int a, b, d; net_stats(&a, &b, &d); fprintf(stderr, "[online] ping %d ms, state at frame %u: %08x%s%s\n", a, f, h, net_ended() ? ", ended: " : "", net_ended() ? net_ended() : ""); net_close(); }
    if (wav) {
        uint8_t h[44] = "RIFF....WAVEfmt "; p32(h + 4, 36 + wav_bytes); p32(h + 16, 16); h[20] = 1; h[22] = 2; p32(h + 24, SOUND_RATE);
        p32(h + 28, SOUND_RATE * 4); h[32] = 4; h[34] = 16; memcpy(h + 36, "data", 4); p32(h + 40, wav_bytes);
        fseek(wav, 0, SEEK_SET); fwrite(h, 1, 44, wav); fclose(wav);
    }
    if (mem_file) { FILE *f = fopen(mem_file, "wb"); if (f) { fwrite(M, 1, 32u << 20, f); fclose(f); } }
    if (n_back) fprintf(stderr, "[rewind] %u rewinds, %u frames run again; per snapshot %.2f ms, per rewind %.2f ms, per frame %.2f ms\n", n_back, n_step, t_take / n_take, t_back / n_back, t_step / n_step);
    fprintf(stderr, "exit code %d, frame %u, virtual %.1f s, sounds %u, peak %u, checksum %08x\n", c, frame, clock_now() / 1e6, sound_started, loud, crc);
    exit(c);
}
static uint32_t enh[ENH_W * ENH_H];
static void write_enhanced(void) {              /* 320 x 1200, 24 bits; compare with f*.bmp */
    char path[600]; uint8_t h[54] = {'B', 'M'}; int y, x; FILE *f;
    if (!enhance_picture(enh)) return;
    snprintf(path, sizeof path, "%s/e%05u_%s.bmp", outdir, frame, enhance_what);
    if (!(f = fopen(path, "wb"))) return;
    p32(h + 2, 54 + 320 * 1200 * 3); p32(h + 10, 54); p32(h + 14, 40); p32(h + 18, 320); p32(h + 22, 1200); h[26] = 1; h[28] = 24;
    fwrite(h, 1, 54, f);
    for (y = ENH_H - 1; y >= 0; y--) for (x = 0; x < 320; x++) fwrite(&enh[y * 320 + x], 1, 3, f);
    fclose(f);
}
static void write_wide(void) {
    static uint32_t w[WIDE_W * 200]; char path[600]; uint8_t h[54] = {'B', 'M'}, pad[4] = {0}; int y, x, row; FILE *f;
    int ww = wide_picture(w); if (!ww) return; row = (ww * 3 + 3) & ~3;
    snprintf(path, sizeof path, "%s/x%05u.bmp", outdir, frame);
    if (!(f = fopen(path, "wb"))) return;
    p32(h + 2, 54 + (uint32_t)row * 200); p32(h + 10, 54); p32(h + 14, 40); p32(h + 18, ww); p32(h + 22, 200); h[26] = 1; h[28] = 24;
    fwrite(h, 1, 54, f);
    for (y = 199; y >= 0; y--) { for (x = 0; x < ww; x++) fwrite(&w[y * ww + x], 1, 3, f); fwrite(pad, 1, (size_t)(row - ww * 3), f); }
    fclose(f);
}
static void write_bmp(void) {
    char path[600]; uint8_t h[1078] = {'B', 'M'}; int y, i, c; FILE *f;
    snprintf(path, sizeof path, "%s/f%05u.bmp", outdir, frame);
    if (!(f = fopen(path, "wb"))) return;
    p32(h + 2, 1078 + 64000); p32(h + 10, 1078); p32(h + 14, 40); p32(h + 18, 320); p32(h + 22, 200);
    h[26] = 1; h[28] = 8; p32(h + 34, 64000); p32(h + 46, 256);
    for (i = 0; i < 256; i++) for (c = 0; c < 3; c++) h[54 + i * 4 + c] = (uint8_t)(vga_dac[i * 3 + 2 - c] * 255 / 63);
    fwrite(h, 1, sizeof h, f);
    for (y = 199; y >= 0; y--) fwrite(M + VGA_BASE + y * 320, 1, 320, f);
    fclose(f);
}
/* "--rewind N": every N frames go back 1 to 9 frames and run them again, first with wrong controls, then with the real ones.
 * The run must end exactly as one without it. */
static double ms(void) { struct timespec t; timespec_get(&t, TIME_UTC); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static void again(unsigned from, unsigned to, int wrong) {      /* the game is as it was at frame `from`, before its controls */
    static int16_t pcm[2 * SOUND_MAX_FRAMES]; unsigned f;
    for (f = from; f < to; f++) {
        InputFrame in = {{0}}; double t = ms();
        input_script_add(f, &in);
        if (wrong) { int p; for (p = 0; p < NPADS; p++) in.pad[p] ^= f * 2654435761u >> (20 + p) & 0x7f; input_set(&in, KEY(0xe048 + f % 3)); if (f % 7 == 0) input_set(&in, KEY(0x01)); }
        if (f != from) { snap_take(f); t_take += ms() - t; n_take++; }
        t = ms(); input_frame(&in); game_step(); sound_quiet = 1; sound_mix(pcm, sound_due()); sound_quiet = 0; t_step += ms() - t; n_step++;
    }
}
static void rewind_test(void) {
    static uint32_t r = 1; unsigned back; double t;
    if (frame > 12 && frame % rewind_every == 0) {
        r = r * 1103515245u + 12345u; back = 1 + (r >> 16) % 9;
        if (snap_back(frame - back)) again(frame - back, frame, 1);
        t = ms(); if (!snap_back(frame - back)) rt_fatal("no snapshot to go back to"); t_back += ms() - t; n_back++;
        again(frame - back, frame, 0);
    }
    t = ms(); snap_take(frame); t_take += ms() - t; n_take++;
}
void host_text_begin(const char *now, int max) { (void)now; (void)max; }
int host_text(char *out, int max) { snprintf(out, (size_t)max, "127.0.0.1"); return frame % 60 != 0; }
void host_frame(void) {
    static int16_t pcm[2 * SOUND_MAX_FRAMES];
    InputFrame in = {{0}};
    int i, n = sound_due();
    sound_mix(pcm, n);
    for (i = 0; i < 2 * n; i++) { uint32_t a = (uint32_t)abs(pcm[i]); if (a > loud) loud = a; }
    if (wav) { fwrite(pcm, 4, (size_t)n, wav); wav_bytes += (uint32_t)n * 4; }
    crc = sound_hash(crc); if (frame % 10 == 0) hash(M + VGA_BASE, 64000);
    if (every && frame % every == 0 && vga_mode == 0x13) { write_bmp(); write_enhanced(); write_wide(); if (rt_cfg.verbose && movie_playing >= 0) fprintf(stderr, "[pic] %u %d %d\n", frame, movie_playing, movie_frame()); }
    if (rt_cfg.verbose && frame % 60 == 0) movie_debug();
    if (winning && input_can_pause()) {                 /* 900 frames into each match: its last 10 seconds, or first the 10 before half-time, 50 points ahead */
        static unsigned began, seen; static int half; if (frame - seen > 400) { began = frame; } seen = frame;
        if (half_from && frame >= half_from) winning = 2;
        if (frame - began == 900) { half = !half; WR32(G(0x151744u), 50); if (RD32(G(0x138748u)) > 100) WR32(G(0x138748u), 100); WR32(G(0x138744u), winning == 2 && half ? 1 : 3); fprintf(stderr, "[win] frame %u: quarter %d\n", frame, winning == 2 && half ? 2 : 4); }
    }
    { int k; for (k = 0; k < npoke; k++) if (poke[k][0] == frame) WR32(G(poke[k][1]), poke[k][2]); }
    if (++frame >= max_frames) host_exit(0);
    if (net_on()) {                                 /* script "p1:FRAME:RAW BITS:LEN" (p2: the second person here), at 60 frames a second */
        static double due; uint16_t raw[2] = {0}; int p;
        if (net_booting()) { sound_quiet = 0; net_ready(); net_frame(raw); if (!net_booting()) { frame = 0; due = ms(); } return; }
        input_script_add(frame, &in); for (p = 0; p < 2; p++) raw[p] = (uint16_t)in.pad[p];
        if (net_random && frame > (minigame_online ? 700u : 2600u)) { static uint32_t q = 7; if (frame % 9 == 0) q = q * 1103515245u + net_random; raw[0] |= (uint16_t)(q >> 16 & 0x0ff); }
        due += 1000.0 / 60; while (ms() < due) sleep_ms(1); if (ms() > due + 100) due = ms();
        while (!net_ready()) sleep_ms(1);
        net_frame(raw); return;
    }
    if (game_left(&i)) host_exit(i);
    if (rewind_every) rewind_test();
    input_script_add(frame, &in);
    input_frame(&in);
}
int main(int argc, char **argv) {
    static NetOptions no = {0, 2, 1, 0, 1, 0, "127.0.0.1", 0, 0, 0}; int online = 0;
    char p[600]; int i;
    if (argc < 6) return 2;
    rt_cfg.date = 1798200000;                       /* 25 December 2026, whatever the day: the game's chance depends on it */
    outdir = argv[3]; max_frames = (unsigned)atoi(argv[4]); every = (unsigned)atoi(argv[5]);
    for (i = 6; i < argc; i++) if (!strcmp(argv[i], "-v")) rt_cfg.verbose = 1; else if (!strcmp(argv[i], "--mini") && i + 1 < argc) minigame_wanted = atoi(argv[++i]); else if (!strcmp(argv[i], "--letters")) letters_on = 1; else if (!strcmp(argv[i], "--costumes")) costumes_on = 1; else if (!strcmp(argv[i], "--ships") && i + 1 < argc) { if (sscanf(argv[++i], "%d,%d", &race_ship[0], &race_ship[1]) != 2) return 2; } else if (!strcmp(argv[i], "--solid")) shadows_solid = 1; else if (!strcmp(argv[i], "--outlines")) outlines_on = 1; else if (!strcmp(argv[i], "--soft")) outlines_on = 2; else if (!strcmp(argv[i], "--win")) winning = 1; else if (!strcmp(argv[i], "--half")) winning = 2; else if (!strcmp(argv[i], "--half-from") && i + 1 < argc) { winning = 1; half_from = (unsigned)atoi(argv[++i]); } else if (!strcmp(argv[i], "--cheats") && i + 1 < argc) cheats = (uint32_t)strtoul(argv[++i], NULL, 0); else if (!strcmp(argv[i], "--poke") && i + 1 < argc && npoke < 16) { if (sscanf(argv[++i], "%u:%x:%u", &poke[npoke][0], &poke[npoke][1], &poke[npoke][2]) == 3) npoke++; } else if (!strcmp(argv[i], "--rewind") && i + 1 < argc) rewind_every = (unsigned)atoi(argv[++i]); else if (!strcmp(argv[i], "--port") && i + 1 < argc) no.port = atoi(argv[++i]); else if (!strcmp(argv[i], "--host")) { online = no.hosting = 1; no.players = atoi(argv[++i]); } else if (!strcmp(argv[i], "--join")) { online = 1; no.address = argv[++i]; } else if (!strcmp(argv[i], "--people")) no.people = atoi(argv[++i]); else if (!strcmp(argv[i], "--delay")) no.delay = atoi(argv[++i]); else if (!strcmp(argv[i], "--net")) sscanf(argv[++i], "%d,%d,%d", &no.lag, &no.jitter, &no.loss); else if (!strcmp(argv[i], "--random")) net_random = (unsigned)atoi(argv[++i]); else if (!strcmp(argv[i], "--check")) snap_check = 1; else if (!strcmp(argv[i], "--ps-pads")) enhance_pads = 1; else if (!strcmp(argv[i], "--sat-pads")) enhance_pads = 2; else if (!strcmp(argv[i], "--wide")) wide_on = 1; else if (!strcmp(argv[i], "--better") && i + 1 < argc) saturn = argv[++i]; else if (!strcmp(argv[i], "--movie") && i + 1 < argc) rt_cfg.test_movie = 1 + atoi(argv[++i]); else if (!strcmp(argv[i], "-m") && i + 1 < argc) mem_file = argv[++i]; else input_script(argv[i]);
    snprintf(p, sizeof p, "%s/sound.wav", outdir); if ((wav = fopen(p, "wb"))) fwrite(p, 1, 44, wav);
    online_forward = 0;                             /* tests leave the router alone */
    if (saturn) enhance_init(saturn, argv[1]);
    if (online) {
        minigame_online = minigame_wanted; minigame_wanted = 0;
        rt_cfg.save_dir = argv[2]; int w = 0;
        if (!net_open(&no, argv[1])) { fprintf(stderr, "%s\n", net_text()); return 1; }
        while (!(w = net_waiting())) sleep_ms(5);
        if (w < 0) { fprintf(stderr, "%s\n", net_text()); return 1; }
    }
    return game_run(argv[1], argv[2]);
}
