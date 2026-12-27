/* The PlayStation has the Acclaim logo and the introduction picture for picture as on DOS, in full colour. The DOS
 * video keeps running underneath, with its better sound, and says which picture to show. */
#include <stdio.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "consoles.h"
#include "enhance.h"
#include "input.h"
#include "str.h"
#include "film.h"

typedef struct {
    const char *file;
    int offset;      /* its picture for the DOS version's first */
    int first, last; /* the pictures to use of it; 0 = to the end */
} Video;

/* By the game's number. The first one is not picture for picture the same: film.c. "That's all Folks!" opens the
 * PlayStation's own credits: its last picture is held. */
static const Video videos[] = {{"LAVA", 0, 0, 0}, {"ALOGO", 0, 0, 0}, {"MOVI", -1, 0, 0}, {"CREDITSN", 0, 2, 86}};

static Str *open_video(const Video *v) {
    char path[700];
    Str *str;
    int w, h;
    snprintf(path, sizeof path, "%s/data/MATT/MOVIES/%s.STR", psx_dir, v->file);
    if (!(str = str_open(path))) return NULL;
    str_size(str, &w, &h);
    if (w == SCREEN_W && h == CONSOLE_H) return str;
    str_close(str);
    return NULL;
}

static int all_black(const uint8_t *screen) { /* before, after and between videos */
    uint32_t any = 0;
    int i;
    for (i = 0; i < SCREEN_PIXELS; i += 37) any |= palette_now[screen[i]] & 0xffffff;
    return !any;
}

int video_picture(uint32_t *out, const uint8_t *screen) {
    static Str *str;
    static int open = -1;
    const int number = movie_playing;
    const uint32_t *px;
    int picture = movie_frame(), y;
    if (number != open) {
        str_close(str);
        str = NULL;
        open = number;
        if (psx_dir[0] && number >= 0 && number < (int)(sizeof videos / sizeof *videos))
            str = open_video(&videos[number]);
    }
    if (!str || picture < 1 || all_black(screen)) return 0;
    if (!number && (picture = film_picture()) < 0) return 0;
    picture += videos[number].offset;
    if (picture < videos[number].first) picture = videos[number].first;
    if (videos[number].last && picture > videos[number].last) picture = videos[number].last;
    px = str_picture(str, picture);
    enhance_what = "video";
    for (y = 0; y < ENH_H; y++, out += SCREEN_W)
        memcpy(out, px + y / ENH_PER_CONSOLE_LINE * SCREEN_W, SCREEN_W * sizeof *out);
    return 1;
}
