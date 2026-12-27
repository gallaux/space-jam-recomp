/* What is in the locker room. locker.grf is a row of 36 videos, drawn by 0x6afa4 as in the trophy room; with bit 1 of
 * the flags, flat on the floor, as a shadow. Each picture begins at 0x73e0f, with the bare room in the game's buffer.
 * What each pixel of it is, is kept here. */
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "recomp_sj.h"
#include "sprites.h"

#define VIDEOS 36
#define WHOLE  256 /* a scale */

enum { AS_IT_IS, BARE_ROOM, CONSOLE };

typedef struct {
    uint8_t dos[64000], kind[64000], in_shadow[64000];
    uint32_t rgb[64000]; /* of CONSOLE */
    int left, up;        /* what part of the room */
    int any;
} Picture;

static Picture pictures[2];
static int now, set = -1, frame;

void locker_begins(void) {
    Picture *p = &pictures[now ^= 1];
    memset(p->kind, AS_IT_IS, sizeof p->kind);
    memset(p->in_shadow, 0, sizeof p->in_shadow);
    p->any = 0;
    p->left = (int16_t)RD16(G(0x156714u));
    p->up = (int16_t)RD16(G(0x156716u));
}

void locker_chosen(void) { set = chosen_video(G(0x15671cu), VIDEOS, &frame); }

typedef struct {
    int x, y, mirrored, scale;
} Place;

/* Where on the screen the pixel i, j goes of a picture whose corner is dx, dy from the place, both already scaled.
 * -1 = outside. */
static int place_of(const Place *p, int dx, int dy, int i, int j) {
    const int across = dx * p->scale / WHOLE, x = p->mirrored ? p->x - across - i : p->x + across + i;
    const int y = p->y + dy * p->scale / WHOLE + j;
    return ON_SCREEN(x, y) ? y * 320 + x : -1;
}

static void note_shadow(Picture *p, const uint8_t *before, const uint8_t *after) {
    int at;
    for (at = 0; at < 64000; at++)
        if (after[at] != before[at]) {
            p->dos[at] = after[at];
            p->in_shadow[at] = 1;
        }
}

/* The DOS picture's pixels: the bare room is behind them, where the console's picture will not be. */
static void clear_dos_picture(Picture *p, const Place *place, const uint8_t *px, int w, int h, int has_twin) {
    int i, j, at;
    for (j = 0; j < h * place->scale / WHOLE; j++)
        for (i = 0; i < w * place->scale / WHOLE; i++) {
            if (!px[j * WHOLE / place->scale * w + i * WHOLE / place->scale]) continue;
            if ((at = place_of(place, 0, 0, i, j)) < 0) continue;
            p->kind[at] = has_twin ? BARE_ROOM : AS_IT_IS;
            p->in_shadow[at] = 0;
            p->any |= has_twin;
        }
}

static void put_console_picture(Picture *p, const Place *place, const Sprite *s) {
    int i, j, at;
    for (j = 0; j < s->h * place->scale / WHOLE; j++)
        for (i = 0; i < s->w * place->scale / WHOLE; i++) {
            const int c = s->px[j * WHOLE / place->scale * s->w + i * WHOLE / place->scale];
            if (!c || (at = place_of(place, s->dx, s->dy, i, j)) < 0) continue;
            p->kind[at] = CONSOLE;
            p->in_shadow[at] = 0;
            p->rgb[at] = canvas_colour(s->palette, c);
        }
}

void F_0006afa4(void) {
    enum { MIRRORED = 1, SHADOW = 2 };

    static uint8_t before[64000];
    Picture *p = &pictures[now];
    const uint32_t more = R(4) + 4, px = R(2);
    const uint8_t *buffer = M + (R(0) & MEM_MASK);
    const int w = (int16_t)RD16(more), h = (int16_t)RD16(more + 4), flags = (int)RD16(more + 8);
    const Place place = {(int16_t)R(3), (int16_t)R(1), flags & MIRRORED, (int16_t)RD16(more + 12)};
    const int known = sprites_there && set >= 0 && w > 0 && h > 0 && w <= 320 && h <= 200 && place.scale >= 16 &&
                      place.scale <= 4 * WHOLE && px >= 0x1000 && px <= MEM_SIZE - 64000;
    Sprite s;
    int line;
    if (known && flags & SHADOW) memcpy(before, buffer, sizeof before);
    F_0006afa4_orig();
    if (!known) return;
    if (flags & SHADOW) {
        note_shadow(p, before, buffer);
        return;
    }
    s = sprites_twin(FILE_LOCKER, set, frame);
    clear_dos_picture(p, &place, M + px, w, h, s.px != NULL);
    if (s.px) put_console_picture(p, &place, &s);
    for (line = place.y < 12 ? 0 : place.y - 12; line < 200 && line < place.y + h * place.scale / WHOLE + 24; line++)
        memcpy(p->dos + line * 320, buffer + line * 320, 320);
}

/* ------------------------------------------------------------------ */
static int fits(const Picture *p, const uint8_t *screen) { /* of 1000 */
    int at, n = 0, same = 0;
    if (!p->any) return 0;
    for (at = 0; at < 64000; at += 3)
        if (p->kind[at] != AS_IT_IS) {
            n++;
            same += screen[at] == p->dos[at];
        }
    return n ? same * 1000 / n : 0;
}

int locker_seen(const uint8_t *screen) {
    return sprites_there && (fits(&pictures[0], screen) > 600 || fits(&pictures[1], screen) > 600);
}

void locker_paint(const Canvas *c, uint32_t (*room)(int x, int y)) {
    const Picture *last = &pictures[now], *before = &pictures[now ^ 1];
    const Picture *p = fits(last, c->screen) >= fits(before, c->screen) ? last : before;
    Brightness bright = {0, 0};
    int at, light;
    for (at = 0; at < 64000; at++)
        if (p->kind[at] == CONSOLE && !p->in_shadow[at] && c->screen[at] == p->dos[at])
            brightness_add(&bright, c->palette[p->dos[at]], p->rgb[at]);
    light = brightness_light(&bright, 160);
    for (at = 0; at < 64000; at++) {
        uint32_t rgb;
        if (p->kind[at] == AS_IT_IS || c->screen[at] != p->dos[at]) continue;
        rgb = p->kind[at] == CONSOLE ? p->rgb[at] : room(p->left + at % 320, p->up + at / 320);
        if (p->kind[at] == BARE_ROOM && !rgb) continue;
        canvas_put(c, at, canvas_dim(rgb, p->in_shadow[at] ? light / 2 : light));
    }
}
