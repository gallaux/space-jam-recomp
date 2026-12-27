/* Playing a mini-game straight from the main menu. The game leaves its menu for a demo when nobody has
 * touched it for a minute (0x1c801), and comes back; that door is used here. "Play Game" (0x1ce64) then asks
 * for the teams as usual, and where it would go on to the player selection (0x5f3c4) the mini-game chosen is
 * played instead. */
#include "cpu.h"
#include "recomp_sj.h"
#include "rt.h"
#include "input.h"
#include "net.h"
#include "snap.h"
#define FN(f, back)      \
    do {                 \
        PUSH32(G(back)); \
        f();             \
    } while (0)
int minigame_wanted; /* asked for in the settings menu or, online, in Network Play */
int minigame_online;
int16_t minigame_people[2];
const char *const minigame_name[6] = {"Shoot Out",          "Hall of Hijinx",   "Space Race",
                                      "Locker Room Rumpus", "Essence Round Up", "Daffy's Quacked Caper"};
static unsigned turns; /* only one person a side can play: the next one each time */
static int playing;

void minigames_init(void) {
    snap_region(&playing, sizeof playing);
    snap_region(&minigame_wanted, sizeof minigame_wanted);
    snap_region(&turns, sizeof turns);
    snap_region(minigame_people, sizeof minigame_people);
}

void minigames_frame(void) {
    if (minigame_wanted && input_at_main_menu()) WR32(G(0x138224u), 0x7000);
}

void F_0001cd2c(void) { /* a demo */
    uint32_t r[8];
    int i;
    if (!minigame_wanted) {
        F_0001cd2c_orig();
        return;
    }
    playing = minigame_wanted;
    minigame_wanted = 0;
    for (i = 0; i < 8; i++) r[i] = R(i);
    WR32(G(0x13888cu), 0);
    FN(F_00017e84, 0x1cb32);
    WR32(G(0x151f58u), 0);
    FN(F_0001ce64, 0x1cb44);
    playing = 0;
    FN(F_0001bd5c, 0x1cb49);
    FN(F_000195fc, 0x1cb4e);
    FN(F_0001e2f8, 0x1cb53);
    WR32(G(0x13888cu), 0);
    for (i = 0; i < 8; i++) R(i) = r[i];
    RET(0);
}

static int card(void (*f)(void), uint32_t back) {
    FN(f, back);
    return (int16_t)R(0) == 1;
} /* the page that explains it: 1 = go on */

static void results(int which, int score) {
    R(0) = (uint32_t)which;
    R(2) = (uint32_t)score;
    R(3) = 0;
    FN(F_0006482c, 0x1d03c);
}

static void music(int n) {
    R(0) = (uint32_t)n;
    FN(F_0001a294, 0x1cfe1);
}

static void play(void) {
    int16_t tunes, stars;
    int score = 0, which = 0;
    R(0) = 5;
    R(2) = R(3) = 0;
    FN(F_0002e1c0, 0x6364b);
    FN(F_0001bd5c, 0x63650);
    tunes = (int16_t)RD16(G(0x13bbbcu));
    stars = (int16_t)RD16(G(0x13bbc8u));
    WR32(G(0x138744u), 0);
    switch (playing) {
    case MINI_SHOOTOUT:
        if (!card(F_0007cb88, 0x6367f)) return;
        WR32(G(0x13888cu), 0);
        FN(F_0001bd5c, 0x63692);
        FN(F_000195fc, 0x63697);
        FN(F_0001e2f8, 0x6369c);
        FN(F_00017cb4, 0x636a1);
        break;
    case MINI_HALL:
        if (!card(F_0007cbb0, 0x63701)) return;
        WR32(G(0x13888cu), 0);
        FN(F_000161c0, 0x63714);
        break;
    case MINI_RACE:
        if (!card(F_0007cbec, 0x6375c)) return;
        WR32(G(0x13888cu), 0);
        FN(F_0001bd5c, 0x6376f);
        FN(F_0001e2f8, 0x63774);
        FN(F_00017cac, 0x63779);
        break;
    case MINI_LOCKER:
        which = 3;
        if (!tunes) {
            tunes = stars;
            stars = 0;
        }
        goto locker;
    case MINI_ESSENCE:
        which = 4;
        if (!stars) {
            stars = tunes;
            tunes = 0;
        }
    locker:
        if (!card(which == 3 ? F_0007cbc4 : F_0007cbd8, which == 3 ? 0x7cd17 : 0x7cda3)) return;
        music(1);
        R(0) = (uint32_t)(which - 2);
        R(2) = (uint32_t)tunes;
        R(3) = (uint32_t)stars;
        FN(F_000734ec, 0x7cd40);
        score = (int16_t)R(0);
        break;
    case MINI_TROPHY:
        which = 7;
        if (!tunes) {
            tunes = stars;
            stars = 0;
        }
        if (!card(F_0007cb9c, 0x1cfcd)) return;
        music(3);
        R(0) = (uint32_t)tunes;
        R(2) = (uint32_t)stars;
        FN(F_00079e48, 0x1cff6);
        score = (int16_t)R(0);
        break;
    }
    if (RD32(G(0x138764u))) {
        WR32(G(0x138764u), 0);
        return;
    } /* "Abort this game" */
    if (RD32(G(0x138768u))) {
        FN(F_00010108, 0x636e6);
        R(0) = 0;
        FN(F_0001e197, 0x636ed);
    } /* "Quit Space Jam" */
    if (which) {
        music(which == 7 ? 3 : 1);
        results(which, score);
    }
    FN(F_0001bd5c, 0x636a6);
    FN(F_000195fc, 0x636ab);
    FN(F_0001e2f8, 0x636b0);
}

/* The player selection. EAX, EDX, EBX, ECX and two words on the stack: the side of each of 6 devices, 0 Tune
 * Squad, 1 Monstars. */
void F_0005f3c4(void) {
    uint32_t side[6], keep[8];
    int i, a = 0, b = 0;
    if (!playing) {
        F_0005f3c4_orig();
        return;
    }
    side[0] = R(0);
    side[1] = R(2);
    side[2] = R(3);
    side[3] = R(1);
    side[4] = RD32(R(4) + 4);
    side[5] = RD32(R(4) + 8);
    for (i = 0; i < 8; i++) keep[i] = R(i);
    for (i = 0; i < 3; i++) {
        WR16(G(0x13bbbcu) + 2 * i, 0);
        WR16(G(0x13bbc8u) + 2 * i, 0);
    }
    for (i = 0; i < 6; i++) { /* as at 0x5f470 */
        uint32_t device = RD16(G(0xb4600u) + 2 * i);
        if (side[i] == 1) {
            if (b < 3) WR16(G(0x13bbc8u) + 2 * b++, device);
        } else if (side[i] == 0 && a < 3)
            WR16(G(0x13bbbcu) + 2 * a++, device);
    }
    if (a > 1) {
        uint32_t p = G(0x13bbbcu) + 2 * (turns % (unsigned)a), d = RD16(p);
        WR16(p, RD16(G(0x13bbbcu)));
        WR16(G(0x13bbbcu), d);
    }
    if (b > 1) {
        uint32_t p = G(0x13bbc8u) + 2 * (turns % (unsigned)b), d = RD16(p);
        WR16(p, RD16(G(0x13bbc8u)));
        WR16(G(0x13bbc8u), d);
    }
    turns++;
    minigame_people[0] = (int16_t)(a > 1 || b > 1 ? RD16(G(0x13bbbcu)) : 0);
    minigame_people[1] = (int16_t)(a > 1 || b > 1 ? RD16(G(0x13bbc8u)) : 0);
    R(0) = 0;
    FN(F_000631cc, 0x1cd89);
    R(0) = 1;
    FN(F_000631cc, 0x1cd93); /* any three players a side */
    play();
    minigame_people[0] = minigame_people[1] = 0;
    for (i = 0; i < 8; i++) R(i) = keep[i];
    R(0) = 0;
    RET(8); /* "went back": to the main menu */
}
