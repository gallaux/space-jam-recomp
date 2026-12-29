/* Space Race, with the PlayStation's background, its bars and its seven extra ships.
 *
 * The game puts each picture together from three layers of stars and planets and then the ships, signs and so on, and
 * copies it to the screen. The same is done here next to it, with more than its 256 colours: `now` is the picture
 * being made, `shown` the one on the screen. */
#include <stdio.h>
#include <string.h>
#include "consoles.h"
#include "cpu.h"
#include "enhance.h"
#include "match.h"
#include "recomp_sj.h"
#include "rt.h"
#include "sprites.h"

#define SHIPS     2 /* the rocket, the car */
#define PSX_SHIPS 7 /* groups h3 to h9 */

int race_ship[SHIPS];
static int racing, chosen[SHIPS];

/* ------------------------------------------------------------------ the picture */
typedef struct {
    uint32_t rgb; /* a colour of the PlayStation's, or: */

    enum { BACKGROUND, GAME_COLOUR, OURS } what; /* the game's colour is `number` */

    uint8_t number, glass; /* glass: the empty part of a bar is in front of it */
} Spot;

typedef struct {
    Spot spot[SCREEN_PIXELS];
    uint8_t game[SCREEN_PIXELS]; /* the game's own picture that it goes with */
    int camera_x, camera_y, there;
} Race;

static Race now, shown;
static uint32_t race_palette[256]; /* the last one that was not the pause menu's */

/* ------------------------------------------------------------------ the background
 * pic/RACE (tools/psx.py): how many tiles, the tiles of 16 x 16 (15 bits, 0 = empty), then three maps of 64 x 64, the
 * nearest first. As the disc's SPACEBG.DEF says, each moves at a speed of its own and is darkened, of 256 and 128. */
enum { TILE = 16, MAP = 64, LAYERS = 3, MAP_PIXELS = MAP * TILE, NO_TILE = 0xffff };

static const struct {
    int speed, light;
} layer[LAYERS] = {{0x4c, 0x46}, {0x26, 0x37}, {0x0a, 0x78}};

static const uint8_t *tiles, *maps;

static void load_background(void) {
    static int tried;
    char path[800];
    uint8_t *file;
    long size = 0, n;
    if (tried++ || !psx_dir[0]) return;
    snprintf(path, sizeof path, "%s/pic/RACE", psx_dir);
    if (!(file = load_file(path, &size)) || size < 2) return;
    n = le16(file);
    if (size != 2 + n * TILE * TILE * 2 + LAYERS * MAP * MAP * 2) return;
    tiles = file + 2;
    maps = tiles + n * TILE * TILE * 2;
}

static int wrapped(int v) { return v & (MAP_PIXELS - 1); }

static uint32_t background_at(const Race *race, int x, int y) {
    int i;
    for (i = 0; i < LAYERS; i++) {
        const int u = wrapped(x + (race->camera_x * layer[i].speed >> 8));
        const int v = wrapped(y + (race->camera_y * layer[i].speed >> 8));
        const unsigned tile = le16(maps + 2 * ((i * MAP + v / TILE) * MAP + u / TILE));
        unsigned c;
        if (tile == NO_TILE) continue;
        c = le16(tiles + 2 * (tile * TILE * TILE + (unsigned)(v % TILE * TILE + u % TILE)));
        if (!c) continue;
#define PART(shift) ((c >> (shift) & 31) * 255 / 31 * (unsigned)layer[i].light / 128)
        return 0xff000000u | PART(0) << 16 | PART(5) << 8 | PART(10);
#undef PART
    }
    return 0xff000000u;
}

/* ------------------------------------------------------------------ a race begins, or something else */
static void race_begins(void) {
    const uint32_t chance = (uint32_t)(clock_now() / 7919);
    int i;
    load_background();
    racing = 1;
    wide.there = 0; /* it can be between two quarters of a match */
    now.there = shown.there = 0;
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

int race_is_drawn(void) { return racing && tiles && sprites_there && enhance_use[USE_PICTURES] && !rt_rehearsing; }

/* ------------------------------------------------------------------ what the game draws */
void F_00051dc4(void) { /* EAX one of the three layers; EDX, EBX where. The furthest comes first */

    enum { FURTHEST = 0x4e4f8 };

    if (RD32(R(4)) == G(FURTHEST)) {
        now.there = race_is_drawn();
        now.camera_x = (int32_t)RD32(G(0x13873cu));
        now.camera_y = (int32_t)RD32(G(0x138740u));
        if (now.there) memset(now.spot, 0, sizeof now.spot);
    }
    F_00051dc4_orig();
}

static void put_number(int at, uint8_t number) {
    now.spot[at].what = GAME_COLOUR;
    now.spot[at].number = number;
    now.spot[at].glass = 0;
}

static void put_rgb(int at, uint32_t rgb) {
    now.spot[at].what = OURS;
    now.spot[at].rgb = rgb;
    now.spot[at].glass = 0;
}

/* The game's bars are blue on grey. The PlayStation's are blue, red and, above, purple, and their grey is glass. */
static void put_bar(int at, uint8_t number, uint32_t filled) {
    const uint8_t *c = vga_dac + 3 * number; /* of 63 */
    if (c[2] > 24 && c[0] < 8 && c[1] < 8)
        put_rgb(at, filled);
    else if (c[0] == c[1] && c[1] == c[2] && c[0] > 24 && c[0] < 32)
        now.spot[at].glass = 1;
    else
        put_number(at, number);
}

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

static int is_ship(const Sprite *s, int x, int y) {
    return x >= 0 && y >= 0 && x < s->w && y < s->h && s->px[y * s->w + x];
}

static uint8_t pinkest(const uint8_t *px, int line, int w, int h) {
    int i, j, most = -999;
    uint8_t best = 0;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) {
            const uint8_t number = px[j * line + i], *c = vga_dac + 3 * number;
            const int pink = c[0] + c[2] - 2 * c[1];
            if (!number || pink <= most) continue;
            most = pink;
            best = number;
        }
    return best;
}

/* The thick pink line around a ship with a shield. */
static void put_shield(const Sprite *s, int x, int y, uint8_t colour) {
    enum { THICK = 3 };

    int i, j, u, v;
    for (j = -THICK; j < s->h + THICK; j++)
        for (i = -THICK; i < s->w + THICK; i++) {
            int is_near = 0;
            if (!ON_SCREEN(x + i, y + j) || is_ship(s, i, j)) continue;
            for (v = -THICK; v <= THICK && !is_near; v++)
                for (u = -THICK; u <= THICK; u++)
                    is_near |= u * u + v * v <= THICK * THICK && is_ship(s, i + u, j + v);
            if (is_near) put_number((y + j) * SCREEN_W + x + i, colour);
        }
}

/* The ships are in 128 directions, on the PlayStation too. */
static int put_ship(int ship, int direction, const uint8_t *px, int line, int w, int h, int x, int y,
                    int has_shield) {
    const char name[3] = {'h', (char)('2' + ship)};
    const Sprite psx = sprites_named(name, direction);
    int game_x, game_y, psx_x, psx_y, i, j;
    if (!psx.px || !middle(px, line, w, h, &game_x, &game_y) || !middle(psx.px, psx.w, psx.w, psx.h, &psx_x, &psx_y))
        return 0;
    x += (game_x - psx_x) / 2;
    y += (game_y - psx_y) / 2;
    if (has_shield) put_shield(&psx, x, y, pinkest(px, line, w, h));
    for (j = 0; j < psx.h; j++)
        for (i = 0; i < psx.w; i++) {
            const uint8_t c = psx.px[j * psx.w + i];
            if (c && ON_SCREEN(x + i, y + j)) put_rgb((y + j) * SCREEN_W + x + i, canvas_colour(psx.palette, c));
        }
    return 1;
}

static void put_picture(uint32_t e, int x, int y) {
    enum { CAR = 1, CAR_SHIELDED = 3, ROCKET = 4, ROCKET_SHIELDED = 6, BAR_ABOVE = 12, BAR_BESIDE = 13 };

    static const uint32_t blue = 0xff000094u, red = 0xff940000u, purple = 0xff940094u;
    const int set = (int)RD32(e - 8), direction = (int)RD32(e - 12) - 1, w = RD16(e), h = RD16(e + 2);
    const int line = (int)RD32(G(0xb5838u)), has_shield = set == CAR_SHIELDED || set == ROCKET_SHIELDED;
    const int ship = set == ROCKET || set == ROCKET_SHIELDED ? chosen[0] : set == CAR || has_shield ? chosen[1] : 0;
    const uint8_t *px = M + (RD32(e + 8) & MEM_MASK);
    int i, j;
    if (ship && put_ship(ship, direction < 0 ? 0 : direction, px, line, w, h, x, y, has_shield)) return;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) {
            const uint8_t c = px[j * line + i];
            const int at = (y + j) * SCREEN_W + x + i;
            if (!c || !ON_SCREEN(x + i, y + j)) continue;
            if (set == BAR_ABOVE || set == BAR_BESIDE)
                put_bar(at, c, set == BAR_ABOVE ? purple : x < SCREEN_W / 2 ? blue : red);
            else
                put_number(at, c);
        }
}

/* The game is about to draw the picture in EAX; EDX, EBX where, when it is neither turned nor made larger. */
void race_draws(void (*as_the_game)(void), int is_plain) {
    static uint8_t before[SCREEN_PIXELS];
    int at;
    if (!now.there) {
        as_the_game();
    } else if (is_plain) {
        put_picture(R(0), (int32_t)R(2), (int32_t)R(3));
        as_the_game();
    } else {
        memcpy(before, M + TARGET, sizeof before);
        as_the_game();
        for (at = 0; at < SCREEN_PIXELS; at++)
            if (before[at] != M[TARGET + (uint32_t)at]) put_number(at, M[TARGET + (uint32_t)at]);
    }
}

void race_done(void) { /* the picture goes to the screen */
    if (!now.there) return;
    memcpy(now.game, M + TARGET, sizeof now.game);
    shown = now;
    now.there = 0;
}

/* ------------------------------------------------------------------ painting */
static uint32_t race_colour(int at, const uint32_t *palette) {
    const Spot *s = &shown.spot[at];
    uint32_t rgb = s->what == OURS ? s->rgb : palette[s->number];
    if (s->what == BACKGROUND) rgb = background_at(&shown, at % SCREEN_W, at / SCREEN_W);
    return s->glass ? 0xff000000u | ((rgb >> 1 & 0x7f7f7fu) + 0x393939u) : rgb;
}

/* The race behind the pause menu, as dark as the game makes its own picture. 0: there is none. */
int race_paused(uint32_t *out) {
    enum { DARKER = 2 };

    int at;
    if (!racing || !shown.there) return 0;
    for (at = 0; at < SCREEN_PIXELS; at++)
        out[at] = 0xff000000u | (race_colour(at, race_palette) / DARKER & 0x7f7f7fu);
    return 1;
}

int race_picture(uint32_t *out, const uint8_t *screen) {
    enum { STEP = 7 };

    const Canvas c = {out, ENH_W, ENH_PER_DOS_LINE, screen, palette_now};
    int same = 0, at;
    if (!racing || !shown.there) return 0;
    for (at = 0; at < SCREEN_PIXELS; at += STEP) same += screen[at] == shown.game[at];
    if (same < SCREEN_PIXELS / STEP / 2) return 0; /* something else is on the screen */
    for (at = 0; at < SCREEN_PIXELS; at++) {
        /* what differs is something in front of it all */
        canvas_put(&c, at, screen[at] == shown.game[at] ? race_colour(at, palette_now) : palette_now[screen[at]]);
    }
    memcpy(race_palette, palette_now, sizeof race_palette);
    return 1;
}
