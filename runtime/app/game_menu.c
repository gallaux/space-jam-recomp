/* The settings menu (F1): its pages, what is on them, and what the keys, the controller and the mouse do there. It
 * looks as the game's own options screen (menu_paint.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu_paint.h"
#include "net.h"
#include "online_ui.h"
#include "rt.h"
#include "settings.h"

#define COUNT(a) (int)(sizeof(a) / sizeof *(a))

int menu_still;

/* ------------------------------------------------------------------ where one is */
typedef enum {
    ROW_OPTION, /* the game's own */
    ROW_SETTING,
    ROW_DEVICE,
    ROW_BINDING,
    ROW_USUAL_BINDINGS,
    ROW_DEFAULTS,
    ROW_PAGE,
    ROW_MINIGAME,
    ROW_LEAVE,
    ROW_QUIT
} RowKind;

typedef struct {
    RowKind kind;
    int n; /* which option, setting, page... */
    char title[50], value[50];
    const char *help;
    Area area; /* on the television; h 0: out of sight */
} Row;

enum { BUTTON_BACK, BUTTON_CHOOSE, BUTTON_NEXT, BUTTONS, NO_BUTTON = -1 }; /* the three below */

const float menu_button_x[BUTTONS] = {216, 640, 1064};

static Row rows[24];
static int n_rows, page, chosen[NPAGE]; /* chosen: the row, on each page */
static int is_open;
static int on_button = NO_BUTTON; /* the arrows are on it, not on the list */
static int under_mouse = NO_BUTTON;
static int device;       /* whose controls: a keyboard's player, or NKEYS + a controller */
static int waiting = -1; /* for a key or button for this action */
static int swallow;      /* until everything is let go of */
static char note[200];   /* instead of the help */

/* ------------------------------------------------------------------ what the rows say */
static const char *const devices[] = {"Keyboard, player 1", "Keyboard, player 2", "Keyboard, player 3",
                                      "Keyboard, player 4", "Controller 1",       "Controller 2",
                                      "Controller 3",       "Controller 4"};
static const char *const act_name[NACT] = {"Up",           "Right",        "Down",  "Left",
                                           "Pass / steal", "Shoot / jump", "Turbo", "Switch player"};
static const char *const btn_name[NBTN] = {"Pass / steal", "Shoot / jump", "Turbo", "Switch player", "Pause"};
static const char *const btn_usual[NBTN] = {"A", "B", "Y or triggers", "X", "Start"};
static const char *const mini_text[6] = {"Outscore the Monstar. Shoot from the circle for double points.",
                                         "Hit the moving targets with the balls.",
                                         "Race and shoot your way through space.",
                                         "Help Bugs find water in the lockers.",
                                         "Zap the essence of the players hiding in the lockers.",
                                         "Help Daffy find Mike's uniform, past the dog."};

static void button_text(char *to, size_t size, int code) {
    static const char *const names[] = {"A",
                                        "B",
                                        "X",
                                        "Y",
                                        "Select",
                                        "Guide",
                                        "Start",
                                        "Left stick click",
                                        "Right stick click",
                                        "Left shoulder",
                                        "Right shoulder",
                                        "D-pad up",
                                        "D-pad down",
                                        "D-pad left",
                                        "D-pad right"};
    if (code >= BIND_TRIGGER)
        snprintf(to, size, "%s",
                 code - BIND_TRIGGER == SDL_CONTROLLER_AXIS_TRIGGERLEFT ? "Left trigger" : "Right trigger");
    else if (code >= 1 && code <= COUNT(names))
        snprintf(to, size, "%s", names[code - 1]);
    else
        snprintf(to, size, "Button %d", code);
}

static const char *const teams[] = {"2 on 2", "3 on 3", NULL}, *const off_on[] = {"Off", "On", NULL};
static const char *const minutes[] = {"1", "2", "3", "4", "5", NULL}, *const levels[] = {"Easy", "Medium", "Hard",
                                                                                         NULL};
static const char *const tenths[] = {"Off", "10%", "20%", "30%", "40%",  "50%",
                                     "60%", "70%", "80%", "90%", "100%", NULL};

static const struct {
    int page;
    const char *title, *text;
    const char *const *choices;
} option[NOPTION] = {{P_GAME, "Game type", "Players on each side.", teams},
                     {P_GAME, "Mini-games", "Between the quarters of a match.", off_on},
                     {P_GAME, "Minutes", "How long a quarter lasts.", minutes},
                     {P_GAME, "Goal tending", "A ball on its way down may not be touched.", off_on},
                     {P_GAME, "Difficulty", "How good the computer is.", levels},
                     {P_SOUND, "Announcer", "Talks during matches.", off_on},
                     {P_SOUND, "Music volume", "Without the sound effects.", tenths},
                     {P_SOUND, "Effects volume", "Without the music.", tenths}};

static const uint8_t option_default[NOPTION] = {
    [GAME_TYPE] = 1,    [GAME_MINI] = 1,   [GAME_MINUTES] = 3, [GAME_GOALTEND] = 1, [GAME_LEVEL] = 1,
    [GAME_SPEAKER] = 1, [GAME_MUSIC] = 50, [GAME_SFX] = 127}; /* the game's, when it has no SJ.CFG */

/* Which of its choices is on, or -1: the game is still starting. */
static int option_choice(int o) {
    const int v = game_option(o);
    if (v < 0) return -1;
    return o == GAME_MINUTES ? v - 1 : o >= GAME_MUSIC ? (v * 10 + 63) / 127 : v;
}

static int option_value(int o, int choice) {
    return o == GAME_MINUTES ? choice + 1 : o >= GAME_MUSIC ? choice * 127 / 10 : choice;
}

/* ------------------------------------------------------------------ the pages */
static Row *add(RowKind kind, int n, const char *title, const char *help) {
    Row *r = &rows[n_rows++];
    memset(r, 0, sizeof *r);
    r->kind = kind;
    r->n = n;
    snprintf(r->title, sizeof r->title, "%s", title);
    r->help = help;
    return r;
}

static void add_options(int of_page) {
    int i;
    for (i = 0; i < NOPTION; i++) {
        const int choice = option[i].page == of_page ? option_choice(i) : -1;
        Row *r;
        if (choice < 0) continue;
        r = add(ROW_OPTION, i, option[i].title, option[i].text);
        snprintf(r->value, sizeof r->value, "%s", option[i].choices[choice]);
    }
}

static void add_setting(int s) {
    const Feature *f = &feature[s];
    Row *r = add(ROW_SETTING, s, f->title, f->text);
    snprintf(r->value, sizeof r->value, "%s", f->choices ? f->choices[setting[s]] : setting[s] ? "On" : "Off");
}

static void add_settings(const uint8_t *which, int n) {
    while (n--) add_setting(*which++);
}

static void fill_main_page(void) {
    static const struct {
        int page;
        const char *title, *help;
    } pages[] = {{P_GAME, "Match", "Players, minutes, difficulty, loading screen."},
                 {P_DISPLAY, "Display", "Full screen, widescreen, old TV filters, upscaling."},
                 {P_LOOKS, "Looks", "Costumes, courts, ships, outlines, shadows."},
                 {P_VERSIONS, "Versions", "What comes from the PC, PlayStation or Saturn game."},
                 {P_SOUND, "Sound", "Volumes, announcer, menu music."},
                 {P_CONTROLS, "Controls", "Keys and controller buttons."},
                 {P_CHEATS, "Cheats", "The game's own."},
                 {P_MINI, "Mini-games", "Play one right now."}};

    int i;
    for (i = 0; i < COUNT(pages); i++) add(ROW_PAGE, pages[i].page, pages[i].title, pages[i].help);
    if (net_on()) add(ROW_LEAVE, 0, "Leave the online game", "The others play on without you.");
    add(ROW_QUIT, 0, "Quit Space Jam", "See you next time!");
}

static void binding_text(Row *r, int action) {
    if (waiting == action)
        snprintf(r->value, sizeof r->value, "%s", SDL_GetTicks() / 350 & 1 ? "Press it now!" : "Press it now");
    else if (device < NKEYS) {
        const int key = key_bind[device][action] ? key_bind[device][action] : host_key_of(device, action);
        snprintf(r->value, sizeof r->value, "%s", SDL_GetScancodeName((SDL_Scancode)key));
    } else if (pad_bind[device - NKEYS][action])
        button_text(r->value, sizeof r->value, pad_bind[device - NKEYS][action]);
    else
        snprintf(r->value, sizeof r->value, "%s", btn_usual[action]);
}

static int actions(void) { return device < NKEYS ? NACT : NBTN; }

static void fill_controls_page(void) {
    Row *r = add(ROW_DEVICE, 0, "Player", "Left and right: whose controls these are.");
    int i;
    snprintf(r->value, sizeof r->value, "%s", devices[device]);
    for (i = 0; i < actions(); i++)
        binding_text(add(ROW_BINDING, i, device < NKEYS ? act_name[i] : btn_name[i],
                         "Choose it, then press the new one. Esc leaves it as it is."),
                     i);
    add(ROW_USUAL_BINDINGS, 0, "Reset to defaults", "This player's keys or buttons, as they were at first.");
}

static void fill(void) {
    static const uint8_t display[] = {S_FULLSCREEN, S_WIDE,    S_FILTER, S_UPSCALE,
                                      S_SHAPE,      S_SCALING, S_WHOLE,  S_VSYNC};
    static const uint8_t looks[] = {S_COSTUMES, S_CHEAT + CHEAT_COURTS, S_SHIPS, S_OUTLINES, S_SHADOWS};
    static const uint8_t versions[] = {S_PICTURES, S_MUSIC, S_SPEECH, S_PADS, S_LETTERS};
    int i;
    n_rows = 0;
    switch (page) {
    case P_MAIN: fill_main_page(); break;
    case P_GAME:
        add_options(P_GAME);
        add_setting(S_LOADING);
        break;
    case P_DISPLAY: add_settings(display, COUNT(display)); break;
    case P_LOOKS: add_settings(looks, COUNT(looks)); break;
    case P_VERSIONS: add_settings(versions, COUNT(versions)); break;
    case P_SOUND:
        add_setting(S_VOLUME);
        add_options(P_SOUND);
        add_setting(S_SONG);
        break;
    case P_CONTROLS: fill_controls_page(); break;
    case P_CHEATS:
        for (i = S_CHEAT; i < NSETTING; i++)
            if (feature[i].page == P_CHEATS) add_setting(i);
        break;
    case P_MINI:
        for (i = 0; i < COUNT(mini_text); i++) add(ROW_MINIGAME, i, minigame_name[i], mini_text[i]);
        break;
    }
    if (rows[n_rows - 1].kind == ROW_SETTING || rows[n_rows - 1].kind == ROW_OPTION)
        add(ROW_DEFAULTS, 0, "Reset to defaults", "Everything on this page, as it was at first.");
    if (chosen[page] >= n_rows) chosen[page] = n_rows - 1;
}

/* ------------------------------------------------------------------ what one can do */
enum { SOUND_MOVE, SOUND_CHOOSE }; /* host_menu_sound */

static int is_changeable(const Row *r) {
    return r->kind == ROW_SETTING || r->kind == ROW_DEVICE || r->kind == ROW_OPTION;
}

static int count_choices(const char *const *choices) {
    int n = 0;
    if (!choices) return 2; /* off, on */
    while (choices[n]) n++;
    return n;
}

static void change(const Row *r, int by) {
    const int n = r->n;
    if (!is_changeable(r)) return;
    if (r->kind == ROW_OPTION && net_on()) {
        snprintf(note, sizeof note, "Online, everybody plays with the host's.");
        return;
    }
    host_menu_sound(SOUND_MOVE);
    if (r->kind == ROW_DEVICE)
        device = (device + COUNT(devices) + by) % COUNT(devices);
    else if (r->kind == ROW_OPTION) {
        const int all = count_choices(option[n].choices);
        game_option_set(n, option_value(n, (option_choice(n) + all + by) % all));
    } else {
        const int all = count_choices(feature[n].choices);
        setting[n] = (setting[n] + all + by) % all;
        host_apply(n);
    }
    fill();
}

static void reset_page(void) {
    int i, not_ours = 0;
    for (i = 0; i < n_rows; i++) {
        const int n = rows[i].n;
        if (rows[i].kind == ROW_SETTING && setting[n] != setting_default[n]) {
            setting[n] = setting_default[n];
            host_apply(n);
        } else if (rows[i].kind == ROW_OPTION && game_option(n) != option_default[n]) {
            if (net_on())
                not_ours = 1;
            else
                game_option_set(n, option_default[n]);
        }
    }
    snprintf(note, sizeof note, not_ours ? "Done. Online, the host's options stay as they are." : "Done.");
}

static void reset_bindings(void) {
    if (device < NKEYS)
        memset(key_bind[device], 0, sizeof key_bind[0]);
    else
        memset(pad_bind[device - NKEYS], 0, sizeof pad_bind[0]);
}

static void go_to(int new_page) {
    page = new_page;
    on_button = NO_BUTTON;
    waiting = -1;
    note[0] = 0;
    fill();
}

static int choose(void) {
    const Row *r = &rows[chosen[page]];
    if (is_changeable(r)) {
        change(r, 1);
        return MENU_STAY;
    }
    if (r->kind == ROW_QUIT) return MENU_QUIT;
    if (r->kind == ROW_MINIGAME && net_on()) {
        snprintf(note, sizeof note, "Online, mini-games are under Online Play, on the main menu.");
        return MENU_STAY;
    }
    host_menu_sound(SOUND_CHOOSE);
    switch (r->kind) {
    case ROW_PAGE:
        chosen[r->n] = 0;
        go_to(r->n);
        break;
    case ROW_LEAVE:
        online_leave = 1;
        is_open = 0;
        break;
    case ROW_BINDING:
        waiting = r->n;
        swallow = 1;
        break;
    case ROW_USUAL_BINDINGS: reset_bindings(); break;
    case ROW_DEFAULTS: reset_page(); break;
    case ROW_MINIGAME:
        minigame_wanted = 1 + r->n;
        host_to_menu();
        is_open = 0;
        break;
    default: break;
    }
    fill();
    return MENU_STAY;
}

static int back(void) {
    host_menu_sound(SOUND_CHOOSE);
    if (page == P_MAIN)
        is_open = 0;
    else
        go_to(P_MAIN);
    return MENU_STAY;
}

/* The sections one after the other, as the first page lists them. */
static int turn_page(int by) {
    const int sections = NPAGE - 1, was_on = on_button;
    const int now = page == P_MAIN ? (by > 0 ? -1 : 0) : page - 1, next = (now + by + sections) % sections;
    host_menu_sound(SOUND_CHOOSE);
    chosen[P_MAIN] = next;
    chosen[next + 1] = 0;
    go_to(next + 1);
    on_button = was_on;
    return MENU_STAY;
}

static int press_button(int b) { return b == BUTTON_BACK ? back() : b == BUTTON_NEXT ? turn_page(1) : choose(); }

/* The buttons come after the list, which goes on below them from its top. */
static void move(int by) {
    int *row = &chosen[page];
    host_menu_sound(SOUND_MOVE);
    if (on_button != NO_BUTTON) {
        on_button = NO_BUTTON;
        *row = by > 0 ? 0 : n_rows - 1;
    } else if (*row + by < 0 || *row + by >= n_rows)
        on_button = BUTTON_BACK;
    else
        *row += by;
}

static int act(unsigned pressed) {
    const int side = (pressed & MENU_RIGHT ? 1 : 0) - (pressed & MENU_LEFT ? 1 : 0);
    note[0] = 0;
    under_mouse = NO_BUTTON;
    if (pressed & (MENU_NEXT | MENU_LAST)) return turn_page(pressed & MENU_NEXT ? 1 : -1);
    if (pressed & (MENU_UP | MENU_DOWN))
        move(pressed & MENU_UP ? -1 : 1);
    else if (side && on_button != NO_BUTTON) {
        on_button = (on_button + BUTTONS + side) % BUTTONS;
        host_menu_sound(SOUND_MOVE);
    } else if (side)
        change(&rows[chosen[page]], side);
    else if (pressed & MENU_CONFIRM)
        return on_button == NO_BUTTON ? choose() : press_button(on_button);
    return pressed & MENU_BACK ? back() : MENU_STAY;
}

/* ------------------------------------------------------------------ keys and controllers */
static uint32_t opened_at;
static unsigned held_before;

int menu_is_open(void) { return is_open; }

void menu_open(void) {
    is_open = swallow = 1;
    chosen[P_MAIN] = 0;
    held_before = 0;
    under_mouse = NO_BUTTON;
    opened_at = SDL_GetTicks();
    go_to(P_MAIN);
}

void menu_close(void) {
    is_open = 0;
    waiting = -1;
}

void menu_note(const char *t) { snprintf(note, sizeof note, "%s", t); }

int menu_press(unsigned held) {
    enum {
        ARROWS = MENU_UP | MENU_DOWN | MENU_LEFT | MENU_RIGHT,
        FIRST_REPEAT = 380,
        REPEAT = 85
    }; /* milliseconds */

    static uint32_t since, wait;
    const uint32_t now = SDL_GetTicks();
    unsigned pressed;
    if (swallow) {
        if (held) return MENU_STAY;
        swallow = 0;
        held_before = 0;
    }
    if (waiting >= 0 || !is_open) return MENU_STAY;
    pressed = held & ~held_before;
    if (held != held_before) {
        since = now;
        wait = FIRST_REPEAT;
    } else if (now - since > wait) {
        pressed = held & ARROWS;
        since = now;
        wait = REPEAT;
    }
    held_before = held;
    return pressed ? act(pressed) : MENU_STAY;
}

int menu_capturing(void) {
    if (waiting < 0 || (swallow && device >= NKEYS)) return 0;
    return device < NKEYS ? 1 : 2;
}

static void forget(int *bindings, int n, int code) {
    while (n--)
        if (bindings[n] == code) bindings[n] = 0;
}

void menu_captured(int code) {
    int i;
    if (waiting < 0) return;
    if (code) { /* one key, one action; a controller is one person's */
        if (device < NKEYS) {
            for (i = 0; i < NKEYS; i++) forget(key_bind[i], NACT, code);
            key_bind[device][waiting] = code;
        } else {
            forget(pad_bind[device - NKEYS], NBTN, code);
            pad_bind[device - NKEYS][waiting] = code;
        }
        host_menu_sound(SOUND_CHOOSE);
    }
    waiting = -1;
    swallow = 1;
    fill();
}

/* ------------------------------------------------------------------ the mouse */
static Area button_area(int b) { return (Area){menu_button_x[b] - 185, MENU_BUTTON_Y - 70, 370, 140}; }

static int button_at(float x, float y) {
    int i;
    for (i = 0; i < BUTTONS; i++) {
        const Area a = button_area(i);
        if (paint_inside(&a, x, y)) return i;
    }
    return NO_BUTTON;
}

static int row_at(float x, float y) {
    int i;
    for (i = 0; i < n_rows; i++)
        if (paint_inside(&rows[i].area, x, y)) return i;
    return -1;
}

static int wheel(int by) {
    const int row = chosen[page] + by;
    on_button = NO_BUTTON;
    return row < 0 || row >= n_rows ? MENU_STAY : act(by < 0 ? MENU_UP : MENU_DOWN);
}

static int click_row(const Row *r, float x, float y) { /* on the left of the value: the choice before */
    const Area less = {r->area.x + r->area.w * 0.55f, r->area.y, r->area.w * 0.25f, r->area.h};
    if (!is_changeable(r) || !paint_inside(&less, x, y)) return choose();
    change(r, -1);
    return MENU_STAY;
}

int menu_mouse(int what, float x, float y) {
    int button, row;
    if (waiting >= 0) return MENU_STAY;
    if (what == MENU_MOUSE_BACK) return back();
    if (what == MENU_MOUSE_WHEEL_UP) return wheel(-1);
    if (what == MENU_MOUSE_WHEEL_DOWN) return wheel(1);
    paint_through_glass(&x, &y);
    button = button_at(x, y);
    if (what == MENU_MOUSE_MOVE) under_mouse = button;
    if (button != NO_BUTTON) {
        if (what == MENU_MOUSE_CLICK) return press_button(button);
        on_button = NO_BUTTON;
        return MENU_STAY;
    }
    if ((row = row_at(x, y)) < 0) return MENU_STAY;
    on_button = NO_BUTTON;
    if (chosen[page] != row) {
        chosen[page] = row;
        note[0] = 0;
        host_menu_sound(SOUND_MOVE);
    }
    return what == MENU_MOUSE_CLICK ? click_row(&rows[row], x, y) : MENU_STAY;
}

/* ------------------------------------------------------------------ drawing */
#define MIDDLE (BOARD_W / 2)
#define LEFT   292 /* of the list */
#define RIGHT  1056

typedef struct {
    int centred; /* only titles, larger */
    int shown, first;
    float top, step, size;
    TextBlock help;
} Layout;

static Layout lay_out(void) {
    const int sample = page == P_DISPLAY; /* a piece of the game's picture is below the list */
    const float room = sample ? 376 : 412;
    Layout l = {page == P_MAIN || page == P_MINI};
    int i, least = l.centred ? 6 : 7, lines = 1; /* of the longest help */
    l.shown = l.centred ? 12 : 11;
    if (l.shown > n_rows) l.shown = n_rows;
    l.step = room / (float)(l.shown < least ? least : l.shown);
    if (l.step > 62) l.step = 62;
    l.size = !l.centred ? 21 : l.step * 0.64f < 30 ? l.step * 0.64f : 30;
    l.help = (TextBlock){MIDDLE, 0, 740, 15, 26, 1, 3};
    if (sample) l.help = (TextBlock){LEFT, 594, 450, 15, 26, 0, 4};
    for (i = 0; i < n_rows; i++) {
        const int n = rows[i].help ? text_wrapped(&l.help, NULL, rows[i].help) : 0;
        if (n > lines) lines = n;
    }
    l.top = 176;
    if (!sample) { /* title, list and help in the middle of the glass, which is from 88 to 732 */
        const float bottom = l.top + l.step * (float)l.shown + 52;
        const float down = 410 - (120 + bottom + l.help.step * (float)(lines - 1)) / 2;
        if (down > 0) l.top += down;
        l.help.y = down > 0 ? bottom + down : bottom;
    }
    if (n_rows > l.shown) {
        const int last = n_rows - l.shown;
        l.first = chosen[page] - l.shown / 2;
        l.first = l.first < 0 ? 0 : l.first > last ? last : l.first;
    }
    return l;
}

static void draw_value(const Row *r, float y, float size, const Ink *ink, int on) {
    const float w = text_width(r->value, size);
    if (!is_changeable(r)) {
        text(RIGHT - w, y, size, ink, r->value);
        return;
    }
    if (on) {
        text(RIGHT - w - 54, y, size, &INK_LIT, "<");
        text(RIGHT - 16, y, size, &INK_LIT, ">");
    }
    text(RIGHT - 26 - w, y, size, ink, r->value);
}

static void draw_row(Row *r, const Layout *l, float top, int on) {
    const float size = l->size, y = top + l->step / 2 + size / 2, w = text_width(r->title, size);
    const int pointed_at = on && on_button == NO_BUTTON;
    const Ink *ink = on ? &INK_LIT : &INK_DIM;
    r->area = (Area){LEFT - 70, top, RIGHT - LEFT + 80, l->step};
    if (l->centred) {
        text_middle(MIDDLE, y, size, ink, r->title);
        if (pointed_at) paint_gun(MIDDLE - w / 2 - 58, y - size / 2 + 2, 76);
        return;
    }
    {
        const float room = RIGHT - LEFT - (r->value[0] ? text_width(r->value, size) + 90 : 0);
        text(LEFT, y, w > room ? size * room / w : size, ink, r->title);
    }
    if (pointed_at) paint_gun(LEFT - 40, y - size / 2 + 1, 54);
    if (r->value[0]) draw_value(r, y, size, ink, on);
}

static void draw_list(const Layout *l) {
    int i;
    for (i = 0; i < n_rows; i++) rows[i].area.h = 0;
    for (i = 0; i < l->shown; i++)
        draw_row(&rows[l->first + i], l, l->top + l->step * (float)i, l->first + i == chosen[page]);
    if (n_rows > l->shown) { /* how far down one is */
        static const float black[3] = {0, 0, 0}, amber[3] = {214, 140, 30};
        const float h = l->step * (float)l->shown;
        paint_box(1078, l->top, 8, h, black, 0.45f);
        paint_box(1078, l->top + h * (float)l->first / (float)n_rows, 8, h * (float)l->shown / (float)n_rows, amber,
                  0.95f);
    }
}

static void draw_help(const Layout *l) {
    const char *s = note[0] ? note : rows[chosen[page]].help;
    if (s && *s) text_wrapped(&l->help, &INK_HELP, s);
}

static void draw_buttons(void) {
    enum { SIZE = 40 }; /* as the words on the main menu's */

    const Row *r = &rows[chosen[page]];
    const char *const words[BUTTONS] = {"Back", is_changeable(r) || r->kind == ROW_BINDING ? "Change" : "Choose",
                                        "Next"};
    int i;
    for (i = 0; i < BUTTONS; i++) {
        const int on = i == under_mouse || i == on_button;
        text_middle(menu_button_x[i], MENU_BUTTON_Y + SIZE / 2, SIZE, on ? &INK_BUTTON_LIT : &INK_BUTTON_DIM,
                    words[i]);
        if (i == on_button)
            paint_gun(menu_button_x[i] - text_width_of(words[i], SIZE, 1) / 2 - 34, MENU_BUTTON_Y, 54);
    }
}

void menu_draw(uint32_t *rgba, int w, int h) {
    enum { FADE = 160 }; /* milliseconds */

    static const char *const titles[NPAGE] = {"Options", "Match",    "Display", "Looks",     "Versions",
                                              "Sound",   "Controls", "Cheats",  "Mini-games"};
    static uint32_t *game;
    static size_t room;
    const size_t n = (size_t)w * (size_t)h;
    const uint32_t since = SDL_GetTicks() - opened_at;
    Layout l;
    paint_on(rgba, w, h);
    if (room < n) {
        free(game);
        game = malloc(n * sizeof *game);
        room = game ? n : 0;
        if (!game) return;
    }
    memcpy(game, rgba, n * sizeof *game);
    fill();
    l = lay_out();
    paint_television();
    paint_words_begin();
    text_middle(MIDDLE, l.top - 18, 38, &INK_LIT, titles[page]);
    draw_list(&l);
    draw_help(&l);
    draw_buttons();
    paint_words_end();
    if (page == P_DISPLAY) paint_sample(game, 760, 568, 250, 104);
    if (since < FADE && !menu_still) paint_fade(game, since * 256 / FADE);
}
