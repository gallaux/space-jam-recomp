/* Keyboard and controllers, for the game (input.h) and for online play (RAW_ of net.h).
 *
 * The game knows two keyboard players and, in this version, four controllers. Keyboard players 3 and 4 play as
 * controllers that are not there. There are always four who can play: each controller takes the place of one of them.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rt.h"
#include "net.h"
#include "online_ui.h"
#include "app.h"

static const struct {
    SDL_Scancode sdl;
    uint16_t pc;
} keys_of_pc[] = {
    {SDL_SCANCODE_ESCAPE, 0x01},      {SDL_SCANCODE_1, 0x02},           {SDL_SCANCODE_2, 0x03},
    {SDL_SCANCODE_3, 0x04},           {SDL_SCANCODE_4, 0x05},           {SDL_SCANCODE_5, 0x06},
    {SDL_SCANCODE_6, 0x07},           {SDL_SCANCODE_7, 0x08},           {SDL_SCANCODE_8, 0x09},
    {SDL_SCANCODE_9, 0x0a},           {SDL_SCANCODE_0, 0x0b},           {SDL_SCANCODE_MINUS, 0x0c},
    {SDL_SCANCODE_EQUALS, 0x0d},      {SDL_SCANCODE_BACKSPACE, 0x0e},   {SDL_SCANCODE_TAB, 0x0f},
    {SDL_SCANCODE_Q, 0x10},           {SDL_SCANCODE_W, 0x11},           {SDL_SCANCODE_E, 0x12},
    {SDL_SCANCODE_R, 0x13},           {SDL_SCANCODE_T, 0x14},           {SDL_SCANCODE_Y, 0x15},
    {SDL_SCANCODE_U, 0x16},           {SDL_SCANCODE_I, 0x17},           {SDL_SCANCODE_O, 0x18},
    {SDL_SCANCODE_P, 0x19},           {SDL_SCANCODE_LEFTBRACKET, 0x1a}, {SDL_SCANCODE_RIGHTBRACKET, 0x1b},
    {SDL_SCANCODE_RETURN, 0x1c},      {SDL_SCANCODE_LCTRL, 0x1d},       {SDL_SCANCODE_A, 0x1e},
    {SDL_SCANCODE_S, 0x1f},           {SDL_SCANCODE_D, 0x20},           {SDL_SCANCODE_F, 0x21},
    {SDL_SCANCODE_G, 0x22},           {SDL_SCANCODE_H, 0x23},           {SDL_SCANCODE_J, 0x24},
    {SDL_SCANCODE_K, 0x25},           {SDL_SCANCODE_L, 0x26},           {SDL_SCANCODE_SEMICOLON, 0x27},
    {SDL_SCANCODE_APOSTROPHE, 0x28},  {SDL_SCANCODE_GRAVE, 0x29},       {SDL_SCANCODE_LSHIFT, 0x2a},
    {SDL_SCANCODE_BACKSLASH, 0x2b},   {SDL_SCANCODE_Z, 0x2c},           {SDL_SCANCODE_X, 0x2d},
    {SDL_SCANCODE_C, 0x2e},           {SDL_SCANCODE_V, 0x2f},           {SDL_SCANCODE_B, 0x30},
    {SDL_SCANCODE_N, 0x31},           {SDL_SCANCODE_M, 0x32},           {SDL_SCANCODE_COMMA, 0x33},
    {SDL_SCANCODE_PERIOD, 0x34},      {SDL_SCANCODE_SLASH, 0x35},       {SDL_SCANCODE_RSHIFT, 0x36},
    {SDL_SCANCODE_KP_MULTIPLY, 0x37}, {SDL_SCANCODE_LALT, 0x38},        {SDL_SCANCODE_SPACE, 0x39},
    {SDL_SCANCODE_F1, 0x3b},          {SDL_SCANCODE_F2, 0x3c},          {SDL_SCANCODE_F3, 0x3d},
    {SDL_SCANCODE_F4, 0x3e},          {SDL_SCANCODE_F5, 0x3f},          {SDL_SCANCODE_F6, 0x40},
    {SDL_SCANCODE_F7, 0x41},          {SDL_SCANCODE_F8, 0x42},          {SDL_SCANCODE_F9, 0x43},
    {SDL_SCANCODE_F10, 0x44},         {SDL_SCANCODE_KP_7, 0x47},        {SDL_SCANCODE_KP_8, 0x48},
    {SDL_SCANCODE_KP_9, 0x49},        {SDL_SCANCODE_KP_MINUS, 0x4a},    {SDL_SCANCODE_KP_4, 0x4b},
    {SDL_SCANCODE_KP_5, 0x4c},        {SDL_SCANCODE_KP_6, 0x4d},        {SDL_SCANCODE_KP_PLUS, 0x4e},
    {SDL_SCANCODE_KP_1, 0x4f},        {SDL_SCANCODE_KP_2, 0x50},        {SDL_SCANCODE_KP_3, 0x51},
    {SDL_SCANCODE_KP_0, 0x52},        {SDL_SCANCODE_KP_PERIOD, 0x53},   {SDL_SCANCODE_KP_ENTER, 0xe01c},
    {SDL_SCANCODE_RCTRL, 0xe01d},     {SDL_SCANCODE_KP_DIVIDE, 0xe035}, {SDL_SCANCODE_RALT, 0xe038},
    {SDL_SCANCODE_HOME, 0xe047},      {SDL_SCANCODE_UP, 0xe048},        {SDL_SCANCODE_PAGEUP, 0xe049},
    {SDL_SCANCODE_LEFT, 0xe04b},      {SDL_SCANCODE_RIGHT, 0xe04d},     {SDL_SCANCODE_END, 0xe04f},
    {SDL_SCANCODE_DOWN, 0xe050},      {SDL_SCANCODE_PAGEDOWN, 0xe051},  {SDL_SCANCODE_INSERT, 0xe052},
    {SDL_SCANCODE_DELETE, 0xe053},
};

#define KEYS (int)(sizeof keys_of_pc / sizeof *keys_of_pc)

static uint8_t tapped[SDL_NUM_SCANCODES];  /* pressed since the last frame, even if already released */
static uint8_t ignored[SDL_NUM_SCANCODES]; /* not for the game until it is released */
static SDL_GameController *pads[NPADS];
static int last_screen = -1;

/* What a button means depends on the screen. One still held when that changes must be released before it counts. */
static int screen_kind(void) { return input_in_menu() | input_can_pause() << 1 | input_paused() << 2; }

/* ------------------------------------------------------------------ keys */
void controls_key(SDL_Scancode key) { tapped[key] = 1; }

void controls_ignore_held(void) {
    const Uint8 *keys = SDL_GetKeyboardState(NULL);
    memcpy(ignored, keys, sizeof ignored);
    memset(tapped, 0, sizeof tapped);
    last_screen = -1;
}

int controls_has_pc_key(SDL_Scancode key) {
    int i;
    for (i = 0; i < KEYS; i++)
        if (keys_of_pc[i].sdl == key) return 1;
    return 0;
}

static int is_down(const Uint8 *keys, int key) { return (keys[key] || tapped[key]) && !ignored[key]; }

static void forget_released(const Uint8 *keys) {
    int i;
    for (i = 0; i < SDL_NUM_SCANCODES; i++) ignored[i] &= keys[i];
}

int host_key_of(int player, int action) {
    static const int more[2][NACT] = {
        /* players 3 and 4: T F G H, and the keypad */
        {SDL_SCANCODE_T, SDL_SCANCODE_H, SDL_SCANCODE_G, SDL_SCANCODE_F, SDL_SCANCODE_B, SDL_SCANCODE_N,
         SDL_SCANCODE_V, SDL_SCANCODE_C},
        {SDL_SCANCODE_KP_8, SDL_SCANCODE_KP_6, SDL_SCANCODE_KP_5, SDL_SCANCODE_KP_4, SDL_SCANCODE_KP_0,
         SDL_SCANCODE_KP_PERIOD, SDL_SCANCODE_KP_PLUS, SDL_SCANCODE_KP_MINUS}};
    static const uint16_t usual[2][NACT] = {{0xe048, 0xe04d, 0xe050, 0xe04b, 0xe01d, 0xe038, 0x36, 0x35},
                                            {0x11, 0x20, 0x2d, 0x1e, 0x17, 0x25, 0x24, 0x16}};
    static uint16_t in_match[2][NACT]; /* the game's table changes with its menus: remember the match's */
    uint16_t pc;
    int i;
    if (player >= 2) return more[player - 2][action];
    if (input_can_pause()) in_match[player][action] = input_binding(player, action);
    pc = in_match[player][action] ? in_match[player][action] : usual[player][action];
    for (i = 0; i < KEYS; i++)
        if (keys_of_pc[i].pc == pc) return keys_of_pc[i].sdl;
    return 0;
}

static int key_of(int player, int action) {
    return key_bind[player][action] ? key_bind[player][action] : host_key_of(player, action);
}

/* In a match, keys chosen in the settings stand for the ones the game has. 1 = this key is not itself any more. */
static int stands_for_another(InputFrame *in, int key, uint16_t pc) {
    int p, a, taken = 0;
    for (p = 0; p < 2; p++)
        for (a = 0; a < NACT; a++) {
            if (key_bind[p][a] == key) {
                input_set(in, KEY(input_binding(p, a)));
                taken = 1;
            } else if (key_bind[p][a] && input_binding(p, a) == pc)
                taken = 1;
        }
    return taken;
}

static int is_of_more_players(int key, int more_players) {
    int p, a;
    for (p = 2; p < 2 + more_players; p++)
        for (a = 0; a < NACT; a++)
            if (key_of(p, a) == key) return 1;
    return 0;
}

static void read_keys(InputFrame *in, const Uint8 *keys, int more_players) {
    const int match = input_can_pause() && !input_paused();
    const int alt = keys[SDL_SCANCODE_LALT] || keys[SDL_SCANCODE_RALT];
    int i;
    for (i = 0; i < KEYS; i++) {
        const int key = keys_of_pc[i].sdl;
        const int keypad = key >= SDL_SCANCODE_KP_DIVIDE && key <= SDL_SCANCODE_KP_PERIOD;
        if (!is_down(keys, key) || (alt && key == SDL_SCANCODE_RETURN)) continue;
        if (match && stands_for_another(in, key, keys_of_pc[i].pc)) continue;
        /* to the game the keypad is the arrows too: not when it is player 4's */
        if ((match || (keypad && !input_at_main_menu())) && is_of_more_players(key, more_players)) continue;
        input_set(in, KEY(keys_of_pc[i].pc));
    }
    if (keys[SDL_SCANCODE_PAUSE] || tapped[SDL_SCANCODE_PAUSE]) input_set(in, PAUSE_KEY);
}

/* Players 3 and 4, on the last controllers' places. */
static void read_more_players(InputFrame *in, const Uint8 *keys, int more_players, int screen_changed) {
    static const uint32_t in_match[NACT] = {PAD_UP,   PAD_RIGHT, PAD_DOWN,  PAD_LEFT,
                                            PAD_PASS, PAD_SHOOT, PAD_TURBO, PAD_SWITCH};
    static uint32_t held_over[2];
    const uint32_t directions = 1u << ACT_UP | 1u << ACT_RIGHT | 1u << ACT_DOWN | 1u << ACT_LEFT;
    int n, a, place = NPADS - 1;
    for (n = 0; n < more_players; n++, place--) {
        const uint32_t choose = PAD_SWITCH, cancel = PAD_SHOOT | (place < NPADS - 1 ? PAD_PASS : 0);
        const uint32_t in_menus[NACT] = {PAD_UP, PAD_RIGHT, PAD_DOWN, PAD_LEFT, choose, cancel, choose, 0};
        uint32_t held = 0;
        while (place > 0 && in->pads >> place & 1) place--;
        for (a = 0; a < NACT; a++)
            if (is_down(keys, key_of(2 + n, a))) held |= 1u << a;
        held_over[n] = screen_changed ? held & ~directions : held_over[n] & held;
        held &= ~held_over[n];
        in->pads |= (uint8_t)(1 << place);
        in->keyed |= (uint8_t)(1 << place);
        in->pad[place] = 0;
        for (a = 0; a < NACT; a++)
            if (held >> a & 1) in->pad[place] |= input_can_pause() ? in_match[a] : in_menus[a];
    }
}

/* ------------------------------------------------------------------ controllers
 * Match: A pass / steal, B shoot / jump, X switch player, Y, shoulders or triggers turbo, Start pause menu.
 * Menus: A or Start confirms, B or Back goes back. The match buttons can be changed in the settings. */
#define BIT(button) (1u << (button))
#define DPAD                                                                     \
    (BIT(SDL_CONTROLLER_BUTTON_DPAD_UP) | BIT(SDL_CONTROLLER_BUTTON_DPAD_DOWN) | \
     BIT(SDL_CONTROLLER_BUTTON_DPAD_LEFT) | BIT(SDL_CONTROLLER_BUTTON_DPAD_RIGHT))
#define STICK_REST   11000
#define TRIGGER_REST 9000

SDL_GameController *controls_pad(int player) { return pads[player]; }

void controls_plugged(int index) {
    int i;
    if (script_frames && !SDL_JoystickIsVirtual(index)) return;
    if (!SDL_IsGameController(index)) return;
    for (i = 0; i < NPADS && pads[i]; i++) continue;
    if (i == NPADS || !(pads[i] = SDL_GameControllerOpen(index))) return;
    fprintf(stderr, "player %d: %s\n", i + 1, SDL_GameControllerName(pads[i]));
}

void controls_unplugged(SDL_JoystickID id) {
    int i;
    for (i = 0; i < NPADS; i++)
        if (pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[i])) == id) {
            SDL_GameControllerClose(pads[i]);
            pads[i] = NULL;
        }
}

static uint32_t buttons_of(SDL_GameController *c) {
    uint32_t held = 0;
    int i;
    for (i = 0; i < SDL_CONTROLLER_BUTTON_MAX; i++)
        if (SDL_GameControllerGetButton(c, (SDL_GameControllerButton)i)) held |= BIT(i);
    return held;
}

enum { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8 }; /* as PAD_ and RAW_ have them */

static uint32_t directions_of(SDL_GameController *c, uint32_t held) {
    const int x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX);
    const int y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
    uint32_t to = 0;
    if (held & BIT(SDL_CONTROLLER_BUTTON_DPAD_UP)) to |= UP;
    if (held & BIT(SDL_CONTROLLER_BUTTON_DPAD_DOWN)) to |= DOWN;
    if (held & BIT(SDL_CONTROLLER_BUTTON_DPAD_LEFT)) to |= LEFT;
    if (held & BIT(SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) to |= RIGHT;
    if ((double)x * x + (double)y * y > (double)STICK_REST * STICK_REST) { /* 8 directions of 45 degrees each */
        if (abs(x) * 12 > abs(y) * 5) to |= x > 0 ? RIGHT : LEFT;
        if (abs(y) * 12 > abs(x) * 5) to |= y > 0 ? DOWN : UP;
    }
    return to;
}

/* code: as in pad_bind (settings.h) */
static int code_is_down(SDL_GameController *c, uint32_t held, int code) {
    if (code >= BIND_TRIGGER)
        return SDL_GameControllerGetAxis(c, (SDL_GameControllerAxis)(code - BIND_TRIGGER)) > TRIGGER_REST;
    return code > 0 && held & BIT(code - 1);
}

static int is_taken(int player, int code) {
    int b;
    for (b = 0; b < NBTN; b++)
        if (pad_bind[player][b] == code) return 1;
    return 0;
}

static int action_is_down(SDL_GameController *c, uint32_t held, int player, int action) {
    enum { MOST = 6 };

    static const int usual[NBTN][MOST] = {
        [BTN_PASS] = {1 + SDL_CONTROLLER_BUTTON_A},
        [BTN_SHOOT] = {1 + SDL_CONTROLLER_BUTTON_B},
        [BTN_TURBO] = {1 + SDL_CONTROLLER_BUTTON_Y, 1 + SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
                       1 + SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, BIND_TRIGGER + SDL_CONTROLLER_AXIS_TRIGGERLEFT,
                       BIND_TRIGGER + SDL_CONTROLLER_AXIS_TRIGGERRIGHT},
        [BTN_SWITCH] = {1 + SDL_CONTROLLER_BUTTON_X},
        [BTN_PAUSE] = {1 + SDL_CONTROLLER_BUTTON_START}};
    int i;
    if (pad_bind[player][action]) return code_is_down(c, held, pad_bind[player][action]);
    for (i = 0; i < MOST && usual[action][i]; i++)
        if (!is_taken(player, usual[action][i]) && code_is_down(c, held, usual[action][i])) return 1;
    return 0;
}

static void read_pads(InputFrame *in, int screen_changed) {
    static uint32_t held_over[NPADS];
    const int match = input_can_pause();
    int p;
    for (p = 0; p < NPADS; p++) {
        SDL_GameController *c = pads[p];
        uint32_t held, *to = &in->pad[p];
        if (!c) continue;
        in->pads |= (uint8_t)(1 << p);
        held = buttons_of(c);
        held_over[p] = screen_changed ? held : held_over[p] & held;
        held &= ~held_over[p] | DPAD;
        *to = directions_of(c, held);
        if (match) {
            if (action_is_down(c, held, p, BTN_PASS)) *to |= PAD_PASS;
            if (action_is_down(c, held, p, BTN_SHOOT)) *to |= PAD_SHOOT;
            if (action_is_down(c, held, p, BTN_SWITCH)) *to |= PAD_SWITCH;
            if (action_is_down(c, held, p, BTN_TURBO)) *to |= PAD_TURBO;
            if (action_is_down(c, held, p, BTN_PAUSE)) input_set(in, KEY(0x01));
            continue;
        }
        /* the game confirms with one bit and cancels with others, not quite the same for the fourth */
        if (held & BIT(SDL_CONTROLLER_BUTTON_A)) *to |= PAD_SWITCH;
        if (held & BIT(SDL_CONTROLLER_BUTTON_START)) input_set(in, KEY(0x1c));
        if (!(held & BIT(SDL_CONTROLLER_BUTTON_B))) continue;
        if (input_can_go_back()) { /* there these bits would choose a player: once, Esc */
            if (input_can_go_back() > 0) input_set(in, KEY(0x01));
            held_over[p] |= BIT(SDL_CONTROLLER_BUTTON_B);
        } else
            *to |= PAD_SHOOT | (p < NPADS - 1 ? PAD_PASS : 0);
    }
}

void controls_read(InputFrame *in, const Uint8 *keys) {
    const int screen = screen_kind(), changed = screen != last_screen;
    int i, more_players = 2;
    for (i = 0; i < NPADS; i++)
        if (pads[i] && more_players) more_players--;
    last_screen = screen;
    forget_released(keys);
    read_keys(in, keys, more_players);
    read_pads(in, changed);
    read_more_players(in, keys, more_players, changed);
    memset(tapped, 0, sizeof tapped);
}

/* Select or Guide; with something else on Select, that and Start together. */
int controls_open_menu(SDL_JoystickID id, int button) {
    SDL_GameController *c = SDL_GameControllerFromInstanceID(id);
    int p;
    if (button == SDL_CONTROLLER_BUTTON_GUIDE) return 1;
    if (button == SDL_CONTROLLER_BUTTON_BACK)
        for (p = 0; p < NPADS; p++)
            if (pads[p] && pads[p] == c && !is_taken(p, 1 + button)) return 1;
    return c && (button == SDL_CONTROLLER_BUTTON_BACK || button == SDL_CONTROLLER_BUTTON_START) &&
           SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_BACK) &&
           SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_START);
}

/* ------------------------------------------------------------------ online */
static uint16_t raw_pad(int player) {
    static const uint16_t bits[NBTN] = {[BTN_PASS] = RAW_PASS,
                                        [BTN_SHOOT] = RAW_SHOOT,
                                        [BTN_TURBO] = RAW_TURBO,
                                        [BTN_SWITCH] = RAW_SWITCH,
                                        [BTN_PAUSE] = RAW_PAUSE};
    SDL_GameController *c = pads[player];
    const uint32_t held = buttons_of(c);
    uint16_t raw = (uint16_t)directions_of(c, held);
    int b;
    for (b = 0; b < NBTN; b++)
        if (action_is_down(c, held, player, b)) raw |= bits[b];
    if (held & BIT(SDL_CONTROLLER_BUTTON_A)) raw |= RAW_CONFIRM;
    if (held & BIT(SDL_CONTROLLER_BUTTON_B)) raw |= RAW_CANCEL;
    if (held & BIT(SDL_CONTROLLER_BUTTON_START)) raw |= RAW_START;
    return raw;
}

static uint16_t raw_keys(const Uint8 *keys, int player) { /* either half of the keyboard */
    static const uint16_t bits[NACT] = {RAW_UP,   RAW_RIGHT, RAW_DOWN,  RAW_LEFT,
                                        RAW_PASS, RAW_SHOOT, RAW_TURBO, RAW_SWITCH};
    uint16_t raw = 0;
    int a;
    for (a = 0; a < NACT; a++)
        if (is_down(keys, key_of(player, a))) raw |= bits[a];
    if (player) return raw;
    if (!input_can_pause()) {
        if (is_down(keys, SDL_SCANCODE_UP)) raw |= RAW_UP;
        if (is_down(keys, SDL_SCANCODE_DOWN)) raw |= RAW_DOWN;
        if (is_down(keys, SDL_SCANCODE_LEFT)) raw |= RAW_LEFT;
        if (is_down(keys, SDL_SCANCODE_RIGHT)) raw |= RAW_RIGHT;
    }
    if (is_down(keys, SDL_SCANCODE_RETURN) && !keys[SDL_SCANCODE_LALT] && !keys[SDL_SCANCODE_RALT])
        raw |= RAW_START | RAW_CONFIRM;
    if (is_down(keys, SDL_SCANCODE_END) || is_down(keys, SDL_SCANCODE_BACKSPACE)) raw |= RAW_CANCEL;
    if (is_down(keys, SDL_SCANCODE_ESCAPE)) raw |= RAW_PAUSE | RAW_CANCEL;
    return raw;
}

/* One person here: the keyboard and any controller are all theirs. Two: each a controller, or one of them the
 * keyboard, or half of it each. */
void controls_read_online(uint16_t held[2]) {
    const Uint8 *keys = SDL_GetKeyboardState(NULL);
    int i, first = -1, second = -1;
    for (i = NPADS - 1; i >= 0; i--)
        if (pads[i]) {
            second = first;
            first = i;
        }
    forget_released(keys);
    held[0] = raw_keys(keys, 0);
    held[1] = 0;
    if (online_people < 2) {
        if (first >= 0) held[0] |= raw_pad(first);
        if (second >= 0) held[0] |= raw_pad(second);
    } else if (second >= 0) {
        held[0] |= raw_pad(first);
        held[1] = raw_pad(second);
    } else
        held[1] = first >= 0 ? raw_pad(first) : raw_keys(keys, 1);
    memset(tapped, 0, sizeof tapped);
}
