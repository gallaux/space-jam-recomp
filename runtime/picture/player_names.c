/* Online, the name of each person under the mark of their player. */
#include <string.h>
#include "enhance.h"
#include "match.h"
#include "net.h"

enum { LETTER_W = 3, LETTER_H = 5, STEP = LETTER_W + 1 };

/* Rows of three, from the top; the first pixel is the highest bit. */
static const uint16_t letters[26] = {
    025755, 065656, 034443, 065556, 074647, 074644, 034553, 055755, 072227, 011152, 055655, 044447, 057755,
    065555, 075557, 075744, 075573, 075765, 034216, 072222, 055557, 055552, 055775, 055255, 055222, 071247,
};
static const uint16_t digits[10] = {075557, 026227, 071747, 071317, 055711, 074717, 074757, 071222, 075757, 075717};

int names_on;

static struct {
    int x, y, there;
} at_player[5];

void names_begin(void) { memset(at_player, 0, sizeof at_player); }

void names_place(int player, int x, int y) {
    if (player < 1 || player > 4) return;
    at_player[player].x = x;
    at_player[player].y = y;
    at_player[player].there = 1;
}

static int shape_of(char c) {
    return c >= 'A' && c <= 'Z' ? letters[c - 'A'] : c >= '0' && c <= '9' ? digits[c - '0'] : 0;
}

static int is_ink(const char *name, int length, int x, int y) {
    if (x < 0 || y < 0 || y >= LETTER_H || x >= length * STEP || x % STEP >= LETTER_W) return 0;
    return shape_of(name[x / STEP]) >> ((LETTER_H - 1 - y) * LETTER_W + LETTER_W - 1 - x % STEP) & 1;
}

static void put(uint32_t *out, int w, int rows, int x, int y, uint32_t rgb) {
    int row;
    for (row = 0; row < rows; row++) out[(y * rows + row) * w + x] = rgb;
}

static void write_name(uint32_t *out, int w, int rows, const char *name, int x, int y, uint32_t rgb) {
    const int length = (int)strlen(name), wide_is = length * STEP - 1;
    int i, j, near_x, near_y;
    if (x > w - 2 - wide_is) x = w - 2 - wide_is;
    if (x < 2) x = 2;
    if (y > SCREEN_H - LETTER_H - 2) y = SCREEN_H - LETTER_H - 2;
    for (j = -1; j <= LETTER_H; j++)
        for (i = -1; i <= wide_is; i++) {
            int edge = 0;
            if (y + j < 0 || x + i >= w) continue;
            for (near_y = -1; near_y <= 1; near_y++)
                for (near_x = -1; near_x <= 1; near_x++) edge |= is_ink(name, length, i + near_x, j + near_y);
            if (is_ink(name, length, i, j))
                put(out, w, rows, x + i, y + j, rgb);
            else if (edge)
                put(out, w, rows, x + i, y + j, 0xff101010u);
        }
}

/* On a picture `w` wide with `rows` rows for each of the game's 200. */
void names_paint(uint32_t *out, int w, int rows) {
    NetPlayer who[4];
    const int n = names_on && net_on() ? net_players(who) : 0;
    int p;
    for (p = 1; p <= n; p++)
        if (at_player[p].there && at_player[p].x > -MARK_HALF_W && at_player[p].x < w + MARK_HALF_W)
            write_name(out, w, rows, who[p - 1].name, at_player[p].x - ((int)strlen(who[p - 1].name) * STEP - 1) / 2,
                       at_player[p].y + MARK_HALF_H + 2, rgb_of_player(p));
}
