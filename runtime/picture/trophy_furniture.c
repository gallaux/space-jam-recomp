/* The furniture of Daffy's trophy room. trophy.grf is a row of 20 videos; 0x2a1f0 goes to a picture of one, 0x7482c
 * draws it, larger or smaller, mirrored if bit 0 of its flags is set; 0x6ad40 puts the finished picture on the
 * screen. All are remembered, also those that stay the DOS version's: they can be in front of the others. */
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "recomp_sj.h"
#include "sprites.h"

#define VIDEOS 20
#define MOST   64
#define WHOLE  256 /* a scale */

typedef struct {
    int x, y, w, h, mirrored, scale, set, frame;
    uint8_t *px;
    int room;
} Piece;

static struct Pieces {
    Piece all[MOST];
    int n;
} pieces[2];

static int now, set = -1, frame;

void furniture_chosen(void) { set = chosen_video(G(0x1571ccu), VIDEOS, &frame); }

static void note(uint32_t px, int x, int y, int w, int h, int flags, int scale) {
    enum { MIRRORED = 1, SHADOW = 2 };
    struct Pieces *list = &pieces[now];
    Piece *p = &list->all[list->n];
    if (!sprites_there || set < 0 || list->n == MOST || flags & SHADOW || w <= 0 || h <= 0 || w > 320 || h > 200 ||
        px <= 0x1000 || px >= MEM_SIZE - 64000)
        return;
    if (p->room < w * h) {
        free(p->px);
        p->px = malloc((size_t)(w * h));
        p->room = p->px ? w * h : 0;
        if (!p->px) return;
    }
    p->x = x;
    p->y = y;
    p->w = w;
    p->h = h;
    p->mirrored = flags & MIRRORED;
    p->scale = scale;
    p->set = set;
    p->frame = frame;
    memcpy(p->px, M + px, (size_t)(w * h));
    list->n++;
}

void F_0007482c(void) {
    const uint32_t more = R(4) + 4;
    note(R(2), (int16_t)R(3), (int16_t)R(1), (int16_t)RD16(more), (int16_t)RD16(more + 4), (int)RD16(more + 8),
         (int16_t)RD16(more + 12));
    F_0007482c_orig();
}

void F_0006ad40(void) {
    now ^= 1;
    pieces[now].n = 0;
    F_0006ad40_orig();
}

/* What each pixel of the screen is, after all that was drawn. */
typedef struct {
    uint8_t piece, dos; /* piece: 1 on; 0 = none */
    uint16_t at;        /* in the piece's own picture */
} Pixel;

static Pixel pixels[64000];

static void lay(const Piece *p, int number) {
    int i, j;
    if (p->scale < 20 || p->scale > 4 * WHOLE) return;
    for (j = 0; j < p->h * p->scale / WHOLE; j++)
        for (i = 0; i < p->w * p->scale / WHOLE; i++) {
            const int X = p->mirrored ? p->x - i : p->x + i, Y = p->y + j;
            const int at = j * WHOLE / p->scale * p->w + i * WHOLE / p->scale;
            if (ON_SCREEN(X, Y) && p->px[at]) pixels[Y * 320 + X] = (Pixel){(uint8_t)number, p->px[at], (uint16_t)at};
        }
}

/* The console's colour of this pixel of the screen, if it has one and nothing else is in front. */
static int console_colour(const Canvas *c, const struct Pieces *list, const Sprite *twins, int at, uint32_t *rgb) {
    const Pixel *p = &pixels[at];
    const Sprite *s = &twins[p->piece];
    int w, x, y, own;
    if (!p->piece || !s->px || c->screen[at] != p->dos) return 0;
    w = list->all[p->piece - 1].w;
    x = p->at % w - s->dx;
    y = p->at / w - s->dy;
    if (x < 0 || y < 0 || x >= s->w || y >= s->h || !(own = s->px[y * s->w + x])) return 0;
    *rgb = canvas_colour(s->palette, own);
    return 1;
}

void furniture_paint(const Canvas *c) {
    const struct Pieces *list = &pieces[now ^ 1];
    Sprite twins[MOST + 1];
    Brightness bright[MOST + 1] = {{0}};
    int light[MOST + 1], i, at;
    uint32_t rgb;
    if (!sprites_there || !list->n) return;
    memset(pixels, 0, sizeof pixels);
    for (i = 1; i <= list->n; i++) {
        const Piece *p = &list->all[i - 1];
        twins[i] = sprites_twin(FILE_TROPHY, p->set, p->frame);
        lay(p, i);
    }
    for (at = 0; at < 64000; at++)
        if (console_colour(c, list, twins, at, &rgb))
            brightness_add(&bright[pixels[at].piece], c->palette[c->screen[at]], rgb);
    for (i = 1; i <= list->n; i++) light[i] = brightness_light(&bright[i], 180);
    for (at = 0; at < 64000; at++)
        if (console_colour(c, list, twins, at, &rgb)) canvas_put(c, at, canvas_dim(rgb, light[pixels[at].piece]));
}
