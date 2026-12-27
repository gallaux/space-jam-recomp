/* The DOS video keeps running underneath, slowed down to the film's length: so the game's own code still waits for a
 * button to skip it. That changes when the match begins, so never online, where another player may not have the disc.
 */
#include <stdio.h>
#include <string.h>
#include "rt.h"
#include "consoles.h"
#include "enhance.h"
#include "net.h"
#include "snap.h"
#include "str.h"
#include "film.h"

#define TOURNAMENT 0 /* the game's number for it */
#define PER_SECOND 15

int film_wanted;

static const char *path(void) {
    static char name[700];
    snprintf(name, sizeof name, "%s/data/MATT/MOVIES/LAVA.STR", psx_dir);
    return name;
}

static int length(void) { /* in pictures; 0 = not there */
    static int pictures = -1;
    if (pictures < 0) {
        Str *s = psx_dir[0] ? str_open(path()) : NULL;
        pictures = s ? str_frames(s) : 0;
        str_close(s);
    }
    return pictures;
}

static struct {
    int on;
    uint64_t since; /* on the game's clock; 0 = its first picture is not there yet */
} film;

void film_init(void) { snap_region(&film, sizeof film); }

void film_starts(int movie) {
    memset(&film, 0, sizeof film);
    film.on = film_wanted && movie == TOURNAMENT && enhance_use[USE_PICTURES] && !net_on() && length() > 0;
}

void film_ends(void) { film.on = 0; }

int film_holds(uint32_t picture, uint32_t of) {
    if (!film.on || !of) return 0;
    if (!film.since) film.since = clock_now();
    return (clock_now() - film.since) * PER_SECOND * of < (uint64_t)(picture + 1) * (uint64_t)length() * 1000000;
}

int film_picture(void) {
    int now;
    if (!film.on || !film.since) return -1;
    now = (int)((clock_now() - film.since) * PER_SECOND / 1000000);
    return now < length() ? now : length() - 1;
}

const int16_t *film_sound(int *samples, int *rate) {
    static int16_t *sound;
    static int tried, sound_rate;
    static uint32_t n;
    int channels;
    if (!tried) {
        tried = 1;
        sound = xa_decode(path(), -1, &sound_rate, &channels, &n);
        if (channels != 1) n = 0;
    }
    *samples = (int)n;
    *rate = sound_rate;
    return n ? sound : NULL;
}
