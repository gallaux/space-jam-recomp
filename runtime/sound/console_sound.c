#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "consoles.h"
#include "console_sound.h"
#include "enhance.h"

#define WAV_HEADER 44

static int16_t clipped(int v) { return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }

/* ------------------------------------------------------------------ songs
 * A song in a file, 16 bits, played over and over. */
typedef struct {
    FILE *file;
    long start;      /* of its samples */
    int channels;    /* 1 or 2 */
    uint32_t length; /* in frames */
    uint32_t next;   /* where the file is now */
} Song;

static void song_close(Song *s) {
    if (s->file) fclose(s->file);
    memset(s, 0, sizeof *s);
}

static int song_open_cd(Song *s, int track) { /* a track of the Saturn disc */
    char path[700];
    song_close(s);
    if (!saturn_dir[0]) return 0;
    snprintf(path, sizeof path, "%s/music/track%02d.wav", saturn_dir, track);
    if (!(s->file = fopen(path, "rb"))) return 0;
    fseek(s->file, 0, SEEK_END);
    s->start = WAV_HEADER;
    s->channels = 2;
    s->length = (uint32_t)((ftell(s->file) - WAV_HEADER) / 4);
    s->next = ~0u;
    if (!s->length) song_close(s);
    return s->file != NULL;
}

/* SOUND/MUSIC.SND: WAV files one after the other, with a little between them. */
static int song_open_dos(Song *s, const char *path, int number) {
    enum { MOST_BETWEEN = 4096 };

    uint8_t h[48];
    uint32_t at = 0;
    int between = 0;
    song_close(s);
    if (!(s->file = fopen(path, "rb"))) return 0;
    while (between < MOST_BETWEEN) {
        fseek(s->file, (long)at, SEEK_SET);
        if (fread(h, 1, sizeof h, s->file) < sizeof h) break;
        if (memcmp(h, "RIFF", 4)) {
            at++;
            between++;
            continue;
        }
        if (!number--) {
            s->start = (long)at + WAV_HEADER;
            s->channels = h[22];
            s->length = le32(h + 40) / (2u * (uint32_t)s->channels);
            s->next = ~0u;
            break;
        }
        at += 8 + le32(h + 4);
        between = 0;
    }
    if (!s->length) song_close(s);
    return s->file != NULL;
}

/* gain: of 256 */
static void song_play(Song *s, uint32_t at, int volume, int gain, int16_t *out, int frames) {
    enum { MOST = 4096 };

    static int16_t in[2 * MOST];
    int done = 0, i;
    while (done < frames) {
        uint32_t from = (at + (uint32_t)done) % s->length, want = (uint32_t)(frames - done), got;
        if (want > s->length - from) want = s->length - from;
        if (want > MOST) want = MOST;
        if (from != s->next) fseek(s->file, s->start + (long)from * 2 * s->channels, SEEK_SET);
        if (!(got = (uint32_t)fread(in, 2 * (size_t)s->channels, want, s->file))) break;
        for (i = 0; i < (int)got; i++) {
            out[2 * (done + i)] = clipped(in[i * s->channels] * volume / 127 * gain / 256);
            out[2 * (done + i) + 1] = clipped(in[(i + 1) * s->channels - 1] * volume / 127 * gain / 256);
        }
        done += (int)got;
        s->next = from + got;
    }
    memset(out + 2 * done, 0, (size_t)(frames - done) * 4);
}

/* The game's tracks 0 (a mini-game's), 2 and 3 are on the Saturn disc in real stereo. Track 1 is not. */
int console_music(int track, uint32_t at, int volume, int16_t *out, int frames) {
    static const struct {
        int cd, gain; /* gain: to be as loud as the DOS track */
    } saturn[] = {{10, 256}, {0, 0}, {14, 290}, {15, 256}};

    static Song song;
    static int now = -1;
    const int known = track >= 0 && track < (int)(sizeof saturn / sizeof *saturn) && saturn[track].cd;
    if (!consoles_there() || !saturn_dir[0] || !enhance_use[USE_MUSIC]) return 0;
    if (track != now) {
        now = track;
        song_close(&song);
        if (known && song_open_cd(&song, saturn[track].cd) && rt_cfg.verbose)
            fprintf(stderr, "[better] music %d -> Saturn CD track %d\n", track, saturn[track].cd);
    }
    if (!song.file) return 0;
    song_play(&song, at, volume, saturn[track].gain, out, frames);
    return 1;
}

int menu_song = MENU_SONGS;
static char dos_songs[700];

void menu_song_init(const char *data_dir) { snprintf(dos_songs, sizeof dos_songs, "%s/SOUND/MUSIC.SND", data_dir); }

int menu_song_play(uint32_t at, int volume, int16_t *out, int frames) {
    static const uint8_t dos[MENU_SONGS] = {1, 4, 3, 2, 0}, cd[MENU_SONGS] = {16, 13, 15, 14, 10};
    static Song song;
    static int now = -1;
    int saturn, wanted;
    if (menu_song < 0 || menu_song >= MENU_SONGS || !dos_songs[0]) return 0;
    saturn = saturn_dir[0] && enhance_use[USE_MUSIC];
    wanted = menu_song * 2 + saturn;
    if (wanted != now) {
        now = wanted;
        if (!saturn || !song_open_cd(&song, cd[menu_song])) song_open_dos(&song, dos_songs, dos[menu_song]);
    }
    if (!song.file) return 0;
    song_play(&song, at, volume, 256, out, frames);
    return 1;
}

/* ------------------------------------------------------------------ commentary
 * The Saturn disc has most spoken lines in CD quality (tracks 2 to 8 and 12), the same recordings that the DOS
 * game has at half the sampling rate. The PlayStation's are compressed. */
static const struct Line {
    int bank, number, cd, first, frames, gain;
} lines[] = {

#include "commentary.inc"
};

static struct {
    int bank_size, number, frames, gain;
    int16_t *px;
} said;

static const struct Line *find_line(int bank_size, int number) {
    size_t i;
    for (i = 0; i < sizeof lines / sizeof *lines; i++)
        if (lines[i].bank == bank_size + 1 && lines[i].number == number) return &lines[i];
    return NULL;
}

static void load_line(int bank_size, int number) {
    const struct Line *line = find_line(bank_size, number);
    char path[700];
    FILE *f;
    said.frames = 0;
    said.bank_size = bank_size;
    said.number = number;
    if (rt_cfg.verbose)
        fprintf(stderr, "[speech] %d/%d: %s %d\n", number, bank_size, line ? "Saturn track" : "DOS",
                line ? line->cd : 0);
    if (!line) return;
    snprintf(path, sizeof path, "%s/music/track%02d.wav", saturn_dir, line->cd);
    free(said.px);
    said.px = malloc((size_t)line->frames * 4);
    if (!said.px || !(f = fopen(path, "rb"))) return;
    if (!fseek(f, WAV_HEADER + line->first * 4L, SEEK_SET))
        said.frames = (int)fread(said.px, 4, (size_t)line->frames, f);
    fclose(f);
    said.gain = line->gain;
}

int console_speech(int bank_size, int number, uint32_t at, int volume, int16_t *out, int frames) {
    int i;
    if (!saturn_dir[0] || !enhance_use[USE_SPEECH]) return 0;
    if (bank_size != said.bank_size || number != said.number) load_line(bank_size, number);
    if (!said.frames) return 0;
    for (i = 0; i < 2 * frames; i++) {
        size_t k = 2 * (size_t)at + (size_t)i;
        out[i] = k < 2 * (size_t)said.frames ? clipped(said.px[k] * volume / 127 * said.gain / 256) : 0;
    }
    return 1;
}

/* ------------------------------------------------------------------ the PlayStation's match sounds
 * VABS/BBALL: the first 23 have the numbers they have in the DOS version's GAME.SND. The console's ADPCM: blocks of
 * 16 bytes for 28 samples. */
#define MATCH_SOUNDS  23
#define BLOCK         16
#define BLOCK_SAMPLES 28

static int16_t *adpcm_decoded(const uint8_t *in, long size, int *samples) {
    static const int filter[5][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60}};
    int16_t *out = malloc((size_t)(size / BLOCK * BLOCK_SAMPLES) * sizeof *out);
    int last = 0, before = 0, n = 0, i;
    if (!out) return NULL;
    for (; size >= BLOCK; size -= BLOCK, in += BLOCK) {
        int shift = in[0] & 15, kind = in[0] >> 4;
        if (kind > 4) kind = 4;
        for (i = 0; i < BLOCK_SAMPLES; i++) {
            int c = in[2 + i / 2] >> (i & 1) * 4 & 15, v = shift < 13 ? (c > 7 ? c - 16 : c) * 4096 >> shift : 0;
            v = clipped(v + ((last * filter[kind][0] + before * filter[kind][1] + 32) >> 6));
            before = last;
            last = v;
            out[n++] = (int16_t)v;
        }
    }
    *samples = n;
    return out;
}

static int16_t *load_match_sound(int number, int *samples) {
    enum { HEADER = 32, PROGRAMS = 2048, TONES = 512 }; /* then the sizes, in 8 bytes */

    char path[700];
    long head_size = 0, body_size = 0, sizes, at = 0, size;
    uint8_t *head, *body;
    int16_t *px = NULL;
    int i;
    snprintf(path, sizeof path, "%s/data/VABS/BBALL.VH", psx_dir);
    head = load_file(path, &head_size);
    snprintf(path, sizeof path, "%s/data/VABS/BBALL.VB", psx_dir);
    body = load_file(path, &body_size);
    if (head && body && head_size > HEADER) {
        sizes = HEADER + PROGRAMS + TONES * (long)le16(head + 18);
        if (sizes + 512 <= head_size) {
            for (i = 1; i <= number; i++) at += 8L * (long)le16(head + sizes + 2 * i);
            size = 8L * (long)le16(head + sizes + 2 * i);
            if (size >= BLOCK && at + size <= body_size) px = adpcm_decoded(body + at, size, samples);
        }
    }
    free(head);
    free(body);
    return px;
}

const int16_t *console_match_sound(int number, int *frames) {
    static struct {
        int16_t *px;
        int samples, tried;
    } sounds[MATCH_SOUNDS];

    if (!enhance_use[USE_MUSIC] || !psx_dir[0] || number < 0 || number >= MATCH_SOUNDS) return NULL;
    if (!sounds[number].tried) {
        sounds[number].tried = 1;
        sounds[number].px = load_match_sound(number, &sounds[number].samples);
    }
    *frames = sounds[number].samples;
    return sounds[number].px;
}
