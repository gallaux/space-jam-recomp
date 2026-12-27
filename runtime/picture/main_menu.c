/* The main menu's picture. Its middle button says Online Play and the television Marvin's helper holds says Options,
 * on every version: the words are put together from the letters of the buttons beside them. With the PlayStation disc
 * the whole menu is that version's (background, frames and buttons), with the Saturn disc the background. The game
 * itself sees nothing of it. */
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "consoles.h"
#include "enhance.h"
#include "sprites.h"

#define BUTTONS 26 /* sets of FLUFF */
#define HELPER  29

/* Pictures of BUTTONS: lit words, and over those not chosen the same again, darker; then the bulbs the finger lights.
 */
enum { TOURNAMENT = 12, OPTIONS = 14, PLAY_GAME = 16, WORDS_END = 18, FIRST_BULB = 19 };

enum { PLAY_BUTTON, ONLINE_BUTTON, TOURNAMENT_BUTTON };

static uint8_t *bare, bare_palette[768]; /* the DOS version's, without what the game draws on it */
static const uint32_t *console;          /* a console's, 320 x 240 */

void main_menu_init(const char *data_dir, const uint32_t *background) {
    console = background;
    bare = load_art(data_dir, "MENUBKG", bare_palette);
}

/* ------------------------------------------------------------------ "Online" over "Play"
 * Columns a to b, lines up to low, of the lit pictures "Options" (from 0) and "Play Game" (1), and where they go. On
 * PC, then PlayStation. */
#define LETTERS 10

typedef struct {
    uint8_t from, a, b, up, low;
    int8_t x, y;
} Letter;

enum { PC, PSX };

static const Letter letters[2][10] = {
    /* in the pictures they touch: cut between them, and set one apart */
    {{0, 10, 24, 6, 17, 15, -4},
     {0, 62, 73, 9, 17, 30, -4},
     {1, 15, 21, 7, 17, 41, -5},
     {0, 45, 51, 8, 17, 48, -4},
     {0, 62, 73, 9, 17, 55, -4},
     {1, 79, 88, 10, 17, 67, -5},
     {1, 4, 16, 8, 17, 26, 6},
     {1, 15, 21, 7, 17, 38, 6},
     {1, 21, 30, 10, 17, 45, 6},
     {1, 31, 43, 10, 20, 55, 6}},
    {{0, 11, 25, 8, 20, 17, -6},
     {0, 64, 75, 12, 20, 32, -6},
     {1, 17, 24, 9, 21, 43, -7},
     {0, 47, 53, 10, 20, 51, -6},
     {0, 64, 75, 12, 20, 58, -6},
     {1, 81, 89, 13, 20, 70, -7},
     {1, 6, 18, 10, 20, 27, 6},
     {1, 17, 24, 9, 21, 39, 6},
     {1, 23, 31, 13, 20, 47, 6},
     {1, 32, 45, 13, 23, 56, 6}}};

/* The l has its foot under the P (whose last column is the l's first), and the a begins beside its stem. */
static int is_of_another(int version, int letter, int x, int y) {
    enum { P = 6, L_OF_ONLINE = 2, L_OF_PLAY = 7 };

    const int foot = version == PSX ? 19 : 15, column = version == PSX ? 17 : 15;
    if (letter == P) return x == column && y >= foot;
    if (letter != L_OF_ONLINE && letter != L_OF_PLAY) return 0;
    return (x == column && y < foot) || (version == PSX && x > 21 && y > 13);
}

static int is_lettering(const uint8_t *c) { return c[0] > c[2] + 14 && c[0] * 10 >= c[1] * 9; }

/* ------------------------------------------------------------------ painting */
static int light[3] = {256, 256, 256}; /* the game fades it */

static uint32_t lit(const uint8_t *c, int of) { /* of: 256 */
    uint32_t rgb = 0xff000000u;
    int i;
    for (i = 0; i < 3; i++) rgb |= (uint32_t)(c[i] * light[i] / 256 * of / 256) << (16 - 8 * i);
    return rgb;
}

static uint32_t now_on_screen(uint8_t c, int of) {
    const uint8_t *p = vga_dac + 3 * c;
    return 0xff000000u | (uint32_t)(p[0] * 255 / 63 * of / 256) << 16 | (uint32_t)(p[1] * 255 / 63 * of / 256) << 8 |
           (uint32_t)(p[2] * 255 / 63 * of / 256);
}

/* rows: of the picture for one line here, ENH_PER_DOS_LINE or ENH_PER_CONSOLE_LINE */
static void dot(uint32_t *out, int x, int y, int rows, uint32_t rgb) {
    int r;
    if (x < 0 || x >= ENH_W || y < 0 || y >= ENH_H / rows) return;
    for (r = 0; r < rows; r++) out[(y * rows + r) * ENH_W + x] = rgb;
}

/* The television of Marvin's helper: what it said taken out, and OPTIONS in its red. */
static void paint_television(uint32_t *out, const Drawn *d, const uint8_t *screen) {
    static const char *const font[7][8] = {{".##.", "#..#", "#..#", "#..#", "#..#", "#..#", ".##."},
                                           {"....", "....", "###.", "#..#", "#..#", "###.", "#...", "#..."},
                                           {"...", ".#.", "###", ".#.", ".#.", ".#.", "..#"},
                                           {".", "#", ".", "#", "#", "#", "#"},
                                           {"....", "....", ".##.", "#..#", "#..#", "#..#", ".##."},
                                           {"....", "....", "###.", "#..#", "#..#", "#..#", "#..#"},
                                           {"....", "....", ".###", "#...", ".##.", "...#", "###."}};
    static const uint8_t back[3] = {18, 15, 16}, red[3] = {214, 6, 4}, dark_red[3] = {176, 6, 4};

    enum { LEFT = 7, TOP = 46 };

    int x, y, i, j, left = LEFT;
    if (d->frame != 1 && d->frame != 2) return;
#define IS_SHOWN(X, Y) \
    (ON_SCREEN(d->x + (X), d->y + (Y)) && screen[(d->y + (Y)) * SCREEN_W + d->x + (X)] == d->px[(Y) * d->w + (X)])
    for (y = 40; y < 60 && y < d->h; y++)
        for (x = LEFT; x < 40 && x < d->w; x++) {
            const uint8_t *c = vga_dac + 3 * d->px[y * d->w + x];
            if (c[0] > c[1] + 5 && c[1] < 14 && IS_SHOWN(x, y))
                dot(out, d->x + x, d->y + y, ENH_PER_DOS_LINE, lit(back, 256));
        }
    for (i = 0; i < 7; i++) {
        for (j = 0; j < 8 && font[i][j]; j++)
            for (x = 0; font[i][j][x]; x++) {
                if (font[i][j][x] != '#' || left + x >= d->w || TOP + j >= d->h || !IS_SHOWN(left + x, TOP + j))
                    continue;
                dot(out, d->x + left + x, d->y + TOP + j, ENH_PER_DOS_LINE, lit(j > 4 ? dark_red : red, 256));
            }
        left += (int)strlen(font[i][0]) + 1;
    }
#undef IS_SHOWN
}

/* ------------------------------------------------------------------ the PlayStation's buttons */
/* A colour of a button where there are no words: they all have the same light on them. */
#define PLAIN_X 70
#define PLAIN_Y 3

static const uint8_t *colour_at(const Sprite *s, int x, int y) { return s->palette + 3 * s->px[y * s->w + x]; }

static int is_near_lettering(const Sprite *s, int x, int y) {
    int i, j;
    for (j = -1; j <= 1; j++)
        for (i = -1; i <= 1; i++)
            if (is_lettering(colour_at(s, x + i, y + j))) return 1;
    return 0;
}

static int can_have_words(int x, int y) { return x > 9 && x < 92 && y > 1 && y < 30; }

static void paint_sprite(uint32_t *out, const Sprite *s, int left, int top) {
    int x, y;
    for (y = 0; y < s->h; y++)
        for (x = 0; x < s->w; x++)
            if (s->px[y * s->w + x]) dot(out, left + x, top + y, ENH_PER_CONSOLE_LINE, lit(colour_at(s, x, y), 256));
}

/* Without words, in its own shape and colour; the light on it is `other`'s, whose words are easier to take out. */
static void paint_blank_button(uint32_t *out, const Sprite *s, const Sprite *other, int left, int top) {
    const uint8_t *own_plain = colour_at(s, PLAIN_X, PLAIN_Y), *other_plain = colour_at(other, PLAIN_X, PLAIN_Y);
    int x, y, i;
    for (y = 0; y < s->h; y++)
        for (x = 0; x < s->w; x++) {
            const uint8_t *c = colour_at(s, x, y);
            uint8_t mixed[3];
            if (!s->px[y * s->w + x]) continue;
            if (x < other->w && y < other->h && other->px[y * other->w + x]) {
                const int word = can_have_words(x, y) && is_near_lettering(other, x, y);
                const uint8_t *from = word ? other_plain : colour_at(other, x, y);
                for (i = 0; i < 3; i++) {
                    const int v = from[i] + own_plain[i] - other_plain[i];
                    mixed[i] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
                }
                c = mixed;
            }
            dot(out, left + x, top + y, ENH_PER_CONSOLE_LINE, lit(c, 256));
        }
}

static void paint_button(uint32_t *out, const Sprite *s, int left, int top, int words, int word_light) {
    int x, y;
    for (y = 0; y < s->h; y++)
        for (x = 0; x < s->w; x++) {
            const uint8_t *c = colour_at(s, x, y);
            if (!s->px[y * s->w + x]) continue;
            if (!words && can_have_words(x, y) && is_near_lettering(s, x, y)) c = colour_at(s, PLAIN_X, PLAIN_Y);
            dot(out, left + x, top + y, ENH_PER_CONSOLE_LINE, lit(c, is_lettering(c) ? word_light : 256));
        }
}

static void write_online_play(uint32_t *out, const Sprite *options, const Sprite *play, int left, int top,
                              int word_light) {
    int i, x, y;
    for (i = 0; i < LETTERS; i++) {
        const Letter *l = &letters[PSX][i];
        const Sprite *s = l->from ? play : options;
        for (y = l->up; y <= l->low; y++)
            for (x = l->a; x < l->b; x++)
                if (is_lettering(colour_at(s, x, y)) && !is_of_another(PSX, i, x, y))
                    dot(out, left + l->x + x - l->a, top + y + l->y, ENH_PER_CONSOLE_LINE,
                        lit(colour_at(s, x, y), word_light));
    }
}

static int paint_psx_button(uint32_t *out, int which, int chosen, int blank) {
    enum { OPTIONS_PICTURE = 3, PLAY_PICTURE = 4 }; /* of group mb */

    static const int number[3] = {PLAY_PICTURE, OPTIONS_PICTURE, 2}, frame_left[3] = {0, 106, 212};
    const Sprite s = sprites_named("mb", number[which]), options = sprites_named("mb", OPTIONS_PICTURE);
    const Sprite play = sprites_named("mb", PLAY_PICTURE), frame = sprites_named("mp", 0);
    const int left = frame_left[which] + 6, top = 200, word_light = chosen ? 256 : 150;
    if (!s.px || !options.px || !play.px || !frame.px) return 0;
    paint_sprite(out, &frame, frame_left[which], 197);
    if (blank && which != ONLINE_BUTTON)
        paint_blank_button(out, &s, &options, left, top);
    else
        paint_button(out, &s, left, top, which != ONLINE_BUTTON, word_light);
    if (which == ONLINE_BUTTON && !blank) write_online_play(out, &s, &play, left, top, word_light);
    return 1;
}

static void paint_console_background(uint32_t *out, const uint32_t *px) {
    int x, y;
    for (y = 0; y < CONSOLE_H; y++)
        for (x = 0; x < SCREEN_W; x++) {
            const uint32_t rgb = px[y * SCREEN_W + x];
            const uint8_t c[3] = {(uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb};
            dot(out, x, y, ENH_PER_CONSOLE_LINE, lit(c, 256));
        }
}

int main_menu_frame(uint32_t *to) {
    static uint32_t art[ENH_W * ENH_H];
    int y, i, all = 1;
    if (!console || !enhance_use[USE_PICTURES]) return 0;
    light[0] = light[1] = light[2] = 256;
    paint_console_background(art, console);
    for (i = 0; i < 3; i++) all &= paint_psx_button(art, i, 1, 1);
    for (y = 0; y < CONSOLE_H; y++)
        memcpy(to + y * SCREEN_W, art + y * ENH_PER_CONSOLE_LINE * ENH_W, SCREEN_W * sizeof *to);
    return 1 + all;
}

/* ------------------------------------------------------------------ the DOS version's middle button */
static void write_dos_online_play(uint32_t *out, const Drawn *options, const Drawn *play, const uint8_t *screen,
                                  const uint8_t *menu, int chosen) {
    const uint8_t plain = options->px[5 * options->w + 70];
    const int word_light = chosen ? 256 : 165;
    int x, y, i, u, v;
#define IS_SHOWN(at) (screen[at] == menu[at])
    for (y = 1; y < 27 && y < options->h; y++)
        for (x = 6; x < 87 && x < options->w; x++) {
            const int X = options->x + x, Y = options->y + y, at = Y * SCREEN_W + X;
            const uint8_t c = options->px[y * options->w + x];
            int word = 0;
            if (!c || !ON_SCREEN(X, Y) || !IS_SHOWN(at)) continue;
            for (v = -1; v <= 1; v++)
                for (u = -1; u <= 1; u++)
                    word |= is_lettering(vga_dac + 3 * options->px[(y + v) * options->w + x + u]);
            if (word || menu[at] != c) dot(out, X, Y, ENH_PER_DOS_LINE, now_on_screen(plain, 256));
        }
    for (i = 0; i < LETTERS; i++) {
        const Letter *l = &letters[PC][i];
        const Drawn *d = l->from ? play : options;
        for (y = l->up; y <= l->low; y++)
            for (x = l->a; x < l->b; x++) {
                const int X = options->x + l->x + x - l->a, Y = options->y + y + l->y;
                const uint8_t c = d->px[y * d->w + x];
                if (!is_lettering(vga_dac + 3 * c) || is_of_another(PC, i, x, y)) continue;
                if (ON_SCREEN(X, Y) && IS_SHOWN(Y * SCREEN_W + X))
                    dot(out, X, Y, ENH_PER_DOS_LINE, now_on_screen(c, word_light));
            }
    }
#undef IS_SHOWN
}

/* ------------------------------------------------------------------ is it on the screen, and how? */
static void draw_on(uint8_t *menu, const Drawn *d) {
    int x, y;
    for (y = 0; y < d->h; y++)
        for (x = 0; x < d->w; x++)
            if (d->px[y * d->w + x] && ON_SCREEN(d->x + x, d->y + y))
                menu[(d->y + y) * SCREEN_W + d->x + x] = d->px[y * d->w + x];
}

static int alike(const DrawnList *list, const uint8_t *screen) { /* of 1000 */
    static uint8_t menu[SCREEN_PIXELS];
    int title = 0, options = 0, same = 0, i;
    for (i = 0; i < list->n; i++) {
        const Drawn *d = &list->all[i];
        title |= drawn_is(d, FILE_FLUFF, HELPER) && d->frame == 0;
        options |= drawn_is(d, FILE_FLUFF, BUTTONS) && (d->frame == OPTIONS || d->frame == OPTIONS + 1);
    }
    if (!title || !options) return 0;
    memcpy(menu, bare, sizeof menu);
    for (i = 0; i < list->n; i++) draw_on(menu, &list->all[i]);
    for (i = 0; i < SCREEN_PIXELS; i += 7) same += screen[i] == menu[i];
    return (int)(same * 7000L / SCREEN_PIXELS);
}

static const DrawnList *shown(const uint8_t *screen) {
    const DrawnList *last = sprites_drawn(0), *before = sprites_drawn(1);
    const int a = alike(last, screen), b = alike(before, screen);
    if (a < 600 && b < 600) return NULL;
    return b > a ? before : last;
}

static void find_light(const uint8_t *screen) {
    int whole[3] = {1, 1, 1}, now[3] = {0}, i, c;
    for (i = 0; i < SCREEN_PIXELS; i += 7) {
        if (screen[i] != bare[i]) continue;
        for (c = 0; c < 3; c++) {
            whole[c] += bare_palette[3 * bare[i] + c];
            now[c] += vga_dac[3 * screen[i] + c] * 255 / 63;
        }
    }
    for (c = 0; c < 3; c++) {
        light[c] = now[c] * 256 / whole[c];
        if (light[c] > 244) light[c] = 256;
    }
}

/* What the console's picture stands for: the bare menu, without what moves in front of it. */
typedef struct {
    uint8_t menu[SCREEN_PIXELS];
    const Drawn *options, *play; /* the lit words */
    int chosen;                  /* a button, or -1 */
} Scene;

static void look_at(Scene *s, const DrawnList *list) {
    int dark[3] = {0}, i; /* by button: its darker words are over the lit ones */
    memcpy(s->menu, bare, sizeof s->menu);
    s->options = s->play = NULL;
    for (i = 0; i < list->n; i++) {
        const Drawn *d = &list->all[i];
        const int is_word = drawn_is(d, FILE_FLUFF, BUTTONS) && d->frame >= TOURNAMENT && d->frame < WORDS_END;
        if (is_word || (drawn_is(d, FILE_FLUFF, BUTTONS) && d->frame == WORDS_END) ||
            (drawn_is(d, FILE_FLUFF, HELPER) && !d->frame))
            draw_on(s->menu, d);
        if (!is_word) continue;
        dark[(PLAY_GAME - (d->frame & ~1)) / 2] = d->frame & 1; /* the one chosen comes over its darker words */
        if (d->frame == OPTIONS) s->options = d;
        if (d->frame == PLAY_GAME) s->play = d;
    }
    for (s->chosen = 0; s->chosen < 3 && dark[s->chosen]; s->chosen++) continue;
    if (s->chosen == 3) s->chosen = -1;
}

int main_menu_picture(uint32_t *out) {
    static Scene scene;
    static uint32_t art[ENH_W * ENH_H];
    const uint8_t *screen = M + VGA_BASE;
    const DrawnList *list = bare ? shown(screen) : NULL;
    const uint32_t *back = enhance_use[USE_PICTURES] ? console : NULL;
    int i, y, at, psx = 0;
    if (!list) return 0;
    enhance_what = "main menu";
    find_light(screen);
    for (at = 0; at < SCREEN_PIXELS; at++)
        dot(out, at % SCREEN_W, at / SCREEN_W, ENH_PER_DOS_LINE, now_on_screen(screen[at], 256));
    look_at(&scene, list);
    if (back) {
        paint_console_background(art, back);
        psx = 1;
        for (i = 0; i < 3; i++) psx = psx && paint_psx_button(art, i, scene.chosen == i, 0);
        for (i = 0; psx && i < list->n; i++) /* its menu has no bulbs */
            if (drawn_is(&list->all[i], FILE_FLUFF, BUTTONS) && list->all[i].frame >= FIRST_BULB)
                draw_on(scene.menu, &list->all[i]);
        for (at = 0; at < (psx ? SCREEN_H : 160) * SCREEN_W; at++) /* the Saturn's has other buttons */
            if (screen[at] == scene.menu[at])
                for (y = at / SCREEN_W * ENH_PER_DOS_LINE, i = 0; i < ENH_PER_DOS_LINE; i++)
                    out[(y + i) * ENH_W + at % SCREEN_W] = art[(y + i) * ENH_W + at % SCREEN_W];
    }
    for (i = 0; i < list->n; i++)
        if (drawn_is(&list->all[i], FILE_FLUFF, HELPER)) paint_television(out, &list->all[i], screen);
    if (!psx && scene.options && scene.play)
        write_dos_online_play(out, scene.options, scene.play, screen, scene.menu, scene.chosen == ONLINE_BUTTON);
    return 1;
}
