/* Scripted runs: SpaceJam --test FRAMES [--shots DIR] ... with what people would do, at frames of the run:
 *
 *     pad:FRAME:BUTTON:LENGTH[@N]        a button of virtual controller N (SDL's numbers)
 *     axis:FRAME:AXIS:LENGTH:VALUE[@N]   its stick
 *     key:FRAME:SCANCODE:LENGTH          a key (SDL's numbers), through the settings
 *     mouse:FRAME:X:Y:CLICK              the mouse on the main menu
 *     menu:FRAME:LETTERS                 opens our menu and presses there (events.c)
 *     poke:FRAME:ADDRESS:VALUE           changes the game's memory
 *     FRAME:KEY[:LENGTH], pN:...         as in sj_headless
 *
 * Real controllers are left alone, and nothing asks for anything. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "app.h"

unsigned script_frames;
const char *script_shots;

typedef struct {
    unsigned from, length;
} When;

static int is_now(When w) { return frame >= w.from && frame < w.from + w.length; }

static struct PadAction {
    When when;
    int pad, is_axis, number, value;
} pad_actions[256];

static struct KeyAction {
    When when;
    int scancode;
} key_actions[64];

static struct MouseAction {
    int frame, x, y, click;
} mouse_actions[8];

static struct Poke {
    unsigned frame, address, value;
} pokes[8];

static int n_pad_actions, n_key_actions, n_mouse_actions, n_pokes, n_pads;
static SDL_Joystick *pads[NPADS];
static unsigned menu_frame;
static const char *menu_letters;

#define ROOM_IN(array, n) ((n) < (int)(sizeof(array) / sizeof *(array)))

static int pad_argument(const char *argument) {
    struct PadAction a = {{0, 6}, 0, 0, 0, 1};
    const char *which = strchr(argument, '@');
    const int pad = which ? atoi(which + 1) : 1;
    if (!ROOM_IN(pad_actions, n_pad_actions) || pad < 1 || pad > NPADS) return 0;
    if (sscanf(argument, "axis:%u:%d:%u:%d", &a.when.from, &a.number, &a.when.length, &a.value) == 4)
        a.is_axis = 1;
    else if (sscanf(argument, "pad:%u:%d:%u", &a.when.from, &a.number, &a.when.length) < 2)
        return 0;
    a.pad = pad - 1;
    if (pad > n_pads) n_pads = pad;
    pad_actions[n_pad_actions++] = a;
    return 1;
}

int script_argument(const char *argument) {
    if (ROOM_IN(pokes, n_pokes)) {
        struct Poke *p = &pokes[n_pokes];
        if (sscanf(argument, "poke:%u:%x:%u", &p->frame, &p->address, &p->value) == 3) return ++n_pokes;
    }
    if (ROOM_IN(mouse_actions, n_mouse_actions)) {
        struct MouseAction *m = &mouse_actions[n_mouse_actions];
        if (sscanf(argument, "mouse:%d:%d:%d:%d", &m->frame, &m->x, &m->y, &m->click) == 4) return ++n_mouse_actions;
    }
    if (ROOM_IN(key_actions, n_key_actions)) {
        struct KeyAction *k = &key_actions[n_key_actions];
        if (sscanf(argument, "key:%u:%d:%u", &k->when.from, &k->scancode, &k->when.length) == 3)
            return ++n_key_actions;
    }
    if (!strncmp(argument, "menu:", 5) && strchr(argument + 5, ':')) {
        menu_frame = (unsigned)atoi(argument + 5);
        menu_letters = strchr(argument + 5, ':') + 1;
        return 1;
    }
    return pad_argument(argument) || input_script(argument);
}

void script_open_pads(void) {
    int i, index;
    for (i = 0; i < n_pads; i++) {
        index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX,
                                          SDL_CONTROLLER_BUTTON_MAX, 0);
        if (index >= 0) pads[i] = SDL_JoystickOpen(index);
    }
}

static void hold_pads(void) {
    int i, k;
    for (i = 0; i < n_pads; i++) {
        if (!pads[i]) continue;
        for (k = 0; k < SDL_CONTROLLER_BUTTON_MISC1; k++) SDL_JoystickSetVirtualButton(pads[i], k, 0);
        for (k = 0; k < SDL_CONTROLLER_AXIS_TRIGGERLEFT; k++) SDL_JoystickSetVirtualAxis(pads[i], k, 0);
    }
    for (i = 0; i < n_pad_actions; i++) {
        const struct PadAction *a = &pad_actions[i];
        if (!pads[a->pad] || !is_now(a->when)) continue;
        if (a->is_axis)
            SDL_JoystickSetVirtualAxis(pads[a->pad], a->number, (Sint16)a->value);
        else
            SDL_JoystickSetVirtualButton(pads[a->pad], a->number, 1);
    }
    SDL_JoystickUpdate();
}

void script_step(void) {
    int i;
    hold_pads();
    for (i = 0; i < n_pokes; i++)
        if (pokes[i].frame == frame) WR32(G(pokes[i].address), pokes[i].value);
    for (i = 0; i < n_mouse_actions; i++)
        if (mouse_actions[i].frame == (int)frame)
            main_menu_mouse(mouse_actions[i].click, mouse_actions[i].x, mouse_actions[i].y);
}

const Uint8 *script_keys(void) {
    static Uint8 keys[SDL_NUM_SCANCODES];
    int i;
    memset(keys, 0, sizeof keys);
    for (i = 0; i < n_key_actions; i++)
        if (is_now(key_actions[i].when)) keys[key_actions[i].scancode] = 1;
    return keys;
}

const char *script_menu(void) {
    const char *letters = menu_letters;
    if (!letters || frame != menu_frame) return NULL;
    menu_letters = NULL;
    return letters;
}
