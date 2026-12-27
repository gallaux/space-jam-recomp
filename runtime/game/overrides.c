/* Game functions replaced by hand-written C. Addresses are listed in overrides_sj.txt; the translated
 * original stays available as F_xxxxxxxx_orig. Watcom passes arguments in EAX, EDX, EBX, ECX. */
#include <stdio.h>
#include "cpu.h"
#include "rt.h"
#include "input.h"
#include "pause_options.h"
#include "sound.h"
#include "costumes.h"
#include "film.h"
#include "net.h"
#include "snap.h"
#include "recomp_sj.h"

/* int find_cd(short install_type, char *data_prefix)
 * The original polled every drive for \DISK.ID, MSCDEX and zero free bytes. All the data comes from the ISO
 * at build time, so there is no disc: report success with an empty prefix, as a full install does. */
void F_0001dc94(void) {
    WR8(R(2), 0);
    R(0) = 1;
    RET(0);
}

/* void use_menu_keys(void), void use_match_keys(void): swap the table of keys the keyboard handler looks for.
 * Original bug: a key still held during the swap is never seen released, because the new table does not know
 * it. Its action stays on: skipping a video with Enter also started "Play Game", and turbo could stick.
 * Forget held actions. */
#define ADR_ACTIONS G(0x138888u)

void F_00017e60(void) {
    F_00017e60_orig();
    WR32(ADR_ACTIONS, 0);
}

void F_00017e84(void) {
    F_00017e84_orig();
    WR32(ADR_ACTIONS, 0);
}

/* void play_movie(int number, int): what is on screen, for the presentation layer (enhance.c) */
int movie_playing = -1;
static uint32_t movie_smk;
#define SMK_PICTURES 12 /* in it: how many, and the one shown, from 0 */
#define SMK_PICTURE  0x374

void F_0001bfec(void) {
    int force = rt_cfg.test_movie;
    if (force) {
        R(0) = (uint32_t)(force - 1);
        rt_cfg.test_movie = 0;
    }
    movie_playing = (int)R(0);
    movie_smk = 0;
    if (rt_cfg.verbose) fprintf(stderr, "[movie] %d\n", movie_playing);
    film_starts(movie_playing);
    F_0001bfec_orig();
    film_ends();
    pads_forget_held();
    if (rt_cfg.verbose) fprintf(stderr, "[movie] %d ended\n", movie_playing);
    movie_playing = -1;
}

/* Gravis GrIP driver: start, read pad (device number 1 to 4 in AX) */
void F_00018884(void) {
    pads_start();
    RET(0);
}

/* The main menu and the options only ask device 1: let every pad steer them. (Team and player selection ask
 * each device.) */
static int single_player_screen(uint32_t caller) {
    static const uint32_t from[] = {0x1d565, 0x1ee77, 0x1f620, 0x202df, 0x21537, 0x22237};
    int i;
    for (i = 0; i < 6; i++)
        if (caller == G(from[i])) return 1;
    return 0;
}

static int any_pad;
PadPicture pad_picture[PAD_PICTURES];

void overrides_init(void) {
    film_init();
    snap_region(&movie_playing, sizeof movie_playing);
    snap_region(&movie_smk, sizeof movie_smk);
    snap_region(&any_pad, sizeof any_pad);
    snap_region(pad_picture, sizeof pad_picture);
    pause_options_init();
}

void F_000189f4(void) {
    int d = (int16_t)W(0), i;
    uint32_t v = pads_read(d);
    if (d == 1 && any_pad)
        for (i = 2; i <= NPADS; i++)
            if (!(pads_keyed() >> (i - 1) & 1)) v |= pads_read(i); /* keyboard players have the arrows there */
    R(0) = v;
    RET(0);
}

/* uint32 read_device(short device): 1-4 pads, 5 joystick, 6 and 7 keyboard halves */
static int keyboards_now(void);

void F_000187b6(void) {
    uint32_t from = RD32(R(4));
    any_pad = single_player_screen(from);
    if (from == G(0x7bcf1u) || from == G(0x62396u)) { /* Select Team, player selection */
        uint32_t t = RD32(G(0x1529f4u));
        int later = t && RD32(t - 4) ==
                             G(0x5d155u); /* the tournament's record, on the stack of its loop: between two games */
        if (later || from == G(0x7bcf1u) || (int16_t)RD16(G(0x155b14u)) != 1)
            input_back_polled(later); /* with everybody chosen it starts the match */
    }
    if (any_pad) input_menu_polled();
    {
        int d = (int16_t)W(0), nobody = !any_pad && !input_can_pause() && d >= 6 && d - 6 >= keyboards_now();
        F_000187b6_orig();
        if (nobody) R(0) &= ~0xfu; /* a keyboard half beyond the four players joins no team */
    }
    any_pad = 0;
}

/* int SmackWait(Smack *) : 0 = time for the next picture. Remember the video, so that the presentation layer
 * knows where it is. */
void F_00029d00(void) {
    movie_smk = RD32(R(4) + 4);
    F_00029d00_orig();
    if (film_holds(RD32(movie_smk + SMK_PICTURE), RD32(movie_smk + SMK_PICTURES))) R(0) = 1;
}

int movie_frame(void) { return movie_playing >= 0 && movie_smk ? (int)RD32(movie_smk + SMK_PICTURE) : -1; }

void movie_debug(void) {
    uint32_t a;
    if (movie_playing < 0 || !movie_smk) return;
    a = RD32(movie_smk + 0x424);
    a = a < 7 ? RD32(movie_smk + 0x408 + 4 * a) : 0;
    fprintf(stderr,
            "[movie] t=%.2f s frame %d of %d, ms clock %u, ticks %u; sound: bytes/s %u played %u queued %u "
            "since %u left %u buf %u want %u\n",
            clock_now() / 1e6, movie_frame(), RD32(movie_smk + SMK_PICTURES), RD32(G(0x11096cu)), RD32(G(0x110968u)),
            a ? RD32(a + 0x14) : 0, a ? RD32(a + 0x5c) : 0, a ? RD32(a + 0x74) : 0, a ? RD32(a + 0x78) : 0,
            a ? RD32(a + 0x10) : 0, a ? RD32(a + 0x40) : 0, a ? RD32(a + 0x20) >> 7 : 0);
}

/* void start_music(short track), void start_sound(int number, ...): -1 = silence everything */
void F_0001a294(void) {
    if (rt_cfg.verbose)
        fprintf(stderr, "[music] start %d at %.1f s, from %x\n", (int16_t)W(0), clock_now() / 1e6, RD32(R(4)) - G(0));
    F_0001a294_orig();
}

/* int start_sound(short number, ...): -1 = silence. Sounds flagged as speech are streamed one at a time, or
 * queued behind the one playing; tell the presentation layer when one really starts. In a B-Ball costume some
 * props of the signature dunks are missing, and their sounds are not heard: by the place in the dunk's own
 * program that starts them. */
static int prop_sound(void) {
    static const uint32_t from[] = {
        0x81d93, /* Bugs' carrot */ 0x8a62b, /* Daffy uncoils */ 0x85e4e, 0x85f58, 0x8611d, 0x8621c,
        0x862b7 /* Wile E.'s springs, his parachute */};
    uint32_t i, k;
    if (!costumes_worn()) return 0;
    for (i = 0; i < 12; i++)
        for (k = 0; k < sizeof from / sizeof *from; k++)
            if (RD32(R(4) + 4 * i) == G(from[k])) return 1;
    return 0;
}

void F_00019bd8(void) {
    int n = (int16_t)W(0), count = RD16(G(0x138eb0u)), busy = RD32(G(0x138e88u)) != 0 || RD16(G(0x138e2cu)) != 0;
    int speech = n >= 0 && n < count && RD16(RD32(G(0x138eacu)) + 2 * (uint32_t)n) & 1;
    sound_hushed = prop_sound();
    F_00019bd8_orig();
    sound_hushed = 0;
    if (n < 0)
        sound_speech(0, 0);
    else if (speech && !busy && RD32(G(0x138e88u)))
        sound_speech(count, n);
}

/* int start_anim(short set, short number, int, short *place): Select Team showed keyboard players as a
 * picture of half a keyboard, squeezed in below the pads. Give each of up to four players a controller in the
 * next colour (blue, for the PlayStation's cyan, then red, yellow, green; the art comes in several sizes),
 * evenly spaced. Online, only the match's players are there. */
static int pads_now(void) {
    int i, n = 0;
    for (i = 1; i <= 4; i++) n += (int)(RD32(G(0x138d44u)) >> i & 1);
    return n;
}

int player_number(int device) {
    int i, real = 0, extra = 0, before = 0;
    const int k = pads_keyed();
    for (i = 0; i < 4; i++)
        if (RD32(G(0x138d44u)) >> (i + 1) & 1) {
            if (k >> i & 1)
                extra += i + 1 > device;
            else {
                real++;
                before += i + 1 < device;
            }
        }
    return device >= 6 ? real + device - 6 : k >> (device - 1) & 1 ? real + 2 + extra : before;
}

static int keyboards_now(void) {
    int n = 4 - pads_now();
    return net_on() ? 0 : n > 2 ? 2 : n;
}

void F_0002d47c(void) {
    static const uint32_t at[6] = {
        0x7b9f1, 0x7ba19, 0x7ba41,
        0x7ba69, 0x7badc, 0x7baf5}; /* pads 1 to 4, the second half of the keyboard, the first (the arrow keys) */
    static const uint8_t art[4] = {3, 0, 1, 2}; /* the pictures are red, yellow, green, blue */

    static const struct {
        int first, x, y, step;
    } look[5] = {{0}, {0x10, 120, 80, 0}, {0xc, 120, 58, 56}, {8, 126, 42, 45}, {4, 130, 24, 38}};

    uint32_t from = RD32(R(4)) - G(0);
    int set = (int16_t)W(0), n = (int16_t)W(2), pads = pads_now(), kb = keyboards_now(), all = pads + kb, i;
    if (set == 0 && from >= at[0] && from <= at[5])
        for (i = 0; i < 6; i++)
            if (from == at[i]) {
                int there = i >= 4 || RD32(G(0x138d44u)) >> (i + 1) & 1, who = player_number(i < 4 ? i + 1 : 11 - i);
                if (there && who < all) {
                    W(2) = (uint16_t)(look[all].first + art[who & 3]);
                    WR16(R(1), (uint32_t)look[all].x);
                    WR16(R(1) + 2, (uint32_t)(look[all].y + who * look[all].step));
                } else
                    WR16(R(1) + 2, 230); /* nobody: below the screen */
            }
    if (set == 27 && (n == 5 || n == 6) && 6 - n < kb)
        W(2) = art[player_number(12 - n) & 3];
    else if (set == 27 && from == 0x62383 && n >= 0 && n < 4)
        W(2) = art[player_number(n + 1) & 3]; /* the player selection's corner */
    n = (int16_t)W(2);
    F_0002d47c_orig();
    for (i = 0; i < PAD_PICTURES; i++)
        if (pad_picture[i].slot == (int16_t)W(0))
            pad_picture[i].slot = -1, pad_picture[i].colour = 0; /* that place is another animation's now */
    if ((set == 0 && from >= at[0] && from <= at[5] && n >= 4 && n < 0x14) ||
        (set == 27 && from == 0x62383 && n >= 0 && n < 4))
        for (i = 0; i < PAD_PICTURES; i++)
            if (!pad_picture[i].colour) {
                pad_picture[i].slot = (int16_t)W(0);
                pad_picture[i].set = set;
                pad_picture[i].number = n;
                pad_picture[i].colour = 1 + (n + 1) % 4;
                break;
            }
}

/* Select Team moves a device: EAX what it presses, EDX its team, EBX its animation, ECX its place. Before a
 * tournament the game puts the first controller on the Tune Squad by itself. With keyboards alone that would be
 * player 3 or 4, who stand on a controller's place: player 1 it is. */
void F_0007b0dc(void) {
    const uint32_t caller = R(4) + 4;
    const int people = (int)(RD32(G(0x138d44u)) >> 1 & 15);
    if (RD32(R(4)) == G(0x7bc1du) && people && !(people & ~pads_keyed())) {
        R(2) = RD32(caller + 0x100);
        R(3) = caller + 0xbc;
        R(1) = caller + 0x28;
    }
    F_0007b0dc_orig();
}

/* Player selection, one look at the controls of device EAX. From the tournament's second game on, with
 * everybody chosen (0x155b14), only the space bar goes on, which nothing on the screen says: the button that
 * chose the players does it too. */
void F_000622c8(void) {
    int device = (int16_t)W(0), all = (int16_t)RD16(G(0x155b14u)) == 1;
    uint32_t was = RD32(G(0x155a0cu)), now;
    F_000622c8_orig();
    now = RD32(G(0x155a0cu)) & ~was;
    if (all && !RD32(G(0x151f58u)) && now & (device >= 6 ? 0x20u : device == 5 ? 0x10u : 0x1000040u))
        WR32(G(0x155a08u), 1);
}

/* The hidden courts: the match's loading asks rand() for one of seven (0x1af2d). Here the player's choice
 * answers instead. */
void F_0003f45b(void) {
    uint32_t from = RD32(R(4));
    F_0003f45b_orig();
    if (from == G(0x1af32u) && COURT(cheats_now()) >= 3) R(0) = COURT(cheats_now()) - 3;
}

void F_0001aa38(void) {
    uint32_t c = cheats_now();
    if (c >> CHEAT_COURTS & 1u && COURT(c) == 2) {
        uint32_t a = R(0);
        PUSH32(G(0x1aa38u));
        F_0003f45b_orig();
        WR32(G(0x138f14u), R(0) % 8 != 7);
        R(0) = a;
    }
    F_0001aa38_orig();
}
