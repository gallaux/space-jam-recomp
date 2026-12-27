/* The Miles Sound System calls the game and its video player use, on a small software mixer.
 *
 * Samples are read straight from the game's memory, as the sound card did, and voices advance with virtual
 * time: sound_mix() is called once per frame by the host with the number of samples that frame lasts. The
 * game asks "is this sound finished?", so the answer must not depend on the real sound card. cdecl: arguments
 * on the stack. */
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "snap.h"
#include "sound.h"
#include "console_sound.h"
#include "enhance.h"
#include "costumes.h"
#include "film.h"
#include "recomp_sj.h"

#define ARG(n) RD32(SB(S_SS) + R(4) + 4 + 4 * (n))
#define RETV(v)               \
    do {                      \
        R(0) = (uint32_t)(v); \
        RET(0);               \
    } while (0)
#define ADR_MUSIC_HANDLE  G(0x138df0u)
#define ADR_SPEECH_HANDLE G(0x138df4u)
#define ADR_MUSIC_TRACK   G(0xb5100u) /* word: track being played */
#define ADR_VIDEO_VOLUME  G(0x13bb44u)
#define NVOICE            24
#define H_BASE            0x03a00000u /* handles are never dereferenced by the game */
#define H_DRIVER          0x03a10000u

enum { ST_FREE = 1, ST_DONE = 2, ST_PLAYING = 4, ST_STOPPED = 8 };

typedef struct {
    uint8_t used, status, stereo, bits16, sign, stream;
    uint8_t play, next, full[2]; /* streaming: buffer being played, next to load */
    uint32_t addr[2], frames[2]; /* sample data in game memory */
    uint32_t rate;
    int32_t loops, vol, pan; /* loops: passes left, 0 = forever */
    uint64_t pos;            /* 32.32 frames */
} Voice;

static Voice voice[NVOICE];
static uint8_t hushed[NVOICE]; /* apart: a player's own choice, the voices are the same for everybody online */

/* where the music and the spoken line are, for their better versions (enhance.c) */
static struct {
    int track;
    uint32_t pos, idle;
    int bank, line;
    uint32_t said, menu, crowd, drums, film;
} at = {-1};

void sound_speech(int bank, int line) {
    at.bank = bank;
    at.line = line;
    at.said = 0;
}

static Voice *V(uint32_t h) {
    uint32_t i = (h - H_BASE) / 16;
    return h >= H_BASE && i < NVOICE && voice[i].used ? &voice[i] : NULL;
}

void sound_music_volume(int before, int now) {
    Voice *m = V(RD32(ADR_MUSIC_HANDLE));
    int i;
    for (i = 0; i < NVOICE; i++)
        if (voice[i].used && (&voice[i] == m || (!voice[i].stream && !voice[i].loops && voice[i].vol == before)))
            voice[i].vol = now;
} /* the menus' music is an endless sound */

static void init_voice(Voice *v) {
    memset(v, 0, sizeof *v);
    v->used = 1;
    v->status = ST_DONE;
    v->rate = 11025;
    v->vol = 127;
    v->pan = 64;
    v->loops = 1;
}

static uint32_t frame_bytes(const Voice *v) { return (v->stereo ? 2u : 1u) * (v->bits16 ? 2u : 1u); }

static int32_t sample(const Voice *v, uint32_t a, uint32_t i) {
    if (v->bits16) return (int16_t)(RD16(a + 2 * i) ^ (v->sign ? 0 : 0x8000));
    return v->sign ? (int8_t)RD8(a + i) * 256 : ((int32_t)RD8(a + i) - 128) * 256;
}

/* A match is mixed as the PlayStation's: there the crowd and the drums are 15.6 dB below the effects and the
 * commentary 3.2 (its volumes less 20, squared, and the CD's half). On DOS all are as loud as the effects,
 * only the drums are 8 below. Its crowd is 10.2 seconds long too, not 2.5. The volumes chosen in the menu
 * still count. */
#define CROWD_LEN 54962
#define DRUMS_LEN 50304
#define BED       0.166f

static int endless(const Voice *v, uint32_t len) {
    return v->used && v->status == ST_PLAYING && !v->stream && !v->loops && v->frames[0] == len;
}

/* n frames of a PlayStation sound from the position `from` (in 1/44100 s) on */
static void add_sound(int32_t *acc, const int16_t *s, int len, int rate, double from, int n, float gain,
                      int endless_) {
    int i, l;
    for (i = 0; i < n; i++) {
        double at_ = (from + i) * rate / SOUND_RATE;
        int q = (int)at_;
        float t = (float)(at_ - q), a, b, c, d;
        if (!endless_ && q >= len - 2) return;
        a = s[(q + len - 1) % len];
        b = s[q % len];
        c = s[(q + 1) % len];
        d = s[(q + 2) % len];
        l = (int)((b + 0.5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)))) * gain);
        acc[2 * i] += l;
        acc[2 * i + 1] += l;
    }
}

void sound_mix(int16_t *out, int n) {
    static int32_t acc[2 * SOUND_MAX_FRAMES];
    static int16_t better[2 * SOUND_MAX_FRAMES];
    Voice *music = V(RD32(ADR_MUSIC_HANDLE));
    Voice *speech = V(RD32(ADR_SPEECH_HANDLE));
    const int film = film_picture() >= 0;
    int replaced, said, gag, match, crowd = 0, drums = 0;
    Voice *menu = NULL;
    int i, k;
    static int16_t line[2 * SOUND_MAX_FRAMES];
    if (n > SOUND_MAX_FRAMES) n = SOUND_MAX_FRAMES;
    memset(acc, 0, sizeof acc);
    replaced = 0;
    if (music) {
        int track = (int16_t)RD16(ADR_MUSIC_TRACK), playing = music->status == ST_PLAYING;
        if (!playing) {
            at.idle += (uint32_t)n;
            if (at.idle > SOUND_RATE) at.track = -1;
        } else {
            at.idle = 0;
            if (track != at.track) {
                at.track = track;
                at.pos = 0;
            }
        }
        replaced =
            at.track >= 0 && console_music(at.track, at.pos, music->vol, better, playing && !sound_quiet ? n : 0);
        if (playing) at.pos += (uint32_t)n;
    }
    if (replaced && music->status == ST_PLAYING)
        for (i = 0; i < 2 * n; i++) acc[i] = better[i];
    for (k = 0; k < NVOICE && !menu; k++)
        if (voice[k].used && voice[k].status == ST_PLAYING && !voice[k].stream && !voice[k].loops &&
            voice[k].frames[0] == 110647)
            menu = &voice[k]; /* the 2.5 seconds of the menus */
    for (k = 0; k < NVOICE; k++) {
        if (endless(&voice[k], DRUMS_LEN)) drums = 1;
        if (endless(&voice[k], CROWD_LEN)) crowd = 1;
    }
    if (menu && crowd) menu = NULL; /* the player selection keeps its own short loop */
    if (menu) {
        if (!(music && music->status == ST_PLAYING) &&
            menu_song_play(at.menu, menu->vol, better, sound_quiet ? 0 : n))
            for (i = 0; i < 2 * n; i++) acc[i] += better[i];
        else
            menu = NULL;
        at.menu += (uint32_t)n;
    }
    match = drums && enhance_use[USE_MUSIC];
    if (!crowd) at.crowd = 0;
    if (!drums) at.drums = 0;
    gag = costumes_worn() && at.bank == 387 &&
          (at.line == 118 || at.line == 119); /* said of Wile E.'s rockets and springs only */
    said = !gag && speech && speech->status == ST_PLAYING && at.bank &&
           console_speech(at.bank, at.line, at.said, speech->vol, line, sound_quiet ? 0 : n);
    if (speech && speech->status == ST_PLAYING) at.said += (uint32_t)n;
    if (said)
        for (i = 0; i < 2 * n; i++) acc[i] += match ? line[i] * 69 / 100 : line[i];
    for (k = 0; k < NVOICE; k++) {
        Voice *v = &voice[k];
        uint64_t step = ((uint64_t)v->rate << 32) / SOUND_RATE;
        int32_t gl = v->vol * (v->pan > 64 ? 127 - v->pan : 64) / 64, gr = v->vol * (v->pan < 64 ? v->pan : 64) / 64;
        if (!v->used || v->status != ST_PLAYING) continue;
        if (film || hushed[k] || (gag && v == speech)) gl = gr = 0;
        if (match && v == speech) {
            gl = gl * 69 / 100;
            gr = gr * 69 / 100;
        }
        if (match && !v->stream) {
            const int16_t *ps;
            int len, number = v->frames[0] == CROWD_LEN && !v->loops      ? 6
                              : v->frames[0] == DRUMS_LEN && !v->loops    ? 18
                              : v->frames[0] == 26830 && v->rate == 11025 ? 4
                              : v->frames[0] == 19323 && v->rate == 11025 ? 10
                                                                          : -1;
            float gain = number == 6    ? BED * (float)v->vol / 127
                         : number == 18 ? BED * (float)v->vol / 50
                                        : (float)v->vol / 127;
            if (v->frames[0] == 10117) gl = gr = gl * 53 / 100; /* the shoes */
            if (number >= 0 && !hushed[k]) {
                if ((ps = console_match_sound(number, &len))) {
                    add_sound(acc, ps, len, CONSOLE_RATE,
                              number == 6    ? at.crowd
                              : number == 18 ? at.drums
                                             : (double)v->pos / 4294967296.0 * SOUND_RATE / v->rate,
                              n, gain, number == 6 || number == 18);
                    gl = gr = 0;
                } else
                    gl = gr = (int)(gain * 127);
            }
        }
        if (menu && !v->stream && !v->loops && v->frames[0] == CROWD_LEN)
            gl = gr = 0; /* the crowd there is another 2.5 seconds over and over */
        for (i = 0; i < n; i++) {
            uint32_t b = v->stream ? v->play : 0, f = (uint32_t)(v->pos >> 32), f2, a;
            int32_t t = (int32_t)(v->pos >> 17 & 0x7fff), l, r;
            if (f >= v->frames[b]) {
                v->pos -= (uint64_t)v->frames[b] << 32;
                if (v->stream) {
                    v->full[b] = 0;
                    v->play ^= 1;
                    if (!v->full[v->play]) {
                        v->status = ST_DONE;
                        v->pos = 0;
                        break;
                    } /* ran dry: Miles reports DONE */
                } else if (v->loops == 1 || !v->frames[b]) {
                    v->status = ST_DONE;
                    break;
                } else if (v->loops > 1)
                    v->loops--;
                i--;
                continue;
            }
            f2 = f + 1 < v->frames[b] ? f + 1 : f;
            a = v->addr[b];
            if (v->stereo) {
                l = sample(v, a, 2 * f);
                l += (sample(v, a, 2 * f2) - l) * t >> 15;
                r = sample(v, a, 2 * f + 1);
                r += (sample(v, a, 2 * f2 + 1) - r) * t >> 15;
            } else {
                l = sample(v, a, f);
                l += (sample(v, a, f2) - l) * t >> 15;
                r = l;
            }
            if (v != menu && !(replaced && v == music) && !(said && v == speech)) {
                acc[2 * i] += l * gl / 127;
                acc[2 * i + 1] += r * gr / 127;
            } /* the voice still advances: the game must not notice */
            v->pos += step;
        }
    }
    if (match)
        for (i = 0; i < 2 * n; i++)
            acc[i] = acc[i] * 185 / 256; /* its effects are at 0.72: room for several at once */
    if (!film)
        at.film = 0;
    else {
        int len, rate;
        const int16_t *s = film_sound(&len, &rate);
        const float volume = (float)RD16(ADR_VIDEO_VOLUME) / 127;
        if (s && !sound_quiet) add_sound(acc, s, len, rate, at.film, n, volume, 0);
        at.film += (uint32_t)n;
    }
    if (crowd) at.crowd += (uint32_t)n;
    if (drums) at.drums += (uint32_t)n;
    for (i = 0; i < 2 * n; i++) out[i] = (int16_t)(acc[i] > 32767 ? 32767 : acc[i] < -32768 ? -32768 : acc[i]);
}

/* state of the emulated sound card, for run checksums (what is heard may differ, this may not) */
uint32_t sound_hash(uint32_t h) {
    const uint8_t *p = (const uint8_t *)voice;
    size_t i;
    for (i = 0; i < sizeof voice; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}

static uint64_t done;
int sound_quiet;

void sound_init(void) {
    snap_region(voice, sizeof voice);
    snap_region(hushed, sizeof hushed);
    snap_region(&at, sizeof at);
    snap_region(&done, sizeof done);
}

/* number of samples to mix for the virtual time elapsed since the last call */
int sound_due(void) {
    uint64_t want = clock_now() * SOUND_RATE / 1000000u;
    int n = (int)(want - done);
    if (n > SOUND_MAX_FRAMES) n = SOUND_MAX_FRAMES;
    done = want;
    return n;
}

/* ------------------------------------------------------------------ driver */
void F_0005a4b0(void) {
    WR32(ARG(0), H_DRIVER);
    RETV(0);
} /* AIL_install_DIG_INI(HDIGDRIVER *) : 0 = ok */

void F_00058bc0(void) { RETV(ARG(2) & 1 ? 4096 : 2048); } /* AIL_minimum_sample_buffer_size(drv, rate, format) */

/* ------------------------------------------------------------------ voices */
void F_0005a1f0(void) { /* AIL_allocate_sample_handle(drv) */
    int i;
    for (i = 0; i < NVOICE && voice[i].used; i++) {
    }
    if (i < NVOICE) init_voice(&voice[i]);
    RETV(i < NVOICE ? H_BASE + 16u * (unsigned)i : 0);
}

void F_0005a020(void) {
    Voice *v = V(ARG(0));
    if (v) memset(v, 0, sizeof *v);
    RETV(0);
} /* release_sample_handle */

void F_00059f70(void) {
    Voice *v = V(ARG(0));
    if (v) init_voice(v);
    RETV(0);
} /* init_sample */

void F_00059cb0(void) { /* set_sample_type(h, format, flags) */
    Voice *v = V(ARG(0));
    if (v) {
        v->bits16 = ARG(1) & 1;
        v->stereo = ARG(1) >> 1 & 1;
        v->sign = ARG(2) & 1;
    }
    RETV(0);
}

void F_00059e50(void) { /* set_sample_file(h, wav, block) : 1 = ok */
    Voice *v = V(ARG(0));
    uint32_t w = ARG(1), end, p, ok = 0;
    if (v && RD32(w) == 0x46464952u && RD32(w + 8) == 0x45564157u) {
        end = w + 8 + RD32(w + 4);
        for (p = w + 12; p + 8 <= end && !ok; p += 8 + RD32(p + 4) + (RD32(p + 4) & 1)) {
            if (RD32(p) == 0x20746d66u) { /* "fmt " */
                v->stereo = RD16(p + 10) == 2;
                v->rate = RD32(p + 12);
                v->bits16 = RD16(p + 22) == 16;
                v->sign = v->bits16;
            } else if (RD32(p) == 0x61746164u) { /* "data" */
                uint32_t len = RD32(p + 4);
                if (len > end - p - 8) len = end - p - 8;
                v->addr[0] = p + 8;
                v->frames[0] = len / frame_bytes(v);
                v->pos = 0;
                v->stream = 0;
                ok = 1;
            }
        }
    }
    if (!ok && rt_cfg.verbose) fprintf(stderr, "[sound] not a WAV at %08x\n", w);
    RETV(ok);
}

void F_00059930(void) {
    Voice *v = V(ARG(0));
    if (v && ARG(1)) v->rate = ARG(1);
    RETV(0);
} /* set_sample_playback_rate */

void F_00059870(void) {
    Voice *v = V(ARG(0));
    int32_t x = (int32_t)ARG(1);
    if (v) v->vol = x < 0 ? 0 : x > 127 ? 127 : x;
    RETV(0);
}

void F_000597b0(void) {
    Voice *v = V(ARG(0));
    int32_t x = (int32_t)ARG(1);
    if (v) v->pan = x < 0 ? 0 : x > 127 ? 127 : x;
    RETV(0);
}

void F_000596f0(void) {
    Voice *v = V(ARG(0));
    if (v) v->loops = (int32_t)ARG(1);
    RETV(0);
} /* set_sample_loop_count */

void F_00059c00(void) { /* start_sample */
    Voice *v = V(ARG(0));
    if (v) {
        v->pos = 0;
        hushed[v - voice] = (uint8_t)sound_hushed;
        v->status = v->frames[0] ? ST_PLAYING : ST_DONE;
        sound_started++;
    }
    RETV(0);
}

void F_00059b50(void) {
    Voice *v = V(ARG(0));
    if (v && v->status == ST_PLAYING) v->status = ST_STOPPED;
    RETV(0);
} /* stop_sample */

void F_000599f0(void) {
    Voice *v = V(ARG(0));
    if (v) v->status = ST_DONE;
    RETV(0);
} /* end_sample */

void F_00059520(void) {
    Voice *v = V(ARG(0));
    RETV(v ? v->status : ST_FREE);
} /* sample_status */

void F_000581c0(void) { RETV(0); } /* set_sample_user_data */

/* ------------------------------------------------------------------ streaming: music, speech, videos */
void F_00058ac0(void) { /* sample_buffer_ready : 0, 1 or -1 */
    Voice *v = V(ARG(0));
    RETV(!v || v->full[v->next] ? -1 : v->next);
}

void F_00058890(void) {
    Voice *v = V(ARG(0));
    RETV(!v || v->status != ST_PLAYING);
} /* sample_buffer_info: non-zero = ran out of data */

void F_000589d0(void) { /* load_sample_buffer(h, index, data, bytes) */
    Voice *v = V(ARG(0));
    uint32_t b = ARG(1) & 1, len = ARG(3);
    if (v) {
        v->stream = 1;
        v->addr[b] = ARG(2);
        v->frames[b] = len / frame_bytes(v);
        v->full[b] = v->frames[b] != 0; /* an empty buffer ends the stream */
        v->next = (uint8_t)(b ^ 1);
        if (v->full[b] && v->status != ST_PLAYING) {
            v->play = (uint8_t)b;
            v->pos = 0;
            v->status = ST_PLAYING;
            sound_started++;
        }
    }
    RETV(0);
}

unsigned sound_started;
int sound_hushed;
