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

int sound_quiet;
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
#define MENU_LEN  110647 /* the 2.5 seconds of the menus */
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

/* ------------------------------------------------------------------ one frame's sound
 * The game's voices, and in place of some of them better versions. Those still advance unheard: the game must not
 * notice. */
static struct {
    int32_t acc[2 * SOUND_MAX_FRAMES];
    int n;
    Voice *music, *speech;
    Voice *menu;         /* the menus' 2.5 seconds, when a whole song stands for them */
    int crowd, drums;    /* they are to be heard */
    int music_is_better; /* and so on: something else is heard for the game's own */
    int speech_is_better;
    int film;
    int match; /* mixed as the PlayStation's */
    int gag;   /* what is said belongs to a prop that a costume does not have */
} mix;

#define SPEECH_IN_MATCH(v) ((v) * 69 / 100)

static int is_playing(const Voice *v) { return v && v->status == ST_PLAYING; }

static void add(const int16_t *s) {
    int i;
    for (i = 0; i < 2 * mix.n; i++) mix.acc[i] += s[i];
}

static void mix_music(void) {
    static int16_t better[2 * SOUND_MAX_FRAMES];
    const int playing = is_playing(mix.music), track = (int16_t)RD16(ADR_MUSIC_TRACK);
    if (!mix.music) return;
    if (!playing) {
        at.idle += (uint32_t)mix.n;
        if (at.idle > SOUND_RATE) at.track = -1;
    } else {
        at.idle = 0;
        if (track != at.track) {
            at.track = track;
            at.pos = 0;
        }
    }
    mix.music_is_better =
        at.track >= 0 && console_music(at.track, at.pos, mix.music->vol, better, playing && !sound_quiet ? mix.n : 0);
    if (!playing) return;
    if (mix.music_is_better) add(better);
    at.pos += (uint32_t)mix.n;
}

static void look_around(void) { /* what is playing says where in the game this is */
    int k;
    for (k = 0; k < NVOICE; k++) {
        if (endless(&voice[k], DRUMS_LEN)) mix.drums = 1;
        if (endless(&voice[k], CROWD_LEN)) mix.crowd = 1;
        if (!mix.menu && endless(&voice[k], MENU_LEN)) mix.menu = &voice[k];
    }
    if (mix.crowd) mix.menu = NULL; /* the player selection keeps its own short loop */
    if (!mix.crowd) at.crowd = 0;
    if (!mix.drums) at.drums = 0;
    mix.match = mix.drums && enhance_use[USE_MUSIC];
    mix.film = film_picture() >= 0;
    mix.gag =
        costumes_worn() && at.bank == 387 && (at.line == 118 || at.line == 119); /* Wile E.'s rockets and springs */
}

static void mix_menu_song(void) {
    static int16_t song[2 * SOUND_MAX_FRAMES];
    if (!mix.menu) return;
    if (!is_playing(mix.music) && menu_song_play(at.menu, mix.menu->vol, song, sound_quiet ? 0 : mix.n))
        add(song);
    else
        mix.menu = NULL;
    at.menu += (uint32_t)mix.n;
}

static void mix_speech(void) {
    static int16_t line[2 * SOUND_MAX_FRAMES];
    int i;
    if (!is_playing(mix.speech)) return;
    mix.speech_is_better = !mix.gag && at.bank &&
                           console_speech(at.bank, at.line, at.said, mix.speech->vol, line, sound_quiet ? 0 : mix.n);
    at.said += (uint32_t)mix.n;
    if (!mix.speech_is_better) return;
    if (mix.match)
        for (i = 0; i < 2 * mix.n; i++) line[i] = (int16_t)SPEECH_IN_MATCH(line[i]);
    add(line);
}

static void mix_film(void) {
    int len, rate;
    const int16_t *s;
    if (!mix.film) {
        at.film = 0;
        return;
    }
    s = film_sound(&len, &rate);
    if (s && !sound_quiet) add_sound(mix.acc, s, len, rate, at.film, mix.n, (float)RD16(ADR_VIDEO_VOLUME) / 127, 0);
    at.film += (uint32_t)mix.n;
}

typedef struct {
    int32_t left, right; /* of 127 */
} Loudness;

/* The PlayStation's number for one of the match's sounds, or -1. */
enum { NUMBER_CROWD = 6, NUMBER_DRUMS = 18 };

static int match_sound_number(const Voice *v) {
    if (!v->loops) return v->frames[0] == CROWD_LEN ? NUMBER_CROWD : v->frames[0] == DRUMS_LEN ? NUMBER_DRUMS : -1;
    if (v->rate != 11025) return -1;
    return v->frames[0] == 26830 ? 4 : v->frames[0] == 19323 ? 10 : -1;
}

static void mix_match_sound(const Voice *v, int is_hushed, Loudness *loud) {
    enum { SHOES_LEN = 10117 };

    const int number = match_sound_number(v);
    const int16_t *better;
    double from = (double)v->pos / 4294967296.0 * SOUND_RATE / v->rate;
    float gain = (float)v->vol / 127;
    int len;
    if (v->frames[0] == SHOES_LEN) loud->left = loud->right = loud->left * 53 / 100;
    if (number < 0 || is_hushed) return;
    if (number == NUMBER_CROWD) {
        from = at.crowd;
        gain = BED * (float)v->vol / 127;
    } else if (number == NUMBER_DRUMS) {
        from = at.drums;
        gain = BED * (float)v->vol / 50;
    }
    better = console_match_sound(number, &len);
    if (better)
        add_sound(mix.acc, better, len, CONSOLE_RATE, from, mix.n, gain,
                  number == NUMBER_CROWD || number == NUMBER_DRUMS);
    loud->left = loud->right = better ? 0 : (int)(gain * 127);
}

static Loudness loudness(const Voice *v, int is_hushed) {
    Loudness l = {v->vol * (v->pan > 64 ? 127 - v->pan : 64) / 64, v->vol * (v->pan < 64 ? v->pan : 64) / 64};
    if (mix.film || is_hushed || (mix.gag && v == mix.speech)) l.left = l.right = 0;
    if (mix.match && v == mix.speech) {
        l.left = SPEECH_IN_MATCH(l.left);
        l.right = SPEECH_IN_MATCH(l.right);
    }
    if (mix.match && !v->stream) mix_match_sound(v, is_hushed, &l);
    if (v == mix.menu || (mix.menu && endless(v, CROWD_LEN)) || (mix.music_is_better && v == mix.music) ||
        (mix.speech_is_better && v == mix.speech))
        l.left = l.right = 0;
    return l;
}

/* The end of what was playing: on to the next buffer, or round again. 0 = that was all. */
static int goes_on(Voice *v, uint32_t b) {
    v->pos -= (uint64_t)v->frames[b] << 32;
    if (v->stream) {
        v->full[b] = 0;
        v->play ^= 1;
        if (v->full[v->play]) return 1;
        v->pos = 0; /* ran dry: Miles reports DONE */
    } else if (v->loops != 1 && v->frames[b]) {
        if (v->loops > 1) v->loops--;
        return 1;
    }
    v->status = ST_DONE;
    return 0;
}

static int32_t between(const Voice *v, uint32_t a, uint32_t i, uint32_t next, int32_t t) {
    const int32_t from = sample(v, a, i);
    return from + ((sample(v, a, next) - from) * t >> 15);
}

static void mix_voice(Voice *v, Loudness loud) {
    const uint64_t step = ((uint64_t)v->rate << 32) / SOUND_RATE;
    int i = 0;
    while (i < mix.n) {
        const uint32_t b = v->stream ? v->play : 0, f = (uint32_t)(v->pos >> 32), a = v->addr[b];
        const uint32_t next = f + 1 < v->frames[b] ? f + 1 : f;
        const int32_t t = (int32_t)(v->pos >> 17 & 0x7fff);
        int32_t l, r;
        if (f >= v->frames[b]) {
            if (!goes_on(v, b)) return;
            continue;
        }
        if (v->stereo) {
            l = between(v, a, 2 * f, 2 * next, t);
            r = between(v, a, 2 * f + 1, 2 * next + 1, t);
        } else
            l = r = between(v, a, f, next, t);
        mix.acc[2 * i] += l * loud.left / 127;
        mix.acc[2 * i + 1] += r * loud.right / 127;
        v->pos += step;
        i++;
    }
}

void sound_mix(int16_t *out, int n) {
    int i, k;
    memset(&mix, 0, sizeof mix);
    mix.n = n > SOUND_MAX_FRAMES ? SOUND_MAX_FRAMES : n;
    mix.music = V(RD32(ADR_MUSIC_HANDLE));
    mix.speech = V(RD32(ADR_SPEECH_HANDLE));
    mix_music();
    look_around();
    mix_menu_song();
    mix_speech();
    for (k = 0; k < NVOICE; k++)
        if (voice[k].used && is_playing(&voice[k])) mix_voice(&voice[k], loudness(&voice[k], hushed[k]));
    mix_film();
    if (mix.crowd) at.crowd += (uint32_t)mix.n;
    if (mix.drums) at.drums += (uint32_t)mix.n;
    for (i = 0; i < 2 * mix.n; i++) {
        const int32_t v =
            mix.match ? mix.acc[i] * 185 / 256 : mix.acc[i]; /* its effects are at 0.72: room for several */
        out[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
}

/* state of the emulated sound card, for run checksums (what is heard may differ, this may not) */
uint32_t sound_hash(uint32_t h) {
    const uint8_t *p = (const uint8_t *)voice;
    size_t i;
    for (i = 0; i < sizeof voice; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}

static uint64_t done;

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
