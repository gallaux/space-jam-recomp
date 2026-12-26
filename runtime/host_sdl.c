/* The playable program: window, sound, keyboard and gamepads, on SDL2.
 * The game runs on virtual time (clock.c); host_frame() is called 60 times per virtual second and waits for the real
 * clock there. Sound is mixed on the same clock and queued; its queue length gently steers the pace. */
#include <math.h>
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "input.h"
#include "sound.h"
#include "enhance.h"
#include "sprites.h"
#include "settings.h"
#include "video.h"
#include "net.h"
#include "online_ui.h"
#include "wide.h"
#include "costumes.h"

#define TITLE "Space Jam (unofficial recompilation)"
#ifdef _WIN32
#include <direct.h>
#define make_dir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define make_dir(p) mkdir(p, 0755)
#endif
#define DPAD_MASK (15u << SDL_CONTROLLER_BUTTON_DPAD_UP)
#define NPAD NPADS

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static int gl, muted, silent, no_saturn, want_menu;
static const char *menu_test; static unsigned menu_test_at;
static SDL_AudioDeviceID dev;
static SDL_GameController *pad[NPAD];
static char base[600], save_dir[700];
static unsigned frame, stop_at;
static const char *shot_dir;
static unsigned late_frames, underruns, q_min = ~0u, q_max, crc = 2166136261u;
static double worst_ms, busy_ms;

/* ------------------------------------------------------------------ keyboard */
static const struct { SDL_Scancode s; uint16_t pc; } keymap[] = {
    {SDL_SCANCODE_ESCAPE, 0x01}, {SDL_SCANCODE_1, 0x02}, {SDL_SCANCODE_2, 0x03}, {SDL_SCANCODE_3, 0x04}, {SDL_SCANCODE_4, 0x05},
    {SDL_SCANCODE_5, 0x06}, {SDL_SCANCODE_6, 0x07}, {SDL_SCANCODE_7, 0x08}, {SDL_SCANCODE_8, 0x09}, {SDL_SCANCODE_9, 0x0a},
    {SDL_SCANCODE_0, 0x0b}, {SDL_SCANCODE_MINUS, 0x0c}, {SDL_SCANCODE_EQUALS, 0x0d}, {SDL_SCANCODE_BACKSPACE, 0x0e},
    {SDL_SCANCODE_TAB, 0x0f}, {SDL_SCANCODE_Q, 0x10}, {SDL_SCANCODE_W, 0x11}, {SDL_SCANCODE_E, 0x12}, {SDL_SCANCODE_R, 0x13},
    {SDL_SCANCODE_T, 0x14}, {SDL_SCANCODE_Y, 0x15}, {SDL_SCANCODE_U, 0x16}, {SDL_SCANCODE_I, 0x17}, {SDL_SCANCODE_O, 0x18},
    {SDL_SCANCODE_P, 0x19}, {SDL_SCANCODE_LEFTBRACKET, 0x1a}, {SDL_SCANCODE_RIGHTBRACKET, 0x1b}, {SDL_SCANCODE_RETURN, 0x1c},
    {SDL_SCANCODE_LCTRL, 0x1d}, {SDL_SCANCODE_A, 0x1e}, {SDL_SCANCODE_S, 0x1f}, {SDL_SCANCODE_D, 0x20}, {SDL_SCANCODE_F, 0x21},
    {SDL_SCANCODE_G, 0x22}, {SDL_SCANCODE_H, 0x23}, {SDL_SCANCODE_J, 0x24}, {SDL_SCANCODE_K, 0x25}, {SDL_SCANCODE_L, 0x26},
    {SDL_SCANCODE_SEMICOLON, 0x27}, {SDL_SCANCODE_APOSTROPHE, 0x28}, {SDL_SCANCODE_GRAVE, 0x29}, {SDL_SCANCODE_LSHIFT, 0x2a},
    {SDL_SCANCODE_BACKSLASH, 0x2b}, {SDL_SCANCODE_Z, 0x2c}, {SDL_SCANCODE_X, 0x2d}, {SDL_SCANCODE_C, 0x2e}, {SDL_SCANCODE_V, 0x2f},
    {SDL_SCANCODE_B, 0x30}, {SDL_SCANCODE_N, 0x31}, {SDL_SCANCODE_M, 0x32}, {SDL_SCANCODE_COMMA, 0x33}, {SDL_SCANCODE_PERIOD, 0x34},
    {SDL_SCANCODE_SLASH, 0x35}, {SDL_SCANCODE_RSHIFT, 0x36}, {SDL_SCANCODE_KP_MULTIPLY, 0x37}, {SDL_SCANCODE_LALT, 0x38},
    {SDL_SCANCODE_SPACE, 0x39}, {SDL_SCANCODE_F1, 0x3b}, {SDL_SCANCODE_F2, 0x3c}, {SDL_SCANCODE_F3, 0x3d}, {SDL_SCANCODE_F4, 0x3e},
    {SDL_SCANCODE_F5, 0x3f}, {SDL_SCANCODE_F6, 0x40}, {SDL_SCANCODE_F7, 0x41}, {SDL_SCANCODE_F8, 0x42}, {SDL_SCANCODE_F9, 0x43},
    {SDL_SCANCODE_F10, 0x44}, {SDL_SCANCODE_KP_7, 0x47}, {SDL_SCANCODE_KP_8, 0x48}, {SDL_SCANCODE_KP_9, 0x49},
    {SDL_SCANCODE_KP_MINUS, 0x4a}, {SDL_SCANCODE_KP_4, 0x4b}, {SDL_SCANCODE_KP_5, 0x4c}, {SDL_SCANCODE_KP_6, 0x4d},
    {SDL_SCANCODE_KP_PLUS, 0x4e}, {SDL_SCANCODE_KP_1, 0x4f}, {SDL_SCANCODE_KP_2, 0x50}, {SDL_SCANCODE_KP_3, 0x51},
    {SDL_SCANCODE_KP_0, 0x52}, {SDL_SCANCODE_KP_PERIOD, 0x53}, {SDL_SCANCODE_KP_ENTER, 0xe01c}, {SDL_SCANCODE_RCTRL, 0xe01d},
    {SDL_SCANCODE_KP_DIVIDE, 0xe035}, {SDL_SCANCODE_RALT, 0xe038}, {SDL_SCANCODE_HOME, 0xe047}, {SDL_SCANCODE_UP, 0xe048},
    {SDL_SCANCODE_PAGEUP, 0xe049}, {SDL_SCANCODE_LEFT, 0xe04b}, {SDL_SCANCODE_RIGHT, 0xe04d}, {SDL_SCANCODE_END, 0xe04f},
    {SDL_SCANCODE_DOWN, 0xe050}, {SDL_SCANCODE_PAGEDOWN, 0xe051}, {SDL_SCANCODE_INSERT, 0xe052}, {SDL_SCANCODE_DELETE, 0xe053},
};
static uint8_t tapped[SDL_NUM_SCANCODES];       /* pressed since the last frame, even if already released */

static uint8_t key_ignore[SDL_NUM_SCANCODES];   /* held when the menu closed: not for the game */

static uint16_t pc_of(int s) { int i; for (i = 0; i < (int)(sizeof keymap / sizeof *keymap); i++) if ((int)keymap[i].s == s) return keymap[i].pc; return 0; }
int host_key_of(int player, int action) {
    static const int more[2][NACT] = {{SDL_SCANCODE_T, SDL_SCANCODE_H, SDL_SCANCODE_G, SDL_SCANCODE_F, SDL_SCANCODE_B, SDL_SCANCODE_N, SDL_SCANCODE_V, SDL_SCANCODE_C},
        {SDL_SCANCODE_KP_8, SDL_SCANCODE_KP_6, SDL_SCANCODE_KP_5, SDL_SCANCODE_KP_4, SDL_SCANCODE_KP_0, SDL_SCANCODE_KP_PERIOD, SDL_SCANCODE_KP_PLUS, SDL_SCANCODE_KP_MINUS}};       /* players 3 and 4 are not in the game */
    static uint16_t match_keys[2][NACT];                /* the game's table changes with its menus: remember the match's */
    if (player >= 2) return more[player - 2][action];
    uint16_t pc = input_can_pause() ? match_keys[player][action] = input_binding(player, action) : match_keys[player][action]; int i;
    static const uint16_t usual[2][NACT] = {{0xe048, 0xe04d, 0xe050, 0xe04b, 0xe01d, 0xe038, 0x36, 0x35}, {0x11, 0x20, 0x2d, 0x1e, 0x17, 0x25, 0x24, 0x16}};
    if (!pc) pc = usual[player][action];
    for (i = 0; i < (int)(sizeof keymap / sizeof *keymap); i++) if (keymap[i].pc == pc) return keymap[i].s;
    return 0;
}
static int extra_people;                        /* keyboard players 3 and 4, when there are fewer than two controllers: there are always four who can play */
static int key_of(int p, int a) { return key_bind[p][a] ? key_bind[p][a] : host_key_of(p, a); }
/* They play as controllers that are not there, the last ones first */
static void key_pads(InputFrame *f, const Uint8 *k) {
    static const uint32_t in_match[NACT] = {PAD_UP, PAD_RIGHT, PAD_DOWN, PAD_LEFT, PAD_PASS, PAD_SHOOT, PAD_TURBO, PAD_SWITCH};
    static uint32_t ignore[2]; static int before = -1; int mode = input_in_menu() | input_can_pause() << 1 | input_paused() << 2, n, a, slot = 3;
    for (n = 0; n < extra_people; n++, slot--) {
        uint32_t held = 0, v = 0; while (slot > 0 && f->pads >> slot & 1) slot--;
        for (a = 0; a < NACT; a++) { int s = key_of(2 + n, a); if (!key_ignore[s] && (k[s] || tapped[s])) held |= 1u << a; }
        ignore[n] = mode != before ? held & ~15u : ignore[n] & held; held &= ~ignore[n];
        for (a = 0; a < NACT; a++) if (held >> a & 1) v |= a < 4 || input_can_pause() ? in_match[a] : a == ACT_PASS || a == ACT_TURBO ? PAD_SWITCH : a == ACT_SHOOT ? PAD_SHOOT | (slot < 3 ? PAD_PASS : 0) : 0;
        f->pads |= (uint8_t)(1 << slot); f->keyed |= (uint8_t)(1 << slot); f->pad[slot] = v;
    }
    before = mode;
}
static void key_state(InputFrame *f, const Uint8 *k) {
    int i, p, a, alt = k[SDL_SCANCODE_LALT] || k[SDL_SCANCODE_RALT], match = input_can_pause() && !input_paused();
    for (i = 0; i < (int)(sizeof keymap / sizeof *keymap); i++) {
        int s = keymap[i].s, use = 1;
        if (key_ignore[s]) { if (!k[s]) key_ignore[s] = 0; continue; }
        if (!(k[s] || tapped[s]) || (alt && s == SDL_SCANCODE_RETURN)) continue;
        /* in a match, keys chosen in the menu stand for the ones the game has */
        if (match) for (p = 0; p < 2; p++) for (a = 0; a < NACT; a++) {
            if (key_bind[p][a] == s) { input_set(f, KEY(input_binding(p, a))); use = 0; }
            else if (key_bind[p][a] && input_binding(p, a) == keymap[i].pc) use = 0;
        }
        if (use && extra_people && (match || (!input_at_main_menu() && s >= SDL_SCANCODE_KP_DIVIDE && s <= SDL_SCANCODE_KP_PERIOD))) for (p = 2; p < 2 + extra_people; p++) for (a = 0; a < NACT; a++) if (key_of(p, a) == s) use = 0;      /* players 3 and 4's: to the game the keypad is the arrows too */
        if (use) input_set(f, KEY(keymap[i].pc));
    }
    if (k[SDL_SCANCODE_PAUSE] || tapped[SDL_SCANCODE_PAUSE]) input_set(f, PAUSE_KEY);
}

/* ------------------------------------------------------------------ gamepads
 * Each one is a player of its own (input.h), besides the two halves of the keyboard.
 * Match: A pass / steal, B shoot / jump, X switch player, Y, shoulders or triggers turbo, Start pause menu.
 * Menus: A or Start confirms, B or Back goes back. The match buttons can be changed in the settings menu. */
/* test mode: "pad:FRAME:BUTTON:LENGTH" presses a button (SDL numbering) of a virtual controller, "axis:FRAME:AXIS:LENGTH:VALUE" moves a stick */
static struct { unsigned at, len; int what, value, axis, pad; } vs[256];
static int nvs, nvpad;
static SDL_Joystick *vjoy[NPAD];
static struct { unsigned at, len; int key; } vk[64]; static int nvk;    /* "key:FRAME:SDL SCANCODE:LENGTH": a real key, through the bindings */
static const Uint8 *vkeys(void) { static Uint8 k[SDL_NUM_SCANCODES]; int i; memset(k, 0, sizeof k); for (i = 0; i < nvk; i++) if (frame >= vk[i].at && frame < vk[i].at + vk[i].len) k[vk[i].key] = 1; return k; }
static int vpad_script(const char *a) {
    if (nvk < 64 && sscanf(a, "key:%u:%d:%u", &vk[nvk].at, &vk[nvk].key, &vk[nvk].len) == 3) { nvk++; return 1; }
    unsigned at, len = 6; int w, v = 1;
    if (nvs < 256 && sscanf(a, "pad:%u:%d:%u", &at, &w, &len) >= 2) vs[nvs].axis = 0;
    else if (nvs < 256 && sscanf(a, "axis:%u:%d:%u:%d", &at, &w, &len, &v) == 4) vs[nvs].axis = 1;
    else return 0;
    { const char *q = strchr(a, '@'); int n = q ? atoi(q + 1) : 1; if (n < 1 || n > NPAD) return 0; vs[nvs].pad = n - 1; if (n > nvpad) nvpad = n; }
    vs[nvs].at = at; vs[nvs].len = len; vs[nvs].what = w; vs[nvs++].value = v;
    return 1;
}
static void vpad_update(void) {
    int i, p;
    for (p = 0; p < nvpad; p++) {
        if (!vjoy[p]) continue;
        for (i = 0; i < 15; i++) SDL_JoystickSetVirtualButton(vjoy[p], i, 0);
        for (i = 0; i < 4; i++) SDL_JoystickSetVirtualAxis(vjoy[p], i, 0);
        for (i = 0; i < nvs; i++) if (vs[i].pad == p && frame >= vs[i].at && frame < vs[i].at + vs[i].len) {
            if (vs[i].axis) SDL_JoystickSetVirtualAxis(vjoy[p], vs[i].what, (Sint16)vs[i].value); else SDL_JoystickSetVirtualButton(vjoy[p], vs[i].what, 1);
        }
    }
    SDL_JoystickUpdate();
}

static void pad_added(int index) {
    int i;
    if (stop_at && !SDL_JoystickIsVirtual(index)) return;               /* scripted runs ignore real controllers */
    if (!SDL_IsGameController(index)) return;
    for (i = 0; i < NPAD; i++) if (!pad[i]) {
        if ((pad[i] = SDL_GameControllerOpen(index))) fprintf(stderr, "player %d: %s\n", i + 1, SDL_GameControllerName(pad[i]));
        return;
    }
}
static void pad_removed(SDL_JoystickID id) {
    int i;
    for (i = 0; i < NPAD; i++) if (pad[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad[i])) == id) {
        SDL_GameControllerClose(pad[i]); pad[i] = NULL;
    }
}
static int prev_mode = -1;
/* is the button of a match action down? codes: settings.h */
static int code_down(SDL_GameController *c, uint32_t now, int code) {
    return code >= BIND_TRIGGER ? SDL_GameControllerGetAxis(c, (SDL_GameControllerAxis)(code - BIND_TRIGGER)) > 9000 : code > 0 ? (int)(now >> (code - 1) & 1u) : 0;
}
static int action_down(SDL_GameController *c, uint32_t now, int p, int a) {
    static const int usual[NBTN][6] = {{1 + SDL_CONTROLLER_BUTTON_A}, {1 + SDL_CONTROLLER_BUTTON_B},
        {1 + SDL_CONTROLLER_BUTTON_Y, 1 + SDL_CONTROLLER_BUTTON_LEFTSHOULDER, 1 + SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, BIND_TRIGGER + SDL_CONTROLLER_AXIS_TRIGGERLEFT, BIND_TRIGGER + SDL_CONTROLLER_AXIS_TRIGGERRIGHT},
        {1 + SDL_CONTROLLER_BUTTON_X}, {1 + SDL_CONTROLLER_BUTTON_START}};
    int i, j;
    if (pad_bind[p][a]) return code_down(c, now, pad_bind[p][a]);
    for (i = 0; i < 6 && usual[a][i]; i++) {
        for (j = 0; j < NBTN; j++) if (pad_bind[p][j] == usual[a][i]) break;                 /* taken by another action */
        if (j == NBTN && code_down(c, now, usual[a][i])) return 1;
    }
    return 0;
}
static void read_pads(InputFrame *f) {
    /* a button still held when the screen changes must be released before it counts on the new one */
    static uint32_t ignore[NPAD];
    int mode = input_in_menu() | input_can_pause() << 1 | input_paused() << 2, changed = mode != prev_mode, match = input_can_pause();
    int p, i;
    prev_mode = mode;
#define BUTTON(b) (now >> (b) & 1u)
    for (p = 0; p < NPAD; p++) {
        SDL_GameController *c = pad[p];
        uint32_t now = 0, v = 0;
        int x, y;
        if (!c) continue;
        f->pads |= (uint8_t)(1 << p);
        for (i = 0; i < SDL_CONTROLLER_BUTTON_MAX; i++) if (SDL_GameControllerGetButton(c, i)) now |= 1u << i;
        ignore[p] = changed ? now : ignore[p] & now;
        now &= ~(ignore[p] & ~DPAD_MASK);
        if (BUTTON(SDL_CONTROLLER_BUTTON_DPAD_UP)) v |= PAD_UP;
        if (BUTTON(SDL_CONTROLLER_BUTTON_DPAD_DOWN)) v |= PAD_DOWN;
        if (BUTTON(SDL_CONTROLLER_BUTTON_DPAD_LEFT)) v |= PAD_LEFT;
        if (BUTTON(SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) v |= PAD_RIGHT;
        x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX); y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
        if ((double)x * x + (double)y * y > 11000.0 * 11000.0) {        /* 8 directions of 45 degrees each */
            if (abs(x) * 12 > abs(y) * 5) v |= x > 0 ? PAD_RIGHT : PAD_LEFT;
            if (abs(y) * 12 > abs(x) * 5) v |= y > 0 ? PAD_DOWN : PAD_UP;
        }
        if (match) {
            if (action_down(c, now, p, BTN_PASS)) v |= PAD_PASS;
            if (action_down(c, now, p, BTN_SHOOT)) v |= PAD_SHOOT;
            if (action_down(c, now, p, BTN_SWITCH)) v |= PAD_SWITCH;
            if (action_down(c, now, p, BTN_TURBO)) v |= PAD_TURBO;
            if (action_down(c, now, p, BTN_PAUSE)) input_set(f, KEY(0x01));
        } else {                                                        /* the game confirms with one bit and cancels with another, */
            if (BUTTON(SDL_CONTROLLER_BUTTON_A)) v |= PAD_SWITCH;       /* which for pad 4 are not quite those of the others */
            if (BUTTON(SDL_CONTROLLER_BUTTON_B) && input_can_go_back()) { if (input_can_go_back() > 0) input_set(f, KEY(0x01)); ignore[p] |= 1u << SDL_CONTROLLER_BUTTON_B; }      /* it would choose a player */
            else if (BUTTON(SDL_CONTROLLER_BUTTON_B)) v |= PAD_SHOOT | (p < 3 ? PAD_PASS : 0);
            if (BUTTON(SDL_CONTROLLER_BUTTON_START)) input_set(f, KEY(0x1c));
        }
        f->pad[p] = v;
    }
}

static void read_people(InputFrame *f, const Uint8 *k) {
    int p; extra_people = 2; for (p = 0; p < NPAD; p++) if (pad[p] && extra_people) extra_people--;
    key_state(f, k); read_pads(f); key_pads(f, k);
}

/* ------------------------------------------------------------------ picture */
static uint32_t view[ENH_W * ENH_H];
static int view_h, view_w = 320;                /* 200 lines, or ENH_H; WIDE_W in a wide match */
static void take_picture(void) {
    uint32_t pal[256]; int i;
    view_w = 320;
    if (enhance_loading(view)) { view_h = ENH_H; return; }
    if (gl && (view_w = wide_picture(view)) != 0) { view_h = 200; return; }
    view_w = 320;
    if (enhance_picture(view)) { view_h = ENH_H; return; }
    for (i = 0; i < 256; i++) pal[i] = 0xff000000u | (uint32_t)(vga_dac[i * 3] * 255 / 63) << 16 | (uint32_t)(vga_dac[i * 3 + 1] * 255 / 63) << 8 | (uint32_t)(vga_dac[i * 3 + 2] * 255 / 63);
    for (i = 0; i < 64000; i++) view[i] = vga_mode == 0x13 ? pal[M[VGA_BASE + i]] : 0xff000000u;
    view_h = 200;
}
static void save_shot(const uint32_t *rgba, int w, int h, const char *name) {
    char p[700]; SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom((void *)rgba, w, h, 32, w * 4, SDL_PIXELFORMAT_ABGR8888), *t = s ? SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_BGR24, 0) : NULL;
    snprintf(p, sizeof p, "%s/%s.bmp", shot_dir, name); if (t) SDL_SaveBMP(t, p);
    SDL_FreeSurface(t); SDL_FreeSurface(s);
}
static SDL_Rect place(int w, int h) {
    SDL_Rect r; int rw = setting[S_SHAPE] == 1 ? 8 : 4, rh = setting[S_SHAPE] == 1 ? 5 : 3;      /* 320 x 200 was shown at 4:3 */
    rw *= view_w; rh *= 320;
    if (setting[S_SHAPE] == 2) { r.w = w; r.h = h; } else if (w * rh > h * rw) { r.h = h; r.w = h * rw / rh; } else { r.w = w; r.h = w * rh / rw; }
    if (setting[S_WHOLE] && r.h >= 200) { int k = r.h / 200 * 200; r.w = r.w * k / r.h; r.h = k; }
    r.x = (w - r.w) / 2; r.y = (h - r.h) / 2;
    return r;
}
static SDL_Rect place_now(void) { int w, h; SDL_GL_GetDrawableSize(win, &w, &h); return place(w, h); }
static int shaded;                              /* a filter or an upscaler draws the picture */
static void draw_picture(void) {
    static uint32_t small_[320 * 240];
    const uint32_t *px = view; int w, h, x, y, k, lines = view_h; SDL_Rect r;
    SDL_GL_GetDrawableSize(win, &w, &h); r = place(w, h);
    if (shaded && view_h == ENH_H) {                                    /* filters want the picture's own lines: 240 */
        for (y = 0; y < 240; y++) for (x = 0; x < 320; x++) {
            uint32_t a = 0, b = 0, c = 0;
            for (k = 0; k < 5; k++) { uint32_t p = view[(y * 5 + k) * 320 + x]; a += p >> 16 & 255; b += p >> 8 & 255; c += p & 255; }
            small_[y * 320 + x] = 0xff000000u | a / 5 << 16 | b / 5 << 8 | c / 5;
        }
        px = small_; lines = 240;
    }
    video_draw(px, view_w, lines, r, setting[S_SCALING], shaded);
}
/* What the filter does to a picture w pixels wide, shown at r: a plain grey one tells its lines and dots, and white points where everything moves to
 * (its curve, as a polynomial of the third degree through them). */
static const Glass *glass_of(Glass *g, int *key, int w, SDL_Rect r) {
    static uint32_t px[430 * 240]; int W, H, x, y, i, j, k, n = 0, now[7]; const uint32_t *p; double A[10][12] = {{0}}, b[10], worst = 0;
    if (!shaded || !setting[S_FILTER] || w > 430) return NULL;
    SDL_GL_GetDrawableSize(win, &W, &H); now[0] = W; now[1] = H; now[2] = setting[S_FILTER]; now[3] = w; now[4] = r.x; now[5] = r.w; now[6] = r.h;
    if (!memcmp(key, now, sizeof now)) return g->from ? g : NULL;
    memcpy(key, now, sizeof now); free(g->from); free(g->light); g->from = malloc((size_t)W * (size_t)H * 4); g->light = malloc((size_t)W * (size_t)H * 4);
    if (!g->from || !g->light) { free(g->from); g->from = NULL; return NULL; }
    g->x = r.x; g->y = r.y; g->w = r.w; g->h = r.h; g->W = W; g->H = H; g->lines_w = w;
    for (i = 0; i < w * 240; i++) px[i] = 0xff000000u | GLASS_LIGHT * 0x10101u;
    for (i = 0; i < 4; i++) video_draw(px, w, 240, r, setting[S_SCALING], 1);
    p = video_read(&W, &H); memcpy(g->light, p, (size_t)W * (size_t)H * 4);
    for (i = 0; i < w * 240; i++) px[i] = 0xff000000u;
    for (y = 12; y < 236; y += 24) for (x = 13; x < w - 8; x += 24) for (j = -1; j < 2; j++) for (i = -1; i < 2; i++) px[(y + j) * w + x + i] = 0xffffffffu;
    for (i = 0; i < 4; i++) video_draw(px, w, 240, r, setting[S_SCALING], 1);
    p = video_read(&W, &H);
#define TERMS(b, x, y) do { double x_ = (x), y_ = (y); b[0] = 1; b[1] = x_; b[2] = y_; b[3] = x_ * x_; b[4] = x_ * y_; b[5] = y_ * y_; b[6] = x_ * x_ * x_; b[7] = x_ * x_ * y_; b[8] = x_ * y_ * y_; b[9] = y_ * y_ * y_; } while (0)
    for (y = 12; y < 236; y += 24) for (x = 13; x < w - 8; x += 24) {
        double sx = r.x + (x + 0.5) * r.w / w, sy = r.y + (y + 0.5) * r.h / 240, all = 0, mx = 0, my = 0, half = 11.0 * r.w / w, d; int X, Y;
        for (Y = (int)(sy - half); Y < sy + half; Y++) for (X = (int)(sx - half); X < sx + half; X++) if (X >= 0 && Y >= 0 && X < W && Y < H) { uint32_t q = p[(size_t)Y * (size_t)W + (size_t)X]; d = (double)((q & 255) + (q >> 8 & 255) + (q >> 16 & 255)) - 90; if (d > 0) { all += d; mx += d * (X + 0.5); my += d * (Y + 0.5); } }
        if (all < 2000) continue;
        mx /= all; my /= all; TERMS(b, (mx - r.x) / r.w - 0.5, (my - r.y) / r.h - 0.5); n++;
        for (i = 0; i < 10; i++) { for (j = 0; j < 10; j++) A[i][j] += b[i] * b[j]; A[i][10] += b[i] * (sx - mx); A[i][11] += b[i] * (sy - my); }
        d = fabs(sx - mx) > fabs(sy - my) ? fabs(sx - mx) : fabs(sy - my); if (d > worst) worst = d;
    }
    if (n < 40) memset(A, 0, sizeof A);
    for (i = 0; i < 10; i++) {                      /* Gauss */
        for (k = i, j = i + 1; j < 10; j++) if (fabs(A[j][i]) > fabs(A[k][i])) k = j;
        for (j = 0; j < 12; j++) { double t = A[i][j]; A[i][j] = A[k][j]; A[k][j] = t; }
        if (fabs(A[i][i]) < 1e-12) { A[i][i] = 1; A[i][10] = A[i][11] = 0; continue; }
        for (k = 0; k < 10; k++) if (k != i) { double f = A[k][i] / A[i][i]; for (j = i; j < 12; j++) A[k][j] -= f * A[i][j]; }
    }
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        double dx = 0, dy = 0; TERMS(b, (x + 0.5 - r.x) / r.w - 0.5, (y + 0.5 - r.y) / r.h - 0.5); for (i = 0; i < 10; i++) { dx += b[i] * A[i][10] / A[i][i]; dy += b[i] * A[i][11] / A[i][i]; }
        dx = dx * 16 > 32000 ? 32000 : dx * 16 < -32000 ? -32000 : dx * 16; dy = dy * 16 > 32000 ? 32000 : dy * 16 < -32000 ? -32000 : dy * 16;
        g->from[2 * ((size_t)y * (size_t)W + (size_t)x)] = (int16_t)lrint(dx); g->from[2 * ((size_t)y * (size_t)W + (size_t)x) + 1] = (int16_t)lrint(dy);
    }
    if (rt_cfg.verbose || stop_at) fprintf(stderr, "[filter] %d: %d points, moved by up to %.1f pixels\n", setting[S_FILTER], n, worst);
    return g;
}
static char online_said[200]; static unsigned said_until;
void overlay_text(uint32_t *rgba, int w, int h, const char *s);
static const Glass *said_glass;
static void message(void) { int w, h; uint32_t *p; if (frame >= said_until) return; menu_glass(said_glass); p = video_read(&w, &h); overlay_text(p, w, h, online_said); video_over(p, w, h); }
static void present(void) {
    int w, h; SDL_Rect r; char name[40];
    take_picture();
    if (gl) {
        { static Glass g; static int key[7]; if (frame < said_until) said_glass = glass_of(&g, key, view_w, place_now()); }
        draw_picture(); message();
        if (shot_dir && frame % 100 == 0) { uint32_t *p = video_read(&w, &h); snprintf(name, sizeof name, "w%05u", frame); save_shot(p, w, h, name); }
        video_swap();
        return;
    }
    if (view_h == ENH_H) for (h = 0; h < 200; h++) memmove(view + h * 320, view + (h * 6 + 3) * 320, 320 * 4);    /* no OpenGL 3.3: plain picture */
    SDL_UpdateTexture(tex, NULL, view, 320 * 4);
    SDL_GetRendererOutputSize(ren, &w, &h); r = place(w, h);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255); SDL_RenderClear(ren); SDL_RenderCopy(ren, tex, NULL, &r); SDL_RenderPresent(ren);
}

void host_apply(int s) {
    if ((s == S_FILTER || s == S_UPSCALE) && gl) {
        char p[900]; const char *f = settings_shader(), *why;
        snprintf(p, sizeof p, "%sshaders/%s", base, f ? f : ""); shaded = f != NULL;
        if ((why = video_filter(f ? p : NULL))) { menu_note(why); video_filter(NULL); shaded = 0; if (setting[S_FILTER]) setting[S_FILTER] = 0; else setting[S_UPSCALE] = 0; }
    } else if (s == S_FULLSCREEN) { SDL_SetWindowFullscreen(win, setting[s] ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); SDL_ShowCursor(!setting[s]); }
    else if (s == S_VSYNC && gl) video_vsync(setting[s]);
    else if (s >= S_PICTURES && s <= S_SPEECH) enhance_use[s - S_PICTURES] = !setting[s];
    else if (s == S_PADS) enhance_pads = setting[s];
    else if (s == S_LETTERS) letters_on = setting[s];
    else if (s == S_SHADOWS) shadows_solid = setting[s];
    else if (s == S_OUTLINES) outlines_on = setting[s];
    else if (s == S_COSTUMES) costumes_on = setting[s];
    else if (s == S_SHIPS) race_ship[0] = race_ship[1] = setting[s] ? 0 : 8;
    else if (s == S_LOADING) cheats = (cheats & ~(1u << 24)) | (uint32_t)(setting[s] != 0) << 24;
    else if (s == S_SONG) menu_song = setting[s];
    else if (s == S_WIDE) wide_on = !setting[s];
    else if (s == S_CHEAT + CHEAT_COURTS) cheats = (cheats & ~(1u << CHEAT_COURTS | 15u << 17)) | (setting[s] ? 1u << CHEAT_COURTS | (uint32_t)setting[s] << 17 : 0);
    else if (s >= S_CHEAT) cheats = (cheats & ~(1u << (s - S_CHEAT))) | (uint32_t)(setting[s] != 0) << (s - S_CHEAT);
}

/* ------------------------------------------------------------------ one frame */
static double now_ms(void) { return (double)SDL_GetPerformanceCounter() * 1000.0 / (double)SDL_GetPerformanceFrequency(); }

/* typing a name or an address on the online screens (online_ui.c) */
static char typed[80]; static int typing, typed_max;            /* typing: 1 = yes, 0 = done, -1 = given up */
void host_text_begin(const char *now, int max) {
    snprintf(typed, sizeof typed, "%s", now); typed_max = max < (int)sizeof typed ? max : (int)sizeof typed; typing = 1; SDL_StartTextInput();
    if (stop_at) typing = 0;                            /* scripted runs keep what is there */
}
int host_text(char *out, int max) { snprintf(out, (size_t)max, "%s", typed); return typing; }
static void type_in(const char *t) {
    size_t n = strlen(typed);
    for (; *t && (int)n + 1 < typed_max; t++) if (*t > 32 && *t < 127) typed[n++] = *t; else if (*t == ' ' && n) typed[n++] = ' ';
    typed[n] = 0;
}
static void end_typing(int how) { const Uint8 *k = SDL_GetKeyboardState(NULL); int i; typing = how; SDL_StopTextInput(); for (i = 0; i < SDL_NUM_SCANCODES; i++) key_ignore[i] = k[i]; settings_save(); }
static int typing_event(const SDL_Event *e) {           /* 1 = it was for the text */
    if (typing != 1) return 0;
    if (e->type == SDL_TEXTINPUT) { type_in(e->text.text); return 1; }
    if (e->type != SDL_KEYDOWN) return 0;
    switch (e->key.keysym.sym) {
    case SDLK_BACKSPACE: if (typed[0]) typed[strlen(typed) - 1] = 0; break;
    case SDLK_RETURN: case SDLK_KP_ENTER: end_typing(0); break;
    case SDLK_ESCAPE: end_typing(-1); break;
    case SDLK_v: if (e->key.keysym.mod & KMOD_CTRL) { char *c = SDL_GetClipboardText(); if (c) { type_in(c); SDL_free(c); } } break;
    default: break;
    }
    return 1;
}
static int full_screen_key(const SDL_Event *e) { return e->key.keysym.scancode == SDL_SCANCODE_F11 || (e->key.keysym.scancode == SDL_SCANCODE_RETURN && e->key.keysym.mod & KMOD_ALT); }
static void toggle_full_screen(void) { setting[S_FULLSCREEN] = !setting[S_FULLSCREEN]; host_apply(S_FULLSCREEN); settings_save(); }
/* Select or Guide; with something else on Select, that and Start together */
static int menu_buttons(SDL_JoystickID id, int b) {
    SDL_GameController *c = SDL_GameControllerFromInstanceID(id);
    int p, a; if (b == SDL_CONTROLLER_BUTTON_GUIDE) return 1;
    if (b == SDL_CONTROLLER_BUTTON_BACK) for (p = 0; p < NPAD; p++) if (pad[p] && pad[p] == c) { for (a = 0; a < NBTN && pad_bind[p][a] != 1 + b; a++) ; if (a == NBTN) return 1; }
    return c && (b == SDL_CONTROLLER_BUTTON_BACK || b == SDL_CONTROLLER_BUTTON_START) && SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_BACK) && SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_START);
}
/* the main menu by mouse: a button lights up under it, a click chooses it */
static int mouse_test[8][4], mouse_tests;           /* tests: "mouse:FRAME:X:Y:CLICK" */
static unsigned poke[8][3]; static int npoke;        /* tests: "poke:FRAME:ADDRESS:VALUE" */
static int click;                                   /* frames for which Enter is held for one */
static void main_menu_mouse(int clicked, int x, int y) {
    static const struct { short x0, x1, y0, y1; } b[4] = {{3, 104, 164, 199}, {108, 211, 164, 199}, {215, 317, 164, 199}, {278, 320, 86, 163}};
    static Glass g; static int gkey[7]; const Glass *bent; int w, h, W, H, i; float X, Y; SDL_Rect r; if (!input_at_main_menu() || net_on() || typing || click) return;
    SDL_GetWindowSize(win, &w, &h); SDL_GL_GetDrawableSize(win, &W, &H); if (w <= 0 || h <= 0) return;
    SDL_ShowCursor(1); r = place(W, H); X = (float)x * (float)W / (float)w; Y = (float)y * (float)H / (float)h; bent = glass_of(&g, gkey, view_w, r);
    if (bent && X >= 0 && Y >= 0 && X < (float)bent->W && Y < (float)bent->H) { const int16_t *f = bent->from + 2 * ((size_t)Y * (size_t)bent->W + (size_t)X); X += (float)f[0] / 16; Y += (float)f[1] / 16; }
    X = (X - (float)r.x) * 320 / (float)r.w; Y = (Y - (float)r.y) * 200 / (float)r.h;
    for (i = 0; i < 4; i++) if (X >= b[i].x0 && X < b[i].x1 && Y >= b[i].y0 && Y < b[i].y1) { if (i != main_menu_at && i != main_menu_point) host_menu_sound(0); main_menu_point = i; if (clicked) click = 4; }
}
static void events(void) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) if (!typing_event(&e)) switch (e.type) {
    case SDL_QUIT: host_exit(0); break;
    case SDL_KEYDOWN:
        if (e.key.repeat) break;
        if (full_screen_key(&e)) toggle_full_screen();
        else if (e.key.keysym.scancode == SDL_SCANCODE_F1) want_menu = gl;
        else if (e.key.keysym.scancode == SDL_SCANCODE_F12) { if (gl) { setting[S_FILTER] = (setting[S_FILTER] + 1) % settings_filters(); host_apply(S_FILTER); settings_save(); } }
        else tapped[e.key.keysym.scancode] = 1;
        break;
    case SDL_CONTROLLERBUTTONDOWN: if (menu_buttons(e.cbutton.which, e.cbutton.button)) want_menu = gl; break;
    case SDL_MOUSEMOTION: main_menu_mouse(0, e.motion.x, e.motion.y); break;
    case SDL_MOUSEBUTTONDOWN: if (e.button.button == SDL_BUTTON_LEFT) main_menu_mouse(1, e.button.x, e.button.y); break;
    case SDL_CONTROLLERDEVICEADDED: pad_added(e.cdevice.which); break;
    case SDL_CONTROLLERDEVICEREMOVED: pad_removed(e.cdevice.which); break;
    default: break;
    }
}

/* the game stands still while its settings are open */
static void draw_menu(const char *shot) {
    static uint32_t *tv; static int key[6]; int w, h, i; uint32_t *p; SDL_Rect r; const uint32_t *board;
    SDL_GL_GetDrawableSize(win, &w, &h);
    if ((board = menu_board(w, h, &r.x, &r.y, &r.w, &r.h))) {           /* its television goes through the same filter as the main menu; it stands still, so once is enough */
        int now[6]; now[0] = w; now[1] = h; now[2] = setting[S_FILTER]; now[3] = setting[S_UPSCALE]; now[4] = setting[S_SCALING]; now[5] = 1 + shaded;
        if (memcmp(key, now, sizeof key)) {
            for (i = 0; i < (shaded ? 4 : 1); i++) video_draw(board, 320, 240, r, setting[S_SCALING], shaded);      /* some filters look back at the pictures before */
            p = video_read(&w, &h); free(tv); if ((tv = malloc((size_t)w * (size_t)h * 4))) { memcpy(tv, p, (size_t)w * (size_t)h * 4); memcpy(key, now, sizeof key); }
        }
        { static Glass g; static int gkey[7]; menu_glass(glass_of(&g, gkey, 320, r)); }
        menu_television(tv);
    } else { menu_television(NULL); menu_glass(NULL); }
    draw_picture(); p = video_read(&w, &h); menu_draw(p, w, h); video_over(p, w, h);
    if (shot && shot_dir) save_shot(p, w, h, shot);
    video_swap();
}
/* the main menu's own clicks: sounds 0x16 and 0x17 of SOUND/PSELECT.SND, which are WAV files */
void host_menu_sound(int which) {
    static SDL_AudioDeviceID out; static uint8_t *pcm[2]; static Uint32 len[2]; static int tried;
    if (!tried) {
        char p[900]; FILE *f; uint32_t o[0x19]; int i; SDL_AudioSpec want; tried = 1; snprintf(p, sizeof p, "%s/SOUND/PSELECT.SND", rt_cfg.cd_dir);
        if (!(f = fopen(p, "rb"))) return;
        if (fread(o, 4, 0x19, f) == 0x19) for (i = 0; i < 2; i++) {
            uint32_t n = o[0x17 + i] - o[0x16 + i]; uint8_t *b = n < 4000000 ? malloc(n) : NULL; SDL_AudioSpec have; uint8_t *raw; Uint32 rl; SDL_AudioCVT cvt;
            if (b && !fseek(f, (long)o[0x16 + i], SEEK_SET) && fread(b, 1, n, f) == n && SDL_LoadWAV_RW(SDL_RWFromMem(b, (int)n), 1, &have, &raw, &rl)) {
                if (SDL_BuildAudioCVT(&cvt, have.format, have.channels, have.freq, AUDIO_S16SYS, 2, 44100) >= 0 && (cvt.buf = malloc(rl * (size_t)cvt.len_mult))) { memcpy(cvt.buf, raw, rl); cvt.len = (int)rl; SDL_ConvertAudio(&cvt); pcm[i] = cvt.buf; len[i] = cvt.needed ? (Uint32)cvt.len_cvt : rl; }
                SDL_FreeWAV(raw);
            }
            free(b);
        }
        fclose(f); SDL_zero(want); want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 512; if (!silent && (out = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0))) SDL_PauseAudioDevice(out, 0);
    }
    if (out && pcm[which]) { int16_t *t = malloc(len[which]); Uint32 i, v = (Uint32)settings_percent(); if (!t) return; for (i = 0; i < len[which] / 2; i++) t[i] = (int16_t)(((int16_t *)pcm[which])[i] * (int)v / 200); SDL_ClearQueuedAudio(out); SDL_QueueAudio(out, t, len[which]); free(t); }
}
static int pretend;                                 /* tests: a controller is there */
int host_has_pad(void) { int i; for (i = 0; i < NPAD; i++) if (pad[i]) return 1; return pretend; }
static unsigned menu_held(void) {
    const Uint8 *k = SDL_GetKeyboardState(NULL); unsigned v = 0; int i;
    if (k[SDL_SCANCODE_UP]) v |= MENU_UP; if (k[SDL_SCANCODE_DOWN]) v |= MENU_DOWN; if (k[SDL_SCANCODE_LEFT]) v |= MENU_LEFT; if (k[SDL_SCANCODE_RIGHT]) v |= MENU_RIGHT;
    if ((k[SDL_SCANCODE_RETURN] && !(SDL_GetModState() & KMOD_ALT)) || k[SDL_SCANCODE_SPACE] || k[SDL_SCANCODE_KP_ENTER]) v |= MENU_CONFIRM;
    if (k[SDL_SCANCODE_BACKSPACE] || k[SDL_SCANCODE_ESCAPE]) v |= MENU_BACK;
    if (k[SDL_SCANCODE_TAB] && !(SDL_GetModState() & KMOD_ALT)) v |= SDL_GetModState() & KMOD_SHIFT ? MENU_LAST : MENU_NEXT;
    for (i = 0; i < NPAD; i++) if (pad[i]) {
        SDL_GameController *c = pad[i]; int x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX), y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_UP) || y < -16384) v |= MENU_UP;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_DOWN) || y > 16384) v |= MENU_DOWN;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_LEFT) || x < -16384) v |= MENU_LEFT;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || x > 16384) v |= MENU_RIGHT;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_A)) v |= MENU_CONFIRM;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_B)) v |= MENU_BACK;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) v |= MENU_NEXT;
        if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) v |= MENU_LAST;
    }
    return v;
}
static void play_sound(int16_t *pcm, int n) {
    int i; unsigned q;
    if (!dev) return;
    q = SDL_GetQueuedAudioSize(dev) / 4;
    if (silent) memset(pcm, 0, (size_t)n * 4); else if (setting[S_VOLUME]) for (i = 0; i < 2 * n; i++) pcm[i] = (int16_t)(pcm[i] * settings_percent() / 100);
    if (q < SOUND_RATE / 5) SDL_QueueAudio(dev, pcm, (Uint32)n * 4);
}
/* ------------------------------------------------------------------ online: what the people here hold (net.h, RAW_) */
static uint16_t raw_pad(int p) {
    SDL_GameController *c = pad[p]; uint32_t now = 0; uint16_t v = 0; int i, x, y;
    if (!c) return 0;
    for (i = 0; i < SDL_CONTROLLER_BUTTON_MAX; i++) if (SDL_GameControllerGetButton(c, i)) now |= 1u << i;
    if (BUTTON(SDL_CONTROLLER_BUTTON_DPAD_UP)) v |= RAW_UP; if (BUTTON(SDL_CONTROLLER_BUTTON_DPAD_DOWN)) v |= RAW_DOWN; if (BUTTON(SDL_CONTROLLER_BUTTON_DPAD_LEFT)) v |= RAW_LEFT; if (BUTTON(SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) v |= RAW_RIGHT;
    x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX); y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
    if ((double)x * x + (double)y * y > 11000.0 * 11000.0) { if (abs(x) * 12 > abs(y) * 5) v |= x > 0 ? RAW_RIGHT : RAW_LEFT; if (abs(y) * 12 > abs(x) * 5) v |= y > 0 ? RAW_DOWN : RAW_UP; }
    if (action_down(c, now, p, BTN_PASS)) v |= RAW_PASS; if (action_down(c, now, p, BTN_SHOOT)) v |= RAW_SHOOT; if (action_down(c, now, p, BTN_TURBO)) v |= RAW_TURBO;
    if (action_down(c, now, p, BTN_SWITCH)) v |= RAW_SWITCH; if (action_down(c, now, p, BTN_PAUSE)) v |= RAW_PAUSE;
    if (BUTTON(SDL_CONTROLLER_BUTTON_A)) v |= RAW_CONFIRM; if (BUTTON(SDL_CONTROLLER_BUTTON_B)) v |= RAW_CANCEL; if (BUTTON(SDL_CONTROLLER_BUTTON_START)) v |= RAW_START;
    return v;
}
static uint16_t raw_keys(int set) {                     /* either half of the keyboard */
    static const uint16_t bit[NACT] = {RAW_UP, RAW_RIGHT, RAW_DOWN, RAW_LEFT, RAW_PASS, RAW_SHOOT, RAW_TURBO, RAW_SWITCH};
    const Uint8 *k = SDL_GetKeyboardState(NULL); uint16_t v = 0; int a, s;
#define DOWN(s) ((k[s] || tapped[s]) && !key_ignore[s])
    for (s = 0; s < SDL_NUM_SCANCODES; s++) if (key_ignore[s] && !k[s]) key_ignore[s] = 0;
    for (a = 0; a < NACT; a++) { s = key_bind[set][a] ? key_bind[set][a] : host_key_of(set, a); if (DOWN(s)) v |= bit[a]; }
    if (set) return v;
    if (!input_can_pause()) { if (DOWN(SDL_SCANCODE_UP)) v |= RAW_UP; if (DOWN(SDL_SCANCODE_DOWN)) v |= RAW_DOWN; if (DOWN(SDL_SCANCODE_LEFT)) v |= RAW_LEFT; if (DOWN(SDL_SCANCODE_RIGHT)) v |= RAW_RIGHT; }
    if (DOWN(SDL_SCANCODE_RETURN) && !k[SDL_SCANCODE_LALT] && !k[SDL_SCANCODE_RALT]) v |= RAW_START | RAW_CONFIRM; if (DOWN(SDL_SCANCODE_END) || DOWN(SDL_SCANCODE_BACKSPACE)) v |= RAW_CANCEL; if (DOWN(SDL_SCANCODE_ESCAPE)) v |= RAW_PAUSE | RAW_CANCEL;
    return v;
}
/* one person here: the keyboard and the first controller are both theirs. Two: each a controller, or one of them the keyboard */
static void raw_people(uint16_t raw[2]) {
    int i, a = -1, b = -1;
    for (i = 0; i < NPAD; i++) if (pad[i]) { if (a < 0) a = i; else if (b < 0) b = i; }
    raw[0] = raw[1] = 0;
    if (!(SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS) && !stop_at) return;
    if (online_people < 2) { raw[0] = (uint16_t)(raw_keys(0) | (a >= 0 ? raw_pad(a) : 0)); if (b >= 0) raw[0] |= raw_pad(b); }
    else if (b >= 0) { raw[0] = (uint16_t)(raw_pad(a) | raw_keys(0)); raw[1] = raw_pad(b); }
    else if (a >= 0) { raw[0] = raw_keys(0); raw[1] = raw_pad(a); }
    else { raw[0] = raw_keys(0); raw[1] = raw_keys(1); }
    memset(tapped, 0, sizeof tapped);
}
static void say(const char *t) { snprintf(online_said, sizeof online_said, "%s", t); said_until = frame + 360; fprintf(stderr, "[online] %s\n", t); }
void host_to_menu(void) { if (!net_on()) { net_search(0); net_close(); } if (!input_at_main_menu()) game_restart(1); }
static void say_who_plays(void) {                   /* a mini-game, when a team has more people than can play */
    static int before; NetPlayer p[4]; char name[2][20], t[60]; int i, n = net_on() ? net_players(p) : 0, now = minigame_people[0] | minigame_people[1] << 8;
    if (now && !before) {
        for (i = 0; i < 2; i++) { int k = minigame_people[i]; if (k < 1) snprintf(name[i], sizeof name[i], "COMPUTER"); else if (k <= n) snprintf(name[i], sizeof name[i], "%.18s", p[k - 1].name); else snprintf(name[i], sizeof name[i], "PLAYER %d", k); }
        snprintf(t, sizeof t, "%s AGAINST %s", name[0], name[1]); say(t);
    }
    before = now;
}
static void leave_online(const char *why) { net_close(); online_leave = 0; if (why) say(why); game_restart(1); }
/* the wait for the others, then this frame's controls. 0 = the match is over */
static int online_frame(const uint16_t raw[2]) {
    double from = now_ms(); int told = 0;
    while (!net_ready()) {
        SDL_Delay(1);
        if (now_ms() - from > 400) { if (!told) { told = 1; snprintf(online_said, sizeof online_said, "WAITING FOR THE OTHER PLAYERS"); said_until = frame + 30; } take_picture(); draw_picture(); message(); video_swap(); events(); if (typing != 1 && want_menu) want_menu = 0; }
    }
    net_frame(raw);
    return 1;
}
static void menu_loop(void) {
    int open = 1, i, trigger = 0; SDL_Event e; const Uint8 *k;
    want_menu = 0;
    if (dev && !net_on() && !input_at_main_menu()) SDL_PauseAudioDevice(dev, 1);
    SDL_ShowCursor(1); menu_open();
    if (menu_test) { menu_still = 1;                                   /* tests: "menu:FRAME:UDLRCBNV...", N = next section, V = the one before, K = the key G is pressed, P = button Y, J = a controller is there, x y z = the mouse on a button below */
        char name[40]; int n = 0;
        for (; *menu_test && menu_is_open(); menu_test++) {
            static const char names[] = "UDLRCBNV"; const char *q = strchr(names, *menu_test);
            menu_press(0);
            if (*menu_test == 'J') pretend = 1; else if (*menu_test >= 'x' && *menu_test <= 'z') { int W, H; SDL_GL_GetDrawableSize(win, &W, &H); menu_mouse(MENU_MOUSE_MOVE, (float)W / 2 + (float)(*menu_test - 'y') * 424 * (float)H / 960, (float)H * 0.9f); } else if (*menu_test == 'K') menu_captured(SDL_SCANCODE_G); else if (*menu_test == 'P') menu_captured(1 + SDL_CONTROLLER_BUTTON_Y);
            else if (q && menu_press(1u << (q - names)) == MENU_QUIT) host_exit(0);
            snprintf(name, sizeof name, "m%05u_%02d", frame, n++); draw_menu(name);
        }
        menu_test = NULL; open = 0;
    }
    while (open && menu_is_open()) {
        while (SDL_PollEvent(&e)) switch (e.type) {
        case SDL_QUIT: settings_save(); host_exit(0); break;
        case SDL_KEYDOWN:
            if (e.key.repeat) break;
            if (menu_capturing()) { if (e.key.keysym.scancode == SDL_SCANCODE_ESCAPE) menu_captured(0); else if (menu_capturing() == 1 && pc_of(e.key.keysym.scancode) && e.key.keysym.scancode != SDL_SCANCODE_F1) menu_captured(e.key.keysym.scancode); }
            else if (full_screen_key(&e)) toggle_full_screen();
            else if (e.key.keysym.scancode == SDL_SCANCODE_F1) open = 0;
            break;
        case SDL_CONTROLLERBUTTONDOWN:
            if (menu_capturing() == 2) { if (e.cbutton.button != SDL_CONTROLLER_BUTTON_GUIDE) menu_captured(1 + e.cbutton.button); }
            else if (!menu_capturing() && menu_buttons(e.cbutton.which, e.cbutton.button)) open = 0;
            break;
        case SDL_CONTROLLERAXISMOTION:
            if (e.caxis.axis != SDL_CONTROLLER_AXIS_TRIGGERLEFT && e.caxis.axis != SDL_CONTROLLER_AXIS_TRIGGERRIGHT) break;
            if (e.caxis.value < 6000) trigger = 0; else if (e.caxis.value > 16000 && !trigger) { trigger = 1; if (menu_capturing() == 2) menu_captured(BIND_TRIGGER + e.caxis.axis); }
            break;
        case SDL_MOUSEMOTION: case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEWHEEL: {
            int x, y, w, h, W, H, what = e.type == SDL_MOUSEMOTION ? MENU_MOUSE_MOVE : e.type == SDL_MOUSEWHEEL ? (e.wheel.y > 0 ? MENU_MOUSE_WHEEL_UP : MENU_MOUSE_WHEEL_DOWN) : e.button.button == SDL_BUTTON_RIGHT ? MENU_MOUSE_BACK : MENU_MOUSE_CLICK;
            SDL_GetMouseState(&x, &y); SDL_GetWindowSize(win, &w, &h); SDL_GL_GetDrawableSize(win, &W, &H);
            if (w > 0 && h > 0 && menu_mouse(what, (float)x * W / w, (float)y * H / h) == MENU_QUIT) { settings_save(); host_exit(0); }
            break; }
        case SDL_CONTROLLERDEVICEADDED: pad_added(e.cdevice.which); break;
        case SDL_CONTROLLERDEVICEREMOVED: pad_removed(e.cdevice.which); break;
        default: break;
        }
        if (open && menu_press(menu_held()) == MENU_QUIT) { settings_save(); host_exit(0); }
        if (net_on() && !net_ended()) {                 /* online the game goes on meanwhile, with nothing pressed */
            static const uint16_t none[2]; static int16_t pcm[2 * SOUND_MAX_FRAMES]; static double next; int n;
            online_frame(none); game_step(); n = sound_due(); sound_mix(pcm, n); play_sound(pcm, n); take_picture(); frame++;
            if (now_ms() > next + 100) next = now_ms(); while (now_ms() < next) SDL_Delay(1); next += 1000.0 / 60;
        } else { SDL_Delay(8); if (dev && input_at_main_menu()) while (SDL_GetQueuedAudioSize(dev) / 4 < SOUND_RATE / 15) { static int16_t pcm[2 * SOUND_MAX_FRAMES]; sound_mix(pcm, SOUND_RATE / 60); play_sound(pcm, SOUND_RATE / 60); } }      /* the music goes on */
        if (open && menu_is_open() && (!net_on() || net_ended() || frame % 4 == 0)) draw_menu(NULL);      /* on a large screen drawing takes longer than a frame: the others must not wait for it */
    }
    menu_close(); settings_save();
    k = SDL_GetKeyboardState(NULL); for (i = 0; i < SDL_NUM_SCANCODES; i++) key_ignore[i] = k[i];
    memset(tapped, 0, sizeof tapped); prev_mode = -1;
    SDL_ShowCursor(!setting[S_FULLSCREEN]);
    if (dev) SDL_PauseAudioDevice(dev, 0);
}

void host_frame(void) {
    static int16_t pcm[2 * SOUND_MAX_FRAMES];
    static double due, prev_end;
    static uint64_t prev_v;
    uint64_t v = clock_now();
    InputFrame in = {{0}};
    static const uint16_t none[2];
    double t;
    int i, n = sound_due();
    sound_mix(pcm, n);
    if (game_left(&i)) {
        if (!net_on()) host_exit(i);
        if (net_final()) { leave_online("The match was ended."); return; }
    }
    if (game_quick() || net_booting()) {                /* starting over, unseen and at full speed */
        if (net_on()) { net_ready(); net_frame(none); if (!net_booting()) say("CONNECTED"); } else { if (!input_boot(&in, 0)) {} input_frame(&in); }
        if (frame % 64 == 0) { events(); video_draw(view, view_w, view_h ? view_h : 200, place_now(), setting[S_SCALING], 0); video_swap(); }
        frame += !stop_at; due = now_ms(); prev_end = 0; prev_v = v; return;
    }
    if (stop_at) crc = sound_hash(crc);                                                            /* same checksum as headless.c */
    if (stop_at && frame % 10 == 0) for (i = 0; i < 64000; i++) crc = (crc ^ M[VGA_BASE + i]) * 16777619u;
    if (dev) {
        unsigned q = SDL_GetQueuedAudioSize(dev) / 4;
        if (q < q_min && frame > 60) q_min = q;
        if (q > q_max && frame > 60) q_max = q;
        if (q == 0) { static const int16_t rest[2 * SOUND_RATE / 20]; SDL_QueueAudio(dev, rest, sizeof rest); underruns += frame > 60; }   /* ran dry: one short pause, not a crackle until it has filled up again */
        if (silent) memset(pcm, 0, sizeof pcm);
        else if (setting[S_VOLUME]) for (i = 0; i < 2 * n; i++) pcm[i] = (int16_t)(pcm[i] * settings_percent() / 100);
        if (q < SOUND_RATE / 5) SDL_QueueAudio(dev, pcm, (Uint32)n * 4);                          /* never let delay build up */
        due += q > SOUND_RATE * 7 / 100 ? 0.15 : q < SOUND_RATE * 4 / 100 ? -0.15 : 0;            /* hold 40 to 70 ms */
    }
    present();
    t = now_ms();
    if (prev_end) { double b = t - prev_end; busy_ms += b; if (b > worst_ms) worst_ms = b; }
    due += (double)(v - prev_v) / 1000.0; prev_v = v;
    if (t > due + 100 || due > t + 500) { if (frame) late_frames++; due = t; }                    /* after a hitch, do not rush to catch up */
    while ((t = now_ms()) < due) if (due - t > 2) SDL_Delay((Uint32)(due - t - 1)); else SDL_Delay(0);
    prev_end = now_ms();
    if (++frame == stop_at) host_exit(0);
    events();
    if (menu_test && frame == menu_test_at) want_menu = gl;
    if (options_wanted) { options_wanted = 0; want_menu = gl; }
    if (want_menu) { menu_loop(); due = now_ms(); prev_end = 0; }
    say_who_plays();
    if (net_on()) {
        uint16_t raw[2]; int ping, back, deep;
        if (stop_at) vpad_update();
        raw_people(raw);
        if (online_leave) { leave_online(NULL); input_frame(&in); return; }
        if (net_ended() && input_at_main_menu()) { leave_online(net_ended()); input_frame(&in); return; }
        { static int before; const char *e = net_ended(); if (e && !before) say(e); before = e != NULL; }
        online_frame(raw);
        if (frame % 120 == 0) { char title[160]; net_stats(&ping, &back, &deep); if (ping >= 0) snprintf(title, sizeof title, "Space Jam - online, %d ms", ping); else snprintf(title, sizeof title, "%s", TITLE); SDL_SetWindowTitle(win, title); }
        return;
    }
    if (typing == 1) { input_frame(&in); return; }
    if (SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS) { read_people(&in, SDL_GetKeyboardState(NULL)); memset(tapped, 0, sizeof tapped); }
    if (stop_at) { memset(&in, 0, sizeof in); input_script_add(frame, &in); vpad_update(); read_people(&in, vkeys()); }
    if (stop_at) for (i = 0; i < npoke; i++) if (poke[i][0] == frame) WR32(G(poke[i][1]), poke[i][2]);
    if (stop_at) for (i = 0; i < mouse_tests; i++) if (mouse_test[i][0] == (int)frame) main_menu_mouse(mouse_test[i][3], mouse_test[i][1], mouse_test[i][2]);
    if (click && --click < 3) input_set(&in, KEY(0x1c));
    if (setting[S_FULLSCREEN] && !input_at_main_menu() && SDL_ShowCursor(SDL_QUERY)) SDL_ShowCursor(0);
    input_frame(&in);
}

void host_message(const char *title, const char *text) { fprintf(stderr, "%s: %s\n", title, text); if (!stop_at) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, text, win); }
void host_exit(int c) {
    if (frame) fprintf(stderr, "exit code %d, frame %u, sounds %u, checksum %08x; per frame: average %.2f ms, worst %.2f ms; late %u, sound gaps %u, queue %u to %u ms\n",
                       c, frame, sound_started, crc, busy_ms / frame, worst_ms, late_frames, underruns, q_min / 44, q_max / 44);
    fflush(stderr);
    net_close();
    if (dev) SDL_CloseAudioDevice(dev);
    SDL_Quit();
    exit(c);
}

static int find_data(char *out, size_t n) {
    static const char *const where[] = {"data", "../data", "../../data"};
    int i;
    for (i = 0; i < 3; i++) {
        char p[700]; FILE *f;
        snprintf(out, n, "%s%s", base, where[i]); snprintf(p, sizeof p, "%s/SJ.EXE", out);
        if ((f = fopen(p, "rb"))) { fclose(f); return 1; }
    }
    return 0;
}

/* the DOS game's own icon, from the player's disc: 32 x 32, 256 colours */
static void set_icon(const char *data) {
    char p[720]; uint8_t b[2238], *h = b + 22; uint32_t px[32 * 32]; FILE *f; SDL_Surface *s; int x, y;
    snprintf(p, sizeof p, "%s/SJAM.ICO", data);
    if (!(f = fopen(p, "rb"))) return;
    x = fread(b, 1, sizeof b, f) == sizeof b && b[2] == 1 && b[18] == 22 && h[0] == 40 && h[4] == 32 && h[14] == 8; fclose(f);
    if (!x) return;
    for (y = 0; y < 32; y++) for (x = 0; x < 32; x++) {
        const uint8_t *c = h + 40 + 4 * h[40 + 1024 + (31 - y) * 32 + x];
        px[y * 32 + x] = h[40 + 2048 + (31 - y) * 4 + x / 8] >> (7 - x % 8) & 1 ? 0 : 0xff000000u | (uint32_t)c[2] << 16 | (uint32_t)c[1] << 8 | c[0];
    }
    if ((s = SDL_CreateRGBSurfaceWithFormatFrom(px, 32, 32, 32, 128, SDL_PIXELFORMAT_ARGB8888))) { SDL_SetWindowIcon(win, s); SDL_FreeSurface(s); }
}

static int start_w, start_h;
int main(int argc, char **argv) {
    static char data[700], log[760];
    SDL_AudioSpec want = {0};
    char *b; int i, force_full = 0;
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    for (i = 1; i < argc; i++) if (!strcmp(argv[i], "--test")) break;
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, i < argc ? "1" : "0");       /* only a scripted run plays in the background */
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER)) { host_message("Cannot start SDL", SDL_GetError()); return 1; }
    b = SDL_GetBasePath(); snprintf(base, sizeof base, "%s", b ? b : ""); SDL_free(b);
    snprintf(save_dir, sizeof save_dir, "%ssaves", base);
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--fullscreen")) force_full = 1;
        else if (!strcmp(argv[i], "--mute")) muted = 1;
        else if (!strcmp(argv[i], "--dos-only")) no_saturn = 1;
        else if (!strcmp(argv[i], "--silent")) silent = 1;                                                  /* real sound device, zero volume */
        else if (!strcmp(argv[i], "--saves") && i + 1 < argc) snprintf(save_dir, sizeof save_dir, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--test") && i + 1 < argc) stop_at = (unsigned)atoi(argv[++i]);          /* scripted run of N frames */
        else if (!strcmp(argv[i], "--shots") && i + 1 < argc) shot_dir = argv[++i];
        else if (npoke < 8 && sscanf(argv[i], "poke:%u:%x:%u", &poke[npoke][0], &poke[npoke][1], &poke[npoke][2]) == 3) npoke++;
        else if (mouse_tests < 8 && sscanf(argv[i], "mouse:%d:%d:%d:%d", &mouse_test[mouse_tests][0], &mouse_test[mouse_tests][1], &mouse_test[mouse_tests][2], &mouse_test[mouse_tests][3]) == 4) mouse_tests++;
        else if (!strncmp(argv[i], "menu:", 5) && strchr(argv[i] + 5, ':')) { menu_test_at = (unsigned)atoi(argv[i] + 5); menu_test = strchr(argv[i] + 5, ':') + 1; }
        else if (!vpad_script(argv[i])) input_script(argv[i]);
    }
    make_dir(save_dir);
    snprintf(log, sizeof log, "%s/log.txt", save_dir); freopen(log, "w", stderr);
    if (!find_data(data, sizeof data)) { host_message("Game files not found", "Run build.py with your own Space Jam (DOS) ISO first."); return 1; }
    settings_load(save_dir); if (stop_at) online_forward = 0;
    if (force_full) setting[S_FULLSCREEN] = 1;
    {   /* 960 lines of picture, or what the screen has room for */
        SDL_Rect room; start_h = 960;
        if (!SDL_GetDisplayUsableBounds(0, &room)) { while (start_h > 400 && (start_h > room.h - 40 || (setting[S_WIDE] ? start_h * 4 / 3 : start_h * 16 / 9) > room.w)) start_h -= 40; }
        start_w = setting[S_WIDE] ? start_h * 4 / 3 : start_h * 16 / 9;
    }
    win = SDL_CreateWindow(TITLE, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, start_w, start_h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_OPENGL);
    gl = win && video_open(win);
    if (!gl) {                                          /* an old graphics card: the picture without filters or menu */
        fprintf(stderr, "no OpenGL 3.3: %s\n", SDL_GetError());
        if (win) SDL_DestroyWindow(win);
        win = SDL_CreateWindow(TITLE, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, start_w, start_h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
        ren = win ? SDL_CreateRenderer(win, -1, 0) : NULL;
        tex = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 320, 200) : NULL;
        if (!tex) { host_message("Cannot open the window", SDL_GetError()); return 1; }
    }
    set_icon(data);
    { static char dir[720]; snprintf(dir, sizeof dir, "%s/..", data); if (!no_saturn) enhance_init(dir, data); }
    for (i = 0; i < NSETTING; i++) if (setting[i] || i == S_VSYNC || i == S_WIDE || i == S_SHIPS) host_apply(i);
    for (i = 0; stop_at && i < nvpad; i++) { int v = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0); if (v >= 0) vjoy[i] = SDL_JoystickOpen(v); }
    want.freq = SOUND_RATE; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 512;
    if (!muted && (dev = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0))) {
        static int16_t quiet[2 * SOUND_RATE / 20]; SDL_QueueAudio(dev, quiet, sizeof quiet); SDL_PauseAudioDevice(dev, 0);
    } else if (!muted) fprintf(stderr, "no sound: %s\n", SDL_GetError());
    return game_run(data, save_dir);
}
