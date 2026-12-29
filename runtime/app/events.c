/* What happens to the window, the mouse on the main menu, and our settings menu while it is open. */
#include <stdio.h>
#include <string.h>
#include "rt.h"
#include "net.h"
#include "online_ui.h"
#include "sound.h"
#include "video.h"
#include "app.h"

static int wanted; /* our menu */

void menu_wanted(void) { wanted = screen_has_menu(); }

void show_cursor(int in_menu) { SDL_ShowCursor(in_menu || !setting[S_FULLSCREEN]); }

static int is_full_screen_key(const SDL_KeyboardEvent *e) {
    return e->keysym.scancode == SDL_SCANCODE_F11 ||
           (e->keysym.scancode == SDL_SCANCODE_RETURN && e->keysym.mod & KMOD_ALT);
}

static void toggle_full_screen(void) {
    setting[S_FULLSCREEN] = !setting[S_FULLSCREEN];
    host_apply(S_FULLSCREEN);
    settings_save();
}

static void next_filter(void) {
    if (!screen_has_menu()) return;
    setting[S_FILTER] = (setting[S_FILTER] + 1) % settings_filters();
    host_apply(S_FILTER);
    settings_save();
}

/* ------------------------------------------------------------------ the main menu by mouse
 * A button lights up under it, a click chooses it. */
static int click; /* frames that are left of Enter, held for the game */

#define CLICK_FRAMES 4 /* the first one lets the button light up */
#define CLICK_HELD   3

void main_menu_mouse(int clicked, int x, int y) {
    static const struct {
        short left, right, top, bottom;
    } buttons[4] = {{3, 104, 164, 199}, {108, 211, 164, 199}, {215, 317, 164, 199}, {278, 320, 86, 163}};

    float X, Y;
    int i;
    if (!input_at_main_menu() || net_on() || typing_now() || click) return;
    SDL_ShowCursor(1);
    if (!screen_to_game(x, y, &X, &Y)) return;
    for (i = 0; i < 4; i++) {
        if (X < buttons[i].left || X >= buttons[i].right || Y < buttons[i].top || Y >= buttons[i].bottom) continue;
        if (i != main_menu_at && i != main_menu_point) host_menu_sound(0);
        main_menu_point = i;
        if (clicked) click = CLICK_FRAMES;
    }
}

int main_menu_clicked(void) { return click && --click < CLICK_HELD; }

/* ------------------------------------------------------------------ while the game goes on */
static void key_pressed(const SDL_KeyboardEvent *e) {
    if (e->repeat) return;
    if (is_full_screen_key(e))
        toggle_full_screen();
    else if (e->keysym.scancode == SDL_SCANCODE_F1)
        menu_wanted();
    else if (e->keysym.scancode == SDL_SCANCODE_F12)
        next_filter();
    else
        controls_key(e->keysym.scancode);
}

void events(void) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (typing_event(&e)) continue;
        switch (e.type) {
        case SDL_QUIT: host_exit(0); break;
        case SDL_KEYDOWN: key_pressed(&e.key); break;
        case SDL_CONTROLLERBUTTONDOWN:
            if (controls_open_menu(e.cbutton.which, e.cbutton.button)) menu_wanted();
            break;
        case SDL_MOUSEMOTION: main_menu_mouse(0, e.motion.x, e.motion.y); break;
        case SDL_MOUSEBUTTONDOWN:
            if (e.button.button == SDL_BUTTON_LEFT) main_menu_mouse(1, e.button.x, e.button.y);
            break;
        case SDL_CONTROLLERDEVICEADDED: controls_plugged(e.cdevice.which); break;
        case SDL_CONTROLLERDEVICEREMOVED: controls_unplugged(e.cdevice.which); break;
        default: break;
        }
    }
}

/* ------------------------------------------------------------------ while our menu is open
 * The game stands still, except online. */
static void quit(void) {
    settings_save();
    host_exit(0);
}

static unsigned held_on_keys(void) {
    const Uint8 *k = SDL_GetKeyboardState(NULL);
    const SDL_Keymod with = SDL_GetModState();
    const int alt = with & KMOD_ALT;
    unsigned held = 0;
    if (k[SDL_SCANCODE_UP]) held |= MENU_UP;
    if (k[SDL_SCANCODE_DOWN]) held |= MENU_DOWN;
    if (k[SDL_SCANCODE_LEFT]) held |= MENU_LEFT;
    if (k[SDL_SCANCODE_RIGHT]) held |= MENU_RIGHT;
    if ((k[SDL_SCANCODE_RETURN] && !alt) || k[SDL_SCANCODE_SPACE] || k[SDL_SCANCODE_KP_ENTER]) held |= MENU_CONFIRM;
    if (k[SDL_SCANCODE_BACKSPACE] || k[SDL_SCANCODE_ESCAPE]) held |= MENU_BACK;
    if (k[SDL_SCANCODE_TAB] && !alt) held |= with & KMOD_SHIFT ? MENU_LAST : MENU_NEXT;
    return held;
}

static unsigned held_on_pad(SDL_GameController *c) {
    enum { FAR = 16384 };

    static const struct {
        SDL_GameControllerButton button;
        unsigned means;
    } buttons[] = {{SDL_CONTROLLER_BUTTON_DPAD_UP, MENU_UP},         {SDL_CONTROLLER_BUTTON_DPAD_DOWN, MENU_DOWN},
                   {SDL_CONTROLLER_BUTTON_DPAD_LEFT, MENU_LEFT},     {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, MENU_RIGHT},
                   {SDL_CONTROLLER_BUTTON_A, MENU_CONFIRM},          {SDL_CONTROLLER_BUTTON_B, MENU_BACK},
                   {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, MENU_NEXT}, {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, MENU_LAST}};

    const int x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX);
    const int y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
    unsigned held = 0;
    size_t i;
    for (i = 0; i < sizeof buttons / sizeof *buttons; i++)
        if (SDL_GameControllerGetButton(c, buttons[i].button)) held |= buttons[i].means;
    if (y < -FAR) held |= MENU_UP;
    if (y > FAR) held |= MENU_DOWN;
    if (x < -FAR) held |= MENU_LEFT;
    if (x > FAR) held |= MENU_RIGHT;
    return held;
}

static unsigned held_now(void) {
    unsigned held = held_on_keys();
    int i;
    for (i = 0; i < NPADS; i++)
        if (controls_pad(i)) held |= held_on_pad(controls_pad(i));
    return held;
}

/* These say 1 to close the menu. The menu may be waiting for a key or a button to give to an action. */
static int menu_key(const SDL_KeyboardEvent *e) {
    enum { NOTHING, A_KEY };

    const SDL_Scancode key = e->keysym.scancode;
    if (e->repeat) return 0;
    if (menu_capturing()) {
        if (key == SDL_SCANCODE_ESCAPE)
            menu_captured(0);
        else if (menu_capturing() == A_KEY && controls_has_pc_key(key) && key != SDL_SCANCODE_F1)
            menu_captured(key);
        return 0;
    }
    if (is_full_screen_key(e)) toggle_full_screen();
    return key == SDL_SCANCODE_F1;
}

#define CAPTURING_BUTTON 2

static int menu_pad_button(const SDL_ControllerButtonEvent *e) {
    if (menu_capturing() == CAPTURING_BUTTON) {
        if (e->button != SDL_CONTROLLER_BUTTON_GUIDE) menu_captured(1 + e->button);
        return 0;
    }
    return !menu_capturing() && controls_open_menu(e->which, e->button);
}

static void menu_trigger(const SDL_ControllerAxisEvent *e) {
    static int pulled;
    if (e->axis != SDL_CONTROLLER_AXIS_TRIGGERLEFT && e->axis != SDL_CONTROLLER_AXIS_TRIGGERRIGHT) return;
    if (e->value < 6000)
        pulled = 0;
    else if (e->value > 16000 && !pulled) {
        pulled = 1;
        if (menu_capturing() == CAPTURING_BUTTON) menu_captured(BIND_TRIGGER + e->axis);
    }
}

static void menu_mouse_event(const SDL_Event *e) {
    int x, y, what = MENU_MOUSE_MOVE;
    float across, down;
    if (e->type == SDL_MOUSEWHEEL)
        what = e->wheel.y > 0 ? MENU_MOUSE_WHEEL_UP : MENU_MOUSE_WHEEL_DOWN;
    else if (e->type == SDL_MOUSEBUTTONDOWN)
        what = e->button.button == SDL_BUTTON_RIGHT ? MENU_MOUSE_BACK : MENU_MOUSE_CLICK;
    SDL_GetMouseState(&x, &y);
    if (screen_to_pixels(x, y, &across, &down) && menu_mouse(what, across, down) == MENU_QUIT) quit();
}

static int menu_events(void) { /* 0 = to be closed */
    SDL_Event e;
    int close = 0;
    while (SDL_PollEvent(&e)) switch (e.type) {
        case SDL_QUIT: quit(); break;
        case SDL_KEYDOWN: close |= menu_key(&e.key); break;
        case SDL_CONTROLLERBUTTONDOWN: close |= menu_pad_button(&e.cbutton); break;
        case SDL_CONTROLLERAXISMOTION: menu_trigger(&e.caxis); break;
        case SDL_MOUSEMOTION:
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEWHEEL: menu_mouse_event(&e); break;
        case SDL_CONTROLLERDEVICEADDED: controls_plugged(e.cdevice.which); break;
        case SDL_CONTROLLERDEVICEREMOVED: controls_unplugged(e.cdevice.which); break;
        default: break;
        }
    return !close;
}

static void online_goes_on(void) { /* with nothing pressed here */
    static const uint16_t nothing[2];
    static int16_t pcm[2 * SOUND_MAX_FRAMES];
    static double next;
    int n;
    online_frame(nothing);
    game_step();
    n = sound_due();
    sound_mix(pcm, n);
    audio_play(pcm, n, 0);
    screen_take();
    frame++;
    if (now_ms() > next + 100) next = now_ms();
    while (now_ms() < next) SDL_Delay(1);
    next += 1000.0 / 60;
}

static void run_menu(void) {
    while (menu_events() && menu_is_open()) {
        const int online = net_on() && !net_ended();
        if (menu_press(held_now()) == MENU_QUIT) quit();
        if (online)
            online_goes_on();
        else {
            SDL_Delay(8);
            if (input_at_main_menu()) audio_menu_goes_on();
        }
        /* on a large screen drawing takes longer than a frame: the others must not wait for it */
        if (menu_is_open() && (!online || frame % 4 == 0)) screen_menu(NULL);
    }
}

/* Tests: U D L R, C confirm, B back, N next section, V the one before; K the key G, P the
 * button Y, for an action; x y z the mouse on one of the three buttons below. Each one gives a picture. */
static void run_script(const char *letters) {
    static const char names[] = "UDLRCBNV"; /* in the order of the MENU_ bits */
    char name[40];
    int n = 0, W, H;
    menu_still = 1;
    for (; *letters && menu_is_open(); letters++) {
        const char *press = strchr(names, *letters);
        menu_press(0);
        SDL_GL_GetDrawableSize(window, &W, &H);
        if (*letters == 'K')
            menu_captured(SDL_SCANCODE_G);
        else if (*letters == 'P')
            menu_captured(1 + SDL_CONTROLLER_BUTTON_Y);
        else if (*letters >= 'x' && *letters <= 'z')
            menu_mouse(MENU_MOUSE_MOVE, (float)W / 2 + (float)(*letters - 'y') * 424 * (float)H / 960,
                       (float)H * 0.9f);
        else if (press && menu_press(1u << (press - names)) == MENU_QUIT)
            host_exit(0);
        snprintf(name, sizeof name, "m%05u_%02d", frame, n++);
        screen_menu(name);
    }
}

int menu_run_if_wanted(void) {
    const char *script = script_menu();
    if (script) menu_wanted();
    if (options_wanted) {
        options_wanted = 0;
        menu_wanted();
    }
    if (!wanted) return 0;
    wanted = 0;
    if (!net_on() && !input_at_main_menu()) audio_pause(1);
    show_cursor(1);
    menu_open();
    if (script_frames)
        run_script(script ? script : "B"); /* opened by the game: one picture */
    else
        run_menu();
    menu_close();
    settings_save();
    controls_ignore_held();
    show_cursor(0);
    audio_pause(0);
    return 1;
}
