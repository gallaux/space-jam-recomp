#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rt.h"
#include "sound.h"
#include "app.h"

#define BYTES       4                      /* a stereo frame */
#define MOST_QUEUED (SOUND_RATE / 5)       /* never let delay build up */
#define TOO_MUCH    (SOUND_RATE * 7 / 100) /* hold 40 to 70 ms */
#define TOO_LITTLE  (SOUND_RATE * 4 / 100)
#define REST        (SOUND_RATE / 20)
#define WARM_UP     60 /* frames that do not count for the report */

int audio_silent;
static SDL_AudioDeviceID device;
static unsigned gaps, least = ~0u, most;

static SDL_AudioDeviceID open_device(void) {
    SDL_AudioSpec want = {0};
    want.freq = SOUND_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 512;
    return SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
}

static void queue_rest(void) {
    static const int16_t rest[2 * REST];
    SDL_QueueAudio(device, rest, sizeof rest);
}

void audio_open(void) {
    if (!(device = open_device())) {
        fprintf(stderr, "no sound: %s\n", SDL_GetError());
        return;
    }
    queue_rest();
    SDL_PauseAudioDevice(device, 0);
}

void audio_close(void) {
    if (device) SDL_CloseAudioDevice(device);
}

void audio_pause(int on) {
    if (device) SDL_PauseAudioDevice(device, on);
}

static unsigned queued(void) { return SDL_GetQueuedAudioSize(device) / BYTES; }

/* The same sound, a little longer. */
static int stretched(int16_t *out, const int16_t *pcm, int frames, double longer) {
    const int n = (int)(frames * longer);
    int i, c;
    for (i = 0; i < n; i++) {
        const double at = (double)i * (frames - 1) / (n - 1);
        const int from = (int)at, next = from + 1 < frames ? from + 1 : from;
        for (c = 0; c < 2; c++)
            out[2 * i + c] = (int16_t)(pcm[2 * from + c] + (pcm[2 * next + c] - pcm[2 * from + c]) * (at - from));
    }
    return n;
}

double audio_play(int16_t *pcm, int frames, double slower) {
    static int16_t more[2 * (SOUND_MAX_FRAMES + SOUND_MAX_FRAMES / 8)];
    unsigned q;
    int i;
    if (!device) return 0;
    q = queued();
    if (frame > WARM_UP) {
        if (q < least) least = q;
        if (q > most) most = q;
    }
    if (!q) { /* ran dry: one short pause, not a crackle until it has filled up again */
        queue_rest();
        gaps += frame > WARM_UP;
    }
    if (audio_silent)
        memset(pcm, 0, (size_t)frames * BYTES);
    else if (setting[S_VOLUME])
        for (i = 0; i < 2 * frames; i++) pcm[i] = (int16_t)(pcm[i] * settings_percent() / 100);
    if (slower > 0 && frames > 1) {
        frames = stretched(more, pcm, frames, 1 + slower / (1000.0 / 60));
        pcm = more;
    }
    if (q < MOST_QUEUED) SDL_QueueAudio(device, pcm, (Uint32)frames * BYTES);
    return q > TOO_MUCH ? 0.15 : q < TOO_LITTLE ? -0.15 : 0;
}

void audio_menu_goes_on(void) {
    static int16_t pcm[2 * SOUND_MAX_FRAMES];
    while (device && queued() < SOUND_RATE / 15) {
        sound_mix(pcm, SOUND_RATE / 60);
        audio_play(pcm, SOUND_RATE / 60, 0);
    }
}

void audio_report(void) { fprintf(stderr, "sound: gaps %u, queue %u to %u ms\n", gaps, least / 44, most / 44); }

/* ------------------------------------------------------------------ the main menu's own clicks
 * Two sounds of SOUND/PSELECT.SND: offsets, then WAV files. They have a device of their own, to be heard at once. */
#define FIRST_CLICK 0x16
#define CLICKS      2

typedef struct {
    int16_t *px;
    Uint32 bytes;
} Click;

static Click decoded(uint8_t *wav, uint32_t size) {
    Click click = {NULL, 0};
    SDL_AudioSpec spec;
    SDL_AudioCVT cvt;
    uint8_t *raw;
    Uint32 length;
    if (!SDL_LoadWAV_RW(SDL_RWFromMem(wav, (int)size), 1, &spec, &raw, &length)) return click;
    if (SDL_BuildAudioCVT(&cvt, spec.format, spec.channels, spec.freq, AUDIO_S16SYS, 2, SOUND_RATE) >= 0 &&
        (cvt.buf = malloc(length * (size_t)cvt.len_mult))) {
        memcpy(cvt.buf, raw, length);
        cvt.len = (int)length;
        SDL_ConvertAudio(&cvt);
        click.px = (int16_t *)cvt.buf;
        click.bytes = cvt.needed ? (Uint32)cvt.len_cvt : length;
    }
    SDL_FreeWAV(raw);
    return click;
}

static void load_clicks(Click clicks[CLICKS]) {
    enum { MOST = 4000000 };

    uint32_t offsets[FIRST_CLICK + CLICKS + 1];
    char path[900];
    FILE *f;
    int i;
    snprintf(path, sizeof path, "%s/SOUND/PSELECT.SND", rt_cfg.cd_dir);
    if (!(f = fopen(path, "rb"))) return;
    if (fread(offsets, 1, sizeof offsets, f) == sizeof offsets)
        for (i = 0; i < CLICKS; i++) {
            const uint32_t *at = offsets + FIRST_CLICK + i, size = at[1] - at[0];
            uint8_t *wav = size < MOST ? malloc(size) : NULL;
            if (wav && !fseek(f, (long)at[0], SEEK_SET) && fread(wav, 1, size, f) == size)
                clicks[i] = decoded(wav, size);
            free(wav);
        }
    fclose(f);
}

void host_menu_sound(int which) {
    static Click clicks[CLICKS];
    static SDL_AudioDeviceID out;
    static int tried;
    int16_t *px;
    Uint32 i;
    if (!tried) {
        tried = 1;
        load_clicks(clicks);
        if (!audio_silent && clicks[0].px && (out = open_device())) SDL_PauseAudioDevice(out, 0);
    }
    if (!out || !clicks[which].px || !(px = malloc(clicks[which].bytes))) return;
    for (i = 0; i < clicks[which].bytes / 2; i++) px[i] = (int16_t)(clicks[which].px[i] * settings_percent() / 200);
    SDL_ClearQueuedAudio(out);
    SDL_QueueAudio(out, px, clicks[which].bytes);
    free(px);
}
