/* Space Race. The rocket is set 4 of race.grf as the game numbers them there, the car set 1, each in 128 directions.
 * The PlayStation has seven more ships in the same directions. The last ones drawn are kept, with what was behind
 * them. */
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "consoles.h"
#include "sprites.h"

#define SHIPS     2  /* the rocket, the car */
#define PSX_SHIPS 7  /* groups h3 to h9 */
#define KEPT      3  /* the game draws ahead of the screen */
#define MOST_SIZE 96 /* of a DOS picture */
#define MARGIN    32 /* a PlayStation one can be larger: so much around it is kept */
#define AREA      160

int race_ship[SHIPS];
static int racing, chosen[SHIPS];

typedef struct {
    int x, y, w, h, direction, ship;
    uint8_t px[MOST_SIZE * MOST_SIZE], behind[AREA * AREA]; /* behind: from MARGIN further left and up */
} Ship;

static Ship ships[SHIPS][KEPT];
static int last[SHIPS];

static void race_begins(void) {
    const uint32_t chance = (uint32_t)(clock_now() / 7919);
    int i;
    racing = 1;
    memset(ships, 0, sizeof ships);
    for (i = 0; i < SHIPS; i++)
        chosen[i] = race_ship[i] == ANY_SHIP ? 1 + (int)((chance >> i * 5) % PSX_SHIPS) : race_ship[i];
    if (race_ship[0] == ANY_SHIP && race_ship[1] == ANY_SHIP && chosen[0] == chosen[1])
        chosen[1] = chosen[1] % PSX_SHIPS + 1;
}

void race_file(const char *name) {
    if (same_ending(name, "race.grf"))
        race_begins();
    else if (same_ending(name, ".csf"))
        racing = 0;
}

void ship_drawn(uint32_t e, int x, int y) {
    enum { CAR = 1, ROCKET = 4 };

    const int set = racing && sprites_there ? (int)RD32(e - 8) : 0;
    const int which = set == ROCKET ? 0 : set == CAR ? 1 : -1;
    uint32_t px, line, screen;
    Ship *s;
    int i, j;
    if (which < 0 || !chosen[which]) return;
    last[which] = (last[which] + 1) % KEPT;
    s = &ships[which][last[which]];
    s->x = x;
    s->y = y;
    s->w = (int)RD16(e);
    s->h = (int)RD16(e + 2);
    s->ship = chosen[which];
    s->direction = (int)RD32(e - 12) - 1;
    if (s->direction < 0) s->direction = 0;
    px = RD32(e + 8);
    line = RD32(G(0xb5838u));
    screen = RD32(G(0x138704u));
    if (s->w > MOST_SIZE || s->h > MOST_SIZE || px < 0x1000 || line > 640) {
        s->w = 0;
        return;
    }
    for (j = 0; j < s->h; j++)
        for (i = 0; i < s->w; i++) s->px[j * MOST_SIZE + i] = M[(px + (uint32_t)j * line + (uint32_t)i) & MEM_MASK];
    for (j = 0; j < AREA; j++)
        for (i = 0; i < AREA; i++) {
            const int X = x - MARGIN + i, Y = y - MARGIN + j;
            if (ON_SCREEN(X, Y)) s->behind[j * AREA + i] = M[(screen + (uint32_t)(Y * 320 + X)) & MEM_MASK];
        }
}

static int fits(const Ship *s, const uint8_t *screen) { /* of 1000 */
    int all = 0, same = 0, i, j;
    if (!s->w) return 0;
    for (j = 0; j < s->h; j++)
        for (i = 0; i < s->w; i++) {
            const uint8_t c = s->px[j * MOST_SIZE + i];
            if (!c || !ON_SCREEN(s->x + i, s->y + j)) continue;
            all++;
            same += screen[(s->y + j) * 320 + s->x + i] == c;
        }
    return all > 12 ? same * 1000 / all : 0;
}

static const Ship *shown(int which, const uint8_t *screen) {
    const Ship *best = NULL;
    int most = 350, i;
    for (i = 0; racing && i < KEPT; i++) {
        const int n = fits(&ships[which][i], screen);
        if (n <= most) continue;
        most = n;
        best = &ships[which][i];
    }
    return best;
}

int ships_seen(const uint8_t *screen) { return sprites_there && (shown(0, screen) || shown(1, screen)); }

/* Twice the middle of what is not empty. 0: all is. */
static int middle(const uint8_t *px, int line, int w, int h, int *x, int *y) {
    int left = w, right = -1, top = h, bottom = -1, i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) {
            if (!px[j * line + i]) continue;
            if (i < left) left = i;
            if (i > right) right = i;
            if (j < top) top = j;
            bottom = j;
        }
    *x = left + right;
    *y = top + bottom;
    return right >= 0;
}

static void paint(const Canvas *c, const Ship *s) {
    const char name[3] = {'h', (char)('2' + s->ship)};
    const Sprite psx = sprites_named(name, s->direction);
    int x, y, psx_x, psx_y, dx, dy, i, j;
    if (!psx.px || !middle(s->px, MOST_SIZE, s->w, s->h, &x, &y) ||
        !middle(psx.px, psx.w, psx.w, psx.h, &psx_x, &psx_y))
        return;
    dx = (x - psx_x) / 2;
    dy = (y - psx_y) / 2;
    for (j = -MARGIN; j < AREA - MARGIN; j++)
        for (i = -MARGIN; i < AREA - MARGIN; i++) {
            const int X = s->x + i, Y = s->y + j, at = Y * 320 + X, u = i - dx, v = j - dy;
            const int dos = i >= 0 && i < s->w && j >= 0 && j < s->h ? s->px[j * MOST_SIZE + i] : 0;
            const int own = u >= 0 && u < psx.w && v >= 0 && v < psx.h ? psx.px[v * psx.w + u] : 0;
            const int behind = s->behind[(j + MARGIN) * AREA + i + MARGIN];
            if (!ON_SCREEN(X, Y) || (!dos && !own)) continue;
            if (c->screen[at] != (dos ? dos : behind)) continue; /* something is in front of it */
            canvas_put(c, at, own ? canvas_colour(psx.palette, own) : c->palette[behind]);
        }
}

void ships_paint(const Canvas *c) {
    int i;
    for (i = 0; i < SHIPS; i++) {
        const Ship *s = shown(i, c->screen);
        if (s) paint(c, s);
    }
}
