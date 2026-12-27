#include <stdio.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "input.h"
#include "snap.h"
#include "net.h"

/* keys in force now: 2 players x 8 actions, dword scancodes. The game swaps this table between its menus and
 * a match */
#define ADR_BINDINGS G(0x138ca0u)

/* The DOS game supports four gamepads through a Gravis GrIP box: devices 1 to 4, beside the two keyboard
 * halves (6 and 7). This stands in for the box and its driver. */
#define ADR_PADS_PRESENT G(0x138d44u) /* bit n = pad n connected */
static InputFrame prev;
static uint8_t present, keyed;
static int menu_age = 1000; /* frames since a one-player menu asked for input */

void input_menu_polled(void) { menu_age = 0; }

static int back_age = 1000; /* frames since Select Team or the player selection did */
static int back_loses;      /* it would throw away a tournament under way */

void input_back_polled(int loses) {
    back_age = 0;
    back_loses = loses;
}

int input_can_go_back(void) { return movie_playing >= 0 || back_age >= 3 ? 0 : back_loses ? -1 : 1; }

static void set_present(uint8_t mask) {
    /* devices offered to the players: pads 1 to 4 and both keyboard halves, or only the keyboard */
    static const uint8_t with[] = {1, 2, 3, 4, 6, 7}, without[] = {6, 7, 3, 4, 6, 7};
    int i;
    present = mask;
    WR32(ADR_PADS_PRESENT, (uint32_t)mask << 1);
    for (i = 0; i < 6; i++) WR16(G(0xb4600u) + 2 * (uint32_t)i, mask ? with[i] : without[i]);
}

void pads_start(void) {
    keyed = prev.keyed;
    set_present(prev.pads);
    WR16(G(0x138d48u), 1);
}

int pads_keyed(void) { return keyed; }

static uint32_t forgotten[NPADS]; /* held since before, and not to count until let go */

void pads_forget_held(void) { memcpy(forgotten, prev.pad, sizeof forgotten); }

uint32_t pads_read(int device) {
    const int i = device - 1;
    return i >= 0 && i < NPADS && present >> i & 1 ? prev.pad[i] & ~forgotten[i] : 0;
}

/* keyboard bytes waiting for the game's interrupt handler */
static uint8_t q[256];
static unsigned qr, qw;

static void put(uint8_t b) {
    if (qw - qr < sizeof q) q[qw++ % sizeof q] = b;
}

void input_raw_init(void);

void input_init(void) {
    input_raw_init();
    snap_region(&prev, sizeof prev);
    snap_region(&present, sizeof present);
    snap_region(forgotten, sizeof forgotten);
    snap_region(&keyed, sizeof keyed);
    snap_region(&menu_age, sizeof menu_age);
    snap_region(&back_age, sizeof back_age);
    snap_region(&back_loses, sizeof back_loses);
    snap_region(q, sizeof q);
    snap_region(&qr, sizeof qr);
    snap_region(&qw, sizeof qw);
}

int host_key_peek(uint8_t *sc) {
    if (qr == qw) return 0;
    *sc = q[qr % sizeof q];
    return 1;
}

int host_key_pop(uint8_t *sc) {
    if (!host_key_peek(sc)) return 0;
    qr++;
    return 1;
}

int input_in_menu(void) { return RD32(G(0x138884u)) == 0; } /* set by use_menu_keys / use_match_keys */

int input_paused(void) { return RD32(G(0x138cecu)) != 0; }

int input_can_pause(void) { return RD16(G(0x138752u)) != 0; }

uint16_t input_binding(int player, int action) {
    return (uint16_t)RD32(ADR_BINDINGS + (uint32_t)(player * 8 + action) * 4);
}

void input_frame(const InputFrame *f) {
    int k;
    for (k = 0; k < 256; k++) {
        int now = input_get(f, k);
        if (now == input_get(&prev, k)) continue;
        if (k == PAUSE_KEY) {
            if (now) {
                static const uint8_t s[] = {0xe1, 0x1d, 0x45, 0xe1, 0x9d, 0xc5};
                int i;
                for (i = 0; i < 6; i++) put(s[i]);
            }
            continue;
        }
        if (k & 0x80) put(0xe0);
        put((uint8_t)((k & 0x7f) | (now ? 0 : 0x80)));
    }
    prev = *f;
    for (k = 0; k < NPADS; k++) forgotten[k] &= f->pad[k];
    /* Pads come and go only in videos, the main menu and the options: team and player selection count them
     * once, and a pad that drops out of a match keeps its player for when it is back. */
    if (menu_age < 1000) menu_age++;
    if (back_age < 1000) back_age++;
    if ((f->pads != present || f->keyed != keyed) && (movie_playing >= 0 || menu_age < 10)) {
        keyed = f->keyed;
        set_present(f->pads);
    }
}

static struct {
    unsigned at, len;
    uint16_t sc;
    uint32_t bits;
    int pad;
} script[512];

static unsigned script_pads, script_keyed;
static int nscript;

int input_script(const char *arg) {
    unsigned a, s, l = 6, p;
    if (sscanf(arg, "p%u:%u:%x:%u", &p, &a, &s, &l) >= 3 && p >= 1 && p <= NPADS &&
        nscript < 512) { /* pad p, state bits */
        script[nscript].at = a;
        script[nscript].bits = s;
        script[nscript].pad = (int)p;
        script[nscript++].len = l;
        return 1;
    }
    if (sscanf(arg, "pads:%x", &p) == 1) {
        script_pads = p;
        return 1;
    }
    if (sscanf(arg, "keyed:%x", &p) == 1) {
        script_keyed = p;
        return 1;
    }
    if (sscanf(arg, "%u:%x:%u", &a, &s, &l) < 2 || nscript == 512) return 0;
    script[nscript].at = a;
    script[nscript].sc = (uint16_t)s;
    script[nscript++].len = l;
    return 1;
}

void input_script_add(unsigned frame, InputFrame *f) {
    int i;
    f->pads |= (uint8_t)script_pads;
    f->keyed |= (uint8_t)script_keyed;
    for (i = 0; i < nscript; i++)
        if (frame >= script[i].at && frame < script[i].at + script[i].len) {
            if (script[i].pad)
                f->pad[script[i].pad - 1] |= script[i].bits;
            else
                input_set(f, KEY(script[i].sc));
        }
}

/* ------------------------------------------------------------------ online
 * Everybody plays on a pad of their own (devices 1 to 4). What a held button means depends on the screen, so
 * it is worked out here, inside what is rewound, the same on every machine. */
static struct {
    uint16_t ignore[NPADS];
    int mode;
    unsigned boot, settle;
    int stage;
} raw_state;

void input_raw_init(void) { snap_region(&raw_state, sizeof raw_state); }

void input_raw_reset(void) {
    memset(&raw_state, 0, sizeof raw_state);
    raw_state.mode = -1;
}

void input_from_raw(const uint16_t *raw, int players, InputFrame *f) {
    int mode = input_in_menu() | input_can_pause() << 1 | input_paused() << 2, changed = mode != raw_state.mode,
        match = input_can_pause(), p;
    memset(f, 0, sizeof *f);
    raw_state.mode = mode;
    f->pads = (uint8_t)((1 << players) - 1);
    for (p = 0; p < players; p++) {
        uint32_t v = 0;
        uint16_t r;
        raw_state.ignore[p] = changed ? raw[p] & ~15 : raw_state.ignore[p] & raw[p];
        r = raw[p] & (uint16_t)~raw_state.ignore[p];
        if (r & RAW_UP) v |= PAD_UP;
        if (r & RAW_DOWN) v |= PAD_DOWN;
        if (r & RAW_LEFT) v |= PAD_LEFT;
        if (r & RAW_RIGHT) v |= PAD_RIGHT;
        if (match) {
            if (r & RAW_PASS || (r & RAW_CONFIRM && input_paused())) v |= PAD_PASS; /* the pause menu: any button */
            if (r & RAW_SHOOT) v |= PAD_SHOOT;
            if (r & RAW_TURBO) v |= PAD_TURBO;
            if (r & RAW_SWITCH) v |= PAD_SWITCH;
            if (r & RAW_PAUSE) input_set(f, KEY(0x01));
        } else {
            if (r & RAW_CONFIRM) v |= PAD_SWITCH;
            if (r & RAW_CANCEL) v |= PAD_SHOOT | (p < 3 ? PAD_PASS : 0);
            if (r & RAW_START) input_set(f, KEY(0x1c));
        }
        f->pad[p] = v;
    }
}

int input_at_main_menu(void) { return movie_playing < 0 && menu_age < 3; }

/* The start-up, unseen: Enter now and then until the main menu, and with `players` on into Select Team. 1 =
 * there. */
int input_boot(InputFrame *f, int players) {
    memset(f, 0, sizeof *f);
    f->pads = (uint8_t)((1 << players) - 1);
    if (raw_state.stage == 0) {
        if (movie_playing >= 0 && ++raw_state.boot % 40 < 6 && raw_state.boot > 40) input_set(f, KEY(0x1c));
        if (input_at_main_menu() && ++raw_state.settle > 20) {
            if (!players) return 1;
            raw_state.stage = 1;
            raw_state.boot = 0;
            if ((minigame_wanted = MINI_OF(cheats_now()))) raw_state.boot = 6;
        }
    } else {
        if (++raw_state.boot < 6) input_set(f, KEY(0x1c));
        if (raw_state.boot > 150) return 1;
    }
    return 0;
}
