/* Online Play, on the main menu where the game had its options (those are in our own menu now). The game's
 * own Network Play was for IPX, which no machine has today. Drawn with the game's backdrop, its lettering and
 * its sounds, from inside the game. */
#include <stdio.h>
#include <string.h>
#include "cpu.h"
#include "input.h"
#include "net.h"
#include "online_ui.h"
#include "recomp_sj.h"
#include "rt.h"
#include "sound.h"
#define FN(f, back)      \
    do {                 \
        PUSH32(G(back)); \
        f();             \
    } while (0)
char online_name[16] = "PLAYER", online_address[64];
int online_people = 1, online_leave, online_forward = 1;

#define BACKDROP RD32(G(0x1521a8u))
#define FONT     RD32(G(0x138edcu))
#define BUFFER   RD32(G(0x138704u)) /* where screens are put together */

enum {
    GOLD,
    DIM,
    RED,
    YELLOW,
    GREEN,
    CYAN,
    NCOLOUR
}; /* the lettering's 16 shades, in other colours: palette 0x80, and 16 n, which the backdrop leaves free */

#define SHADE(colour) ((colour) ? 16 * (colour) : 0x80)

static uint32_t glyph(int c) { /* the lettering has A to Z and 0 to 9 */
    int i = c >= 'A' && c <= 'Z'   ? c - 'A'
            : c >= 'a' && c <= 'z' ? c - 'a'
            : c >= '0' && c <= '9' ? c - '0' + 26
                                   : -1;
    return i < 0 ? 0 : RD32(RD32(FONT + 0x10) + 4 * (uint32_t)i);
}

static int advance(int c) {
    uint32_t g = glyph(c);
    return g ? (int)RD32(g + 0x1c) + 2 : c == ' ' ? 7 : c == '.' || c == ':' || c == '!' ? 5 : 8;
}

static int width(const char *s) {
    int w = 0;
    for (; *s; s++) w += advance(*s);
    return w;
}

static void dot(int x, int y, int w, int h, int colour) {
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            if (x + i >= 0 && x + i < 320 && y + j >= 0 && y + j < 200)
                WR8(BUFFER + (uint32_t)((y + j) * 320 + x + i), (uint8_t)(SHADE(colour) + (j * 2 < h ? 13 : 10)));
}

static void write_at(int x, int y, int colour, const char *s) {
    int x0 = x, i, j;
    for (; *s; s++) {
        uint32_t g = glyph(*s);
        if (g) {
            Cpu keep = cpu;
            R(0) = g;
            R(2) = (uint32_t)x + RD32(g + 0x14);
            R(3) = (uint32_t)y + 10 + RD32(g + 0x18);
            FN(F_00026918, 0x28ba0);
            cpu = keep;
        } else if (*s == '.')
            dot(x + 1, y + 7, 2, 2, GOLD);
        else if (*s == ':') {
            dot(x + 1, y + 2, 2, 2, GOLD);
            dot(x + 1, y + 6, 2, 2, GOLD);
        } else if (*s == '-' || *s == '_')
            dot(x + 1, y + (*s == '-' ? 4 : 8), 5, 2, GOLD);
        else if (*s == '!') {
            dot(x + 1, y, 2, 5, GOLD);
            dot(x + 1, y + 7, 2, 2, GOLD);
        } else if (*s == '/')
            for (i = 0; i < 4; i++) dot(x + 4 - i, y + 1 + 2 * i, 2, 2, GOLD);
        else if (*s == '<')
            for (i = 0; i < 4; i++) {
                dot(x + 3 - i, y + 1 + i, 2, 1, GOLD);
                dot(x + 3 - i, y + 7 - i, 2, 1, GOLD);
            }
        else if (*s == '>')
            for (i = 0; i < 4; i++) {
                dot(x + i, y + 1 + i, 2, 1, GOLD);
                dot(x + i, y + 7 - i, 2, 1, GOLD);
            }
        x += advance(*s);
    }
    if (colour)
        for (j = y - 2; j < y + 14; j++)
            for (i = x0 - 1; i < x + 1; i++)
                if (i >= 0 && i < 320 && j >= 0 && j < 200) {
                    uint32_t a = BUFFER + (uint32_t)(j * 320 + i);
                    uint8_t v = RD8(a);
                    if (v >= 0x80 && v < 0x90) WR8(a, v - 0x80u + SHADE(colour));
                }
}

static void centre(int y, int colour, const char *s) { write_at((320 - width(s)) / 2, y, colour, s); }

static void palette(void) {
    static const int mix[NCOLOUR][3] = {{256, 256, 256}, {120, 90, 190}, {256, 110, 90},
                                        {256, 256, 256}, {110, 256, 90}, {90, 262, 238}};
    int c, i, k;
    R(0) = RD32(BACKDROP + 4);
    R(2) = 0;
    R(3) = 0x100;
    FN(F_00028554, 0x4af8d);
    R(0) = RD32(RD32(RD32(FONT + 0x10)) + 4);
    R(2) = 0x80;
    R(3) = 0x10;
    FN(F_00028554, 0x4afa9);
    for (c = 1; c < NCOLOUR; c++)
        for (i = 0; i < 16; i++) {
            const uint8_t *g = vga_dac + (0x80 + i) * 3;
            int light = (g[0] * 2 + g[1] * 3 + g[2]) / 6;
            for (k = 0; k < 3; k++) {
                int v = (c == GREEN || c == CYAN ? light : g[k]) * mix[c][k] / 256;
                if (c == CYAN && k == 0) v = light * 95 / 256;
                if (c == RED && k == 2) v = light / 4;
                if (c == DIM) v = light * (k == 0 ? 200 : k == 1 ? 175 : 330) / 256 + 6;
                vga_dac[(SHADE(c) + i) * 3 + k] = (uint8_t)(v > 63 ? 63 : v);
            }
        }
}

static void backdrop(void) {
    R(0) = BACKDROP;
    R(2) = R(3) = 0;
    FN(F_0002718c, 0x4afb7);
}

static void show(void) { /* and the next frame */
    uint64_t t = clock_now() + FRAME_US;
    R(0) = RD32(G(0xb4fb0u));
    R(2) = BUFFER;
    R(3) = 0xfa00;
    FN(F_0008d728, 0x4affe);
    while (clock_now() < t) rt_wait_loop();
}

static void noise(int n) {
    R(0) = (uint32_t)n;
    R(2) = 1;
    FN(F_00019bc4, 0x1d663);
} /* the main menu's: 0x16 move, 0x17 choose */

enum { B_UP = 1, B_DOWN = 2, B_LEFT = 4, B_RIGHT = 8, B_YES = 16, B_NO = 32 };

static uint32_t held = ~0u;

static int buttons(int *who) { /* newly pressed, by anybody */
    uint32_t now = 0, new_;
    int d;
    FN(F_0001867e, 0x1d54c);
    FN(F_000181e4, 0x1d551);
    if (who) *who = 0;
    for (d = 1; d <= 7; d++) {
        uint32_t v, b = 0;
        if (d == 5) continue;
        R(0) = (uint32_t)d;
        FN(F_000187b6, 0x229c4);
        v = R(0);
        if (v & 1) b |= B_UP;
        if (v & 2) b |= B_DOWN;
        if (v & 4) b |= B_LEFT;
        if (v & 8) b |= B_RIGHT;
        if (v & (d <= 4 ? 0x40u : 0x70u)) b |= B_YES;
        if (v & (d <= 4 ? 0x1000000u : 0x3000000u)) b |= B_NO;
        if (who && b & ~held && !*who) *who = d;
        now |= b;
    }
    if (RD32(G(0x13888cu))) {
        now |= B_NO;
        WR32(G(0x13888cu), 0);
    } /* Esc */
    new_ = now & ~held;
    held = now;
    return (int)new_;
}

/* a list of choices; what is chosen moves *at. Returns the choice confirmed, -1 for back, -2 for nothing yet;
 * *turn: left or right */
static int choose(const char *const *item, int n, int *at, int y, int step, int *turn) {
    int b = buttons(NULL), i;
    if (turn) *turn = b & B_LEFT ? -1 : b & B_RIGHT ? 1 : 0;
    if (*at >= n) *at = n - 1;
    if (b & B_UP) {
        *at = (*at + n - 1) % n;
        noise(0x16);
    }
    if (b & B_DOWN) {
        *at = (*at + 1) % n;
        noise(0x16);
    }
    for (i = 0; i < n; i++) centre(y + i * step, i == *at ? GOLD : DIM, item[i]);
    {
        int w = width(item[*at]);
        write_at((320 - w) / 2 - 14, y + *at * step, GOLD, ">");
    }
    if (b & B_YES) {
        noise(0x17);
        return *at;
    }
    return b & B_NO ? -1 : -2;
}

static void type(const char *title, const char *hint, char *out, int max) {
    char t[80];
    int r;
    unsigned blink = 0;
    host_text_begin(out, max);
    do {
        r = host_text(t, sizeof t);
        backdrop();
        centre(16, GOLD, title);
        centre(80, YELLOW, t);
        if (r == 1 && ++blink / 20 % 2) write_at((320 + width(t)) / 2 + 1, 80, GOLD, "_");
        centre(112, DIM, hint);
        centre(170, DIM, "ENTER: OK    ESC: BACK");
        show();
    } while (r == 1);
    if (!r && t[0]) snprintf(out, (size_t)max, "%s", t);
    held = ~0u;
    while (buttons(NULL), held) show();
}

static void notice(const char *a, const char *b) {
    held = ~0u;
    for (;;) {
        backdrop();
        centre(16, GOLD, "NETWORK PLAY");
        centre(84, YELLOW, a);
        if (b) centre(100, YELLOW, b);
        centre(170, DIM, "PRESS ENTER");
        show();
        if (buttons(NULL) & (B_YES | B_NO)) break;
    }
}

static void split_notice(const char *s) { /* two lines when long */
    char a[100];
    const char *cut = s + strlen(s) / 2;
    snprintf(a, sizeof a, "%s", s);
    if (width(s) < 300) {
        notice(s, NULL);
        return;
    }
    while (*cut && *cut != ' ') cut++;
    a[cut - s] = 0;
    notice(a, *cut ? cut + 1 : NULL);
}

static const char *game_name(int g) { /* 0 = a match */
    static char t[40];
    const char *s = g ? minigame_name[g - 1] : "Match";
    int i = 0;
    for (; *s && i < 38; s++)
        if (*s != '\'') t[i++] = (char)(*s >= 'a' && *s <= 'z' ? *s - 32 : *s);
    t[i] = 0;
    return t;
}

/* the room where players meet, hosting or joining: 1 = the match begins */
static int lobby(int hosting, const char *address) {
    static const int colour[4] = {CYAN, RED, YELLOW, GREEN};
    NetOptions o;
    NetPlayer who[4];
    char line[120], where[2][90];
    int n, i, r, b;
    unsigned tick = 0;
    memset(&o, 0, sizeof o);
    o.hosting = hosting;
    o.people = online_people;
    o.delay = 1;
    o.forward = online_forward;
    o.address = address;
    o.name = online_name;
    if (!net_open(&o, rt_cfg.cd_dir)) {
        split_notice(net_text());
        net_close();
        return 0;
    }
    held = ~0u;
    for (;;) {
        r = net_waiting();
        n = net_players(who);
        backdrop();
        centre(12, GOLD, hosting ? "YOUR GAME" : "JOINING A GAME");
        for (i = 0; i < 4; i++) {
            snprintf(line, sizeof line, "%d", i + 1);
            write_at(84, 40 + i * 17, i < n ? colour[i] : DIM, line);
            if (i < n)
                write_at(108, 40 + i * 17, colour[i], who[i].name);
            else if (hosting || n)
                write_at(108, 40 + i * 17, DIM, "COMPUTER");
            if (i < n && who[i].here) write_at(108 + width(who[i].name) + 10, 40 + i * 17, DIM, "YOU");
        }
        if (hosting || n) {
            snprintf(line, sizeof line, hosting ? "< %s >" : "%s", game_name(net_game()));
            centre(107, YELLOW, line);
        }
        if (hosting) {
            const char *a = net_address(), *nl = strchr(a, '\n');
            snprintf(where[0], sizeof where[0], "%.*s", (int)(nl ? nl - a : (long)strlen(a)), a);
            snprintf(where[1], sizeof where[1], "%s", nl ? nl + 1 : "");
            centre(124, DIM, where[0]);
            centre(137, DIM, where[1]);
            if (n >= 2) {
                if (tick / 24 % 3) centre(154, GOLD, "PRESS ENTER TO START");
            } else
                centre(154, GOLD, tick / 30 % 2 ? "WAITING FOR PLAYERS" : "WAITING FOR PLAYERS.");
        } else
            centre(140, GOLD, n ? "WAITING FOR THE HOST" : net_text());
        centre(178, DIM, "ESC: BACK");
        show();
        tick++;
        if (r < 0) {
            snprintf(line, sizeof line, "%s", net_text());
            net_close();
            split_notice(line);
            return 0;
        }
        if (r > 0) {
            noise(0x17);
            return 1;
        }
        b = buttons(NULL);
        if (b & B_NO) {
            net_close();
            return 0;
        }
        if (hosting && b & (B_LEFT | B_RIGHT)) {
            minigame_online = (minigame_online + (b & B_LEFT ? 6 : 1)) % 7;
            noise(0x16);
        }
        if (hosting && b & B_YES && n >= 2) net_start();
    }
}

static int join(void) {
    int at = 0, r, n, i, going = 1, done = 0;
    net_search(1);
    held = ~0u;
    while (going) {
        NetGame g[6];
        char text[8][90];
        const char *item[8];
        n = net_games(g);
        if (n > 5) n = 5;
        backdrop();
        centre(16, GOLD, "JOIN A GAME");
        for (i = 0; i < n; i++) {
            snprintf(text[i], sizeof text[i], "%s - %d %s", g[i].name, g[i].players,
                     g[i].players == 1 ? "PLAYER" : "PLAYERS");
            item[i] = text[i];
        }
        item[n] = "TYPE A CODE";
        item[n + 1] = "BACK";
        centre(38, DIM, n ? "ON THIS NETWORK" : "LOOKING FOR GAMES ON THIS NETWORK");
        r = choose(item, n + 2, &at, 62, 18, NULL);
        show();
        if (r == -1 || r == n + 1)
            going = 0;
        else if (r >= 0 && r < n) {
            char a[64];
            snprintf(a, sizeof a, "%s", g[r].address);
            net_search(0);
            if (lobby(0, a)) return 1;
            net_search(1);
            held = ~0u;
        } else if (r == n) {
            net_search(0);
            type("TYPE A CODE", "THE HOST SEES IT ON THEIR SCREEN", online_address, sizeof online_address);
            if (online_address[0]) done = lobby(0, online_address);
            if (done) return 1;
            net_search(1);
            held = ~0u;
        }
    }
    net_search(0);
    return 0;
}

static void in_match(void) { /* Network Play during an online match: every machine draws this, anybody may answer */
    const char *item[] = {"KEEP PLAYING ONLINE", NULL, "LEAVE THE ONLINE GAME"};
    char mini[60];
    int at = 0, r, i, g = 1;
    int who = 0;
    held = ~0u;
    for (;;) {
        int b = buttons(&who);
        backdrop();
        centre(16, GOLD, "ONLINE PLAY");
        snprintf(mini, sizeof mini, "MINI-GAME: < %s >", game_name(g));
        item[1] = mini;
        for (i = 0; i < 3; i++) centre(74 + 20 * i, i == at ? GOLD : DIM, item[i]);
        if (b & (B_UP | B_DOWN)) {
            at = (at + (b & B_UP ? 2 : 1)) % 3;
            noise(0x16);
        }
        if (at == 1 && b & (B_LEFT | B_RIGHT)) {
            g = (g + (b & B_LEFT ? 4 : 0)) % 6 + 1;
            noise(0x16);
        }
        show();
        r = b & B_NO ? 0 : b & B_YES ? at : -1;
        if (r == 0) return;
        if (r == 1) {
            noise(0x17);
            minigame_wanted = g;
            return;
        }
        if (r == 2) {
            if (who && net_player_here(who - 1) && !sound_quiet) online_leave = 1;
            return;
        }
    }
}

static void ask_name(void) { type("YOUR NAME", "LETTERS AND NUMBERS", online_name, 13); }

/* The first time: or everybody would be PLAYER. */
static void ask_name_once(void) {
    static int asked;
    if (!asked++ && !strcmp(online_name, "PLAYER")) ask_name();
}

static void online_play(void) {
    static const char *const item[] = {"HOST A GAME", "JOIN A GAME", NULL, NULL, "BACK"};
    const char *it[5];
    char name[60], people[60];
    int at = 0, r, turn, start = 0;
    FN(F_0004ae14, 0x4af4f);
    palette();
    FN(F_00017e60, 0x1c74a);
    if (net_on())
        in_match();
    else {
        held = ~0u;
        while (!start) {
            {
                int j;
                for (j = 0; j < 5; j++) it[j] = item[j];
            }
            snprintf(name, sizeof name, "NAME: %s", online_name);
            snprintf(people, sizeof people, "PLAYERS AT THIS PC: %d", online_people);
            it[2] = name;
            it[3] = people;
            backdrop();
            centre(16, GOLD, "ONLINE PLAY");
            r = choose(it, 5, &at, 56, 20, &turn);
            centre(178, DIM, "UP TO FOUR PLAYERS");
            show();
            if (at == 3 && (turn || r == 3)) {
                online_people = 3 - online_people;
                if (r != 3) noise(0x16);
            }
            if (r == 0 || r == 1) ask_name_once();
            if (r == 0)
                start = lobby(1, NULL);
            else if (r == 1)
                start = join();
            else if (r == 2)
                ask_name();
            else if (r == 4 || r == -1)
                break;
            if (r == 0 || r == 1) held = ~0u;
        }
    }
    FN(F_00017e84, 0x10067);
    if (start) {
        game_restart(0);
        for (;;) show();
    } /* the match begins from the game's own beginning, on every machine */
    R(0) = RD32(G(0xb4fb0u));
    R(2) = 0;
    R(3) = 0xfa00;
    FN(F_0001d900, 0x4b019);
}

void F_0001e7b0(void) {
    online_play();
    R(0) = 0;
    RET(0);
}

void F_0004af3c(void) {
    R(0) = 0;
    RET(0);
} /* never reached: see below */

/* Somebody has chosen "Options", on the main menu or while the game is paused. Online it opens where they are. */
void options_chosen(void) {
    enum { MENU_BUTTONS = 0x70, SHOOT = 0x1000000 };

    const Cpu keep = cpu;
    const uint32_t back = last_ret;
    int device, who = 0;
    for (device = 1; device <= 7 && !who; device++) {
        if (device == 5) continue;
        R(0) = (uint32_t)device;
        FN(F_000187b6, 0x229c4);
        if (R(0) & (device <= 4 && !input_can_pause() ? 0x40u : MENU_BUTTONS | SHOOT)) who = device;
    }
    cpu = keep;
    last_ret = back;
    if (!sound_quiet && (!net_on() || (who && net_player_here(who - 1)))) options_wanted = 1;
}

/* int main_menu_input(short *at): 1 = chosen. The fourth, once Network Play, opens our menu, and the main
 * menu stays. */
int main_menu_point = -1, main_menu_at; /* the button the mouse has just gone to; the one lit. Never online:
                                           the others do not see the mouse */

void F_0001d53c(void) {
    uint32_t at = R(0);
    if (main_menu_point >= 0 && !net_on()) WR16(at, main_menu_point);
    main_menu_point = -1;
    F_0001d53c_orig();
    main_menu_at = (int16_t)RD16(at);
    if ((int16_t)R(0) != 1 || RD16(at) != 3 || RD32(G(0x13888cu))) return;
    options_chosen();
    R(0) = 0;
}
