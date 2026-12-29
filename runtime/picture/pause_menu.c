/* When the game pauses it makes room for its menu's colours: every pixel gets another number, and the palette is a
 * darker one. What each number became is seen by comparing the screen with the picture as it was. Then the menu
 * itself: purple, as our own, and with the PlayStation's ray gun. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "enhance.h"
#include "match.h"
#include "match_art.h"
#include "pause_options.h"
#include "sprites.h"

static int is_yellow(uint8_t c) { /* the menu's pointer */
    const uint8_t *p = vga_dac + 3 * c;
    return p[0] > 26 && p[1] > 26 && p[2] < 9 && abs(p[0] - p[1]) < 9;
}

int pause_in_menu(const Pause *p, int x, int y, int more) {
    return x >= p->left - more && x <= p->right + more && y >= p->top - more && y <= p->bottom + more;
}

int pause_is_pointer(const Pause *p, int x, int y, uint8_t colour) {
    return x >= p->left - 44 && x < p->left + 24 && y >= p->top - 6 && y < p->bottom + 6 && is_yellow(colour);
}

/* ------------------------------------------------------------------ the panel */
static void find_ends(const int *count, int n, int *first, int *last) {
    int i;
    *first = n;
    *last = -1;
    for (i = 0; i < n; i++)
        if (count[i] > 40) {
            if (*last < 0) *first = i;
            *last = i;
        }
}

static void find_panel(Pause *p, const uint8_t *screen) { /* most of what is in the middle is its colour */
    int much[256] = {0}, rows[SCREEN_H] = {0}, columns[SCREEN_W] = {0}, colour = 0, x, y, i;
    for (y = 60; y < 190; y++)
        for (x = 60; x < 260; x++) much[screen[y * SCREEN_W + x]]++;
    for (i = 1; i < 256; i++)
        if (much[i] > much[colour]) colour = i;
    for (i = 0; i < SCREEN_PIXELS; i++)
        if (screen[i] == colour) {
            rows[i / SCREEN_W]++;
            columns[i % SCREEN_W]++;
        }
    find_ends(columns, SCREEN_W, &p->left, &p->right);
    find_ends(rows, SCREEN_H, &p->top, &p->bottom);
}

/* It has a border: as long as the next line around it is not the match. */
static void add_border(Pause *p, const uint8_t *screen) {
    int i, x, y;
    for (i = 0; i < 12 && p->right > 0; i++) {
        const int w = p->right - p->left, h = p->bottom - p->top;
        int left = 0, right = 0, top = 0, bottom = 0;
#define IS_NOT_MATCH(x, y) \
    (ON_SCREEN(x, y) && screen[(y) * SCREEN_W + (x)] != p->to[wide.shown[(y) * SCREEN_W + (x)]])
        for (y = p->top; y <= p->bottom; y++) {
            left += IS_NOT_MATCH(p->left - 1, y);
            right += IS_NOT_MATCH(p->right + 1, y);
        }
        for (x = p->left; x <= p->right; x++) {
            top += IS_NOT_MATCH(x, p->top - 1);
            bottom += IS_NOT_MATCH(x, p->bottom + 1);
        }
#undef IS_NOT_MATCH
        if (left * 3 > h * 2) p->left--;
        if (right * 3 > h * 2) p->right++;
        if (top * 3 > w * 2) p->top--;
        if (bottom * 3 > w * 2) p->bottom++;
    }
}

/* ------------------------------------------------------------------ the colours */
static uint8_t nearest(const uint8_t *colour, const int light[3]) { /* once it is that much darker */
    int i, k, best = 0, least = 1 << 30;
    for (i = 0; i < 256; i++) {
        int d = 0;
        for (k = 0; k < 3; k++) {
            const int e = vga_dac[3 * i + k] - colour[k] * light[k] / 256;
            d += e * e;
        }
        if (d >= least) continue;
        least = d;
        best = i;
    }
    return (uint8_t)best;
}

int pause_look(Pause *p, const uint8_t *screen) {
    static int votes[256][256];
    const uint8_t *unfaded = palette_unfaded();
    int64_t now[3] = {0}, then[3] = {1, 1, 1};
    int i, k, x, y, moved = 0;
    if (!unfaded || !memcmp(unfaded, vga_dac, 768)) return 0;
    find_panel(p, screen);
    memset(votes, 0, sizeof votes);
    for (y = 0; y < SCREEN_H; y++)
        for (x = 0; x < SCREEN_W; x++) {
            /* the scoreboard comes down when it pauses, after the picture was put together: match_art.c knows where
             */
            const int at = y * SCREEN_W + x, was = front_on[at] ? front_is[at] : wide.shown[at];
            if (!pause_in_menu(p, x, y, 12) && !is_yellow(screen[at])) votes[was][screen[at]]++;
        }
    for (i = 0; i < 256; i++) {
        int all = 0, most = 0;
        for (k = 0; k < 256; k++) {
            all += votes[i][k];
            if (votes[i][k] > votes[i][most]) most = k;
        }
        p->unsure[i] = !all || votes[i][most] * 2 < all;
        if (p->unsure[i]) continue;
        p->to[i] = (uint8_t)most;
        moved += most != i;
        for (k = 0; k < 3; k++) {
            now[k] += (int64_t)vga_dac[3 * most + k] * all;
            then[k] += (int64_t)unfaded[3 * i + k] * all;
        }
    }
    if (moved < 4 && (p->right - p->left < 150 || p->bottom - p->top < 70)) return 0; /* only darker, and no menu */
    for (k = 0; k < 3; k++) {
        const int light = (int)(now[k] * 256 / then[k]);
        p->light[k] = light > 256 ? 256 : light;
    }
    for (i = 0; i < 256; i++)
        if (p->unsure[i]) p->to[i] = nearest(unfaded + 3 * i, p->light);
    add_border(p, screen);
    return 1;
}

/* ------------------------------------------------------------------ the pointer
 * The ray gun, all in yellow on DOS, in its colours on the PlayStation. The yellow one is found and taken out (behind
 * it is the match, or the menu, which looks the same further on), and the other is put with the end of its barrel
 * where the yellow one's was. */
typedef struct {
    int left, right, top, bottom, n;
} Piece;

static struct {
    Sprite s;
    int left, y, tip; /* its left edge; the end of the barrel: on the screen, and its row in the picture */
} gun;

static Piece take_piece(uint8_t *part_of, int start) { /* connected with this pixel */
    static uint16_t todo[SCREEN_PIXELS];
    Piece p = {SCREEN_W, -1, SCREEN_H, -1, 1};
    int i, x, y;
    todo[0] = (uint16_t)start;
    part_of[start] = 0;
    for (i = 0; i < p.n; i++) {
        const int at = todo[i], u = at % SCREEN_W, v = at / SCREEN_W;
        if (u < p.left) p.left = u;
        if (u > p.right) p.right = u;
        if (v < p.top) p.top = v;
        if (v > p.bottom) p.bottom = v;
        for (y = v - 1; y <= v + 1; y++)
            for (x = u - 1; x <= u + 1; x++) {
                if (!ON_SCREEN(x, y) || !part_of[y * SCREEN_W + x]) continue;
                part_of[y * SCREEN_W + x] = 0;
                todo[p.n++] = (uint16_t)(y * SCREEN_W + x);
            }
    }
    return p;
}

/* The largest piece in yellow: a player who stands beside the menu may have some too. */
static int find_pointer(const Pause *p, const uint8_t *screen, Piece *best) {
    static uint8_t part_of[SCREEN_PIXELS];
    int x, y, at;
    memset(part_of, 0, sizeof part_of);
    for (y = p->top < 6 ? 0 : p->top - 6; y < SCREEN_H && y < p->bottom + 6; y++)
        for (x = p->left < 44 ? 0 : p->left - 44; x < p->left + 24; x++) {
            at = y * SCREEN_W + x;
            part_of[at] = screen[at] != p->to[wide.shown[at]] && is_yellow(screen[at]);
        }
    best->n = 0;
    for (at = 0; at < SCREEN_PIXELS; at++) {
        Piece piece;
        if (!part_of[at]) continue;
        piece = take_piece(part_of, at);
        if (piece.n > best->n && piece.bottom - piece.top <= 45) *best = piece;
    }
    return best->n >= 150;
}

/* The end of the barrel, in the PlayStation's picture. 0: it is empty. */
static int find_tip(int *right) {
    const Sprite *s = &gun.s;
    int sum = 0, n = 0, x, y;
    for (x = s->w - 1; x >= 0 && !n; x--)
        for (y = 0; y < s->h; y++)
            if (s->px[y * s->w + x]) {
                sum += y;
                n++;
            }
    if (!n) return 0;
    gun.tip = sum / n;
    *right = x + 1;
    return 1;
}

static int put_gun_at(const Piece *p, const uint8_t *screen) {
    int sum = 0, n = 0, x, y, right;
    for (y = p->top; y <= p->bottom; y++)
        for (x = p->right - 2; x <= p->right; x++)
            if (is_yellow(screen[y * SCREEN_W + x])) {
                sum += y;
                n++;
            }
    gun.y = (sum + n / 2) / n;
    if (!find_tip(&right)) return 0;
    gun.left = p->right - right - 8;
    return 1;
}

#define LETTERS_FROM 13 /* from the panel's left edge: its frame, empty, then the menu's words */
#define LETTERS_TO   40

/* The words' first letters wherever the pointer is not, for where it will be: colour + 1. */
static uint16_t words[SCREEN_H][LETTERS_TO];

static void remember_words(const Pause *p, const uint8_t *screen, int top, int bottom) {
    static int left, menu_top;
    int x, y;
    if (left != p->left || menu_top != p->top) memset(words, 0, sizeof words);
    left = p->left;
    menu_top = p->top;
    for (y = p->top; y <= p->bottom && y < SCREEN_H; y++)
        for (x = LETTERS_FROM; x < LETTERS_TO && (y < top || y > bottom); x++)
            words[y][x] = (uint16_t)(screen[y * SCREEN_W + p->left + x] + 1);
}

/* What the panel looks like at x, y without the pointer. empty: a row that has no words. */
static uint8_t panel_at(const Pause *p, const uint8_t *screen, int x, int y, int empty) {
    const uint8_t *line = screen + y * SCREEN_W + p->left, *plain = screen + empty * SCREEN_W + p->left;
    const int in = x - p->left, down = y - p->top, up = p->bottom - y;
    if (in < LETTERS_FROM) { /* its frame meets at an angle */
        const int corner = (down < 9 && in >= down) || (up < 9 && in >= up);
        return corner ? line[in + 60] : plain[in];
    }
    if (down < 10 || up < 10) return line[in + 60];
    return words[y][in] ? (uint8_t)(words[y][in] - 1) : plain[LETTERS_FROM];
}

int pause_take_pointer(const Pause *p, const uint8_t *screen, uint8_t *px, uint8_t *covered) {
    Piece piece;
    int x, y, empty;
    gun.s = sprites_named("pt", 0);
    if (!gun.s.px || p->right < 0 || !find_pointer(p, screen, &piece) || !put_gun_at(&piece, screen)) return 0;
    piece.left = piece.left < 3 ? 0 : piece.left - 3;
    piece.right += 2;
    piece.top = piece.top < 3 ? 0 : piece.top - 3;
    piece.bottom = piece.bottom > SCREEN_H - 4 ? SCREEN_H - 1 : piece.bottom + 3;
    empty = p->top + 29; /* between two lines of the menu */
    if (empty >= piece.top && empty <= piece.bottom) empty = p->top + 78;
    remember_words(p, screen, piece.top, piece.bottom);
    for (y = piece.top; y <= piece.bottom; y++)
        for (x = piece.left; x <= piece.right; x++) {
            const int to = y * drawing.w + x + (drawing.w - SCREEN_W) / 2;
            if (!pause_in_menu(p, x, y, 0)) {
                covered[to] = 0;
                px[to] = wide.px[to];
            } else if (x - p->left < LETTERS_TO)
                px[to] = panel_at(p, screen, x, y, empty);
        }
    return 1;
}

#define ROWS_PER_LINE ((float)CONSOLE_H / SCREEN_H)

/* One pixel of the gun on `was`. from: its row in the picture. */
static uint32_t gun_over(uint32_t was, int x, float from) {
    const float rows = ROWS_PER_LINE, end = from + rows;
    const Sprite *s = &gun.s;
    float all = 0, sum[3] = {0};
    uint32_t rgb = 0xff000000u;
    int row, k;
    for (row = from < 0 ? 0 : (int)from; row < s->h && (float)row < end; row++) {
        const float top = (float)row > from ? (float)row : from,
                    bottom = (float)(row + 1) < end ? (float)(row + 1) : end;
        const int c = s->px[row * s->w + x];
        if (bottom <= top || !c) continue;
        all += bottom - top;
        for (k = 0; k < 3; k++) sum[k] += (bottom - top) * (float)s->palette[3 * c + k];
    }
    if (all <= 0) return was;
    for (k = 0; k < 3; k++) {
        const int shift = 16 - 8 * k;
        const float rest = rows > all ? rows - all : 0;
        rgb |= (uint32_t)((sum[k] + rest * (float)(was >> shift & 255)) / (all > rows ? all : rows)) << shift;
    }
    return rgb;
}

void pause_put_pointer(uint32_t *out) {
    int x, y;
    for (y = 0; y < SCREEN_H; y++) {
        const float row = (float)(y - gun.y) * ROWS_PER_LINE + (float)gun.tip - 0.1f;
        for (x = 0; x < gun.s.w; x++) {
            const int X = gun.left + x + (drawing.w - SCREEN_W) / 2;
            uint32_t *o = out + y * drawing.w + X;
            if (X >= 0 && X < drawing.w) *o = gun_over(*o, x, row);
        }
    }
}

/* ------------------------------------------------------------------ the panel's colours: purple instead of green */
static uint32_t purple(uint32_t was, int inside) {
    static const int glass[3] = {52, 24, 82};
    const int r = (int)(was >> 16 & 255), g = (int)(was >> 8 & 255), b = (int)(was & 255);
    const int white = b < 26    ? 0
                      : b > 214 ? 256
                                : (b - 26) * 256 / 188; /* its words are white, on green without blue */
    const int is_pointer = r > 90 && b<60, is_green = g> r + 3 && g > b + 3;
    uint32_t rgb = 0xff000000u;
    int k;
    if (is_pointer || (!inside && !is_green && r + g + b > 40)) return was;
    for (k = 0; k < 3; k++) {
        const int word = (glass[k] * (256 - white) + 222 * white) / 256, light = glass[k] * g / 54;
        const int c = inside && (g <= 64 || r > 60) ? word : light;
        rgb |= (uint32_t)(c > 255 ? 255 : c) << (16 - 8 * k);
    }
    return rgb;
}

void pause_paint_panel(const Pause *p, uint32_t *out) {
    int x, y;
    if (p->right <= 0) return;
    for (y = p->top; y <= p->bottom; y++)
        for (x = p->left; x <= p->right; x++) {
            const int inside = x > p->left + 7 && x < p->right - 7 && y > p->top + 8 && y < p->bottom - 8;
            uint32_t *o = out + y * drawing.w + x + (drawing.w - SCREEN_W) / 2;
            if (ON_SCREEN(x, y)) *o = purple(*o, inside);
        }
}

/* ------------------------------------------------------------------ in a mini-game */
static int is_panel(const PauseDrawn *d, int x, int y) {
    return x >= d->x && x < d->x + PANEL_W && y >= d->y && y < d->y + PANEL_H;
}

/* What the pointer is over. */
static uint8_t below_gun(const PauseDrawn *d, int x, int y) {
    return is_panel(d, x, y) ? d->panel[(y - d->y) * PANEL_W + x - d->x] : d->behind[y * SCREEN_W + x];
}

static int is_gun(const PauseDrawn *d, const uint8_t *screen, int x, int y) {
    return x >= d->gun_x && x < d->gun_x + d->gun_w && y >= d->gun_y && y < d->gun_y + d->gun_h && ON_SCREEN(x, y) &&
           screen[y * SCREEN_W + x] != below_gun(d, x, y);
}

static int is_on_screen(const PauseDrawn *d, const uint8_t *screen) {
    int i, same = 0;
    for (i = 0; i < PANEL_W * PANEL_H; i++)
        same += screen[(d->y + i / PANEL_W) * SCREEN_W + d->x + i % PANEL_W] == d->panel[i];
    return same > PANEL_W * PANEL_H * 8 / 10; /* the pointer is over some of it */
}

static void put_console_gun(uint32_t *out, const PauseDrawn *d, const uint8_t *screen) {
    int top = 0, low = -1, end, right, x, y, row, middle;
    for (end = d->gun_x + d->gun_w - 1; end >= d->gun_x && low < 0; end--) /* of the DOS version's barrel */
        for (y = d->gun_y; y < d->gun_y + d->gun_h; y++)
            if (is_gun(d, screen, end, y)) {
                if (low < 0) top = y;
                low = y;
            }
    if (low < 0) return;
    if (!find_tip(&right)) return;
    middle = (top + low + 1) * ENH_PER_DOS_LINE / 2;
    for (y = 0; y < gun.s.h; y++)
        for (x = 0; x < gun.s.w; x++) {
            const int c = gun.s.px[y * gun.s.w + x], X = end + 1 - right - 8 + x;
            const int Y = middle + (y - gun.tip) * ENH_PER_CONSOLE_LINE - ENH_PER_CONSOLE_LINE / 2;
            for (row = Y; c && row < Y + ENH_PER_CONSOLE_LINE; row++)
                if (X >= 0 && X < ENH_W && row >= 0 && row < ENH_H)
                    out[row * ENH_W + X] = canvas_colour(gun.s.palette, c);
        }
}

int pause_picture(uint32_t *out, const uint8_t *screen) {
    const PauseDrawn *d = &pause_drawn;
    static uint32_t race[SCREEN_PIXELS];
    const Canvas canvas = {out, ENH_W, ENH_PER_DOS_LINE, screen, palette_now};
    int at, in_race;
    if (!d->there || !enhance_use[USE_PICTURES] || !is_on_screen(d, screen)) return 0;
    enhance_what = "pause";
    gun.s = sprites_named("pt", 0);
    read_palette();
    in_race = race_paused(race);
    for (at = 0; at < SCREEN_PIXELS; at++) {
        const int x = at % SCREEN_W, y = at / SCREEN_W, u = x - d->x, v = y - d->y;
        const int inside = u > 7 && u < PANEL_W - 8 && v > 8 && v < PANEL_H - 9, gun_here = is_gun(d, screen, x, y);
        uint32_t rgb = palette_now[gun_here && gun.s.px ? below_gun(d, x, y) : screen[at]];
        if (is_panel(d, x, y) && !(gun_here && !gun.s.px)) rgb = purple(rgb, inside);
        if (in_race && !is_panel(d, x, y) && !(gun_here && !gun.s.px)) rgb = race[at];
        canvas_put(&canvas, at, rgb);
    }
    if (gun.s.px) put_console_gun(out, d, screen);
    return 1;
}
