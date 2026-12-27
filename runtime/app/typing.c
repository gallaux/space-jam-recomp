/* A name or an address typed on the online screens (online_ui.c asks for it). */
#include <stdio.h>
#include <string.h>
#include "online_ui.h"
#include "app.h"

static char text[80];
static int most;

static enum { GIVEN_UP = -1, DONE, TYPING } state;

void host_text_begin(const char *now, int max) {
    snprintf(text, sizeof text, "%s", now);
    most = max < (int)sizeof text ? max : (int)sizeof text;
    state = script_frames ? DONE : TYPING; /* scripted runs keep what is there */
    SDL_StartTextInput();
}

int host_text(char *out, int max) {
    snprintf(out, (size_t)max, "%s", text);
    return state;
}

int typing_now(void) { return state == TYPING; }

static void type_in(const char *t) {
    size_t n = strlen(text);
    for (; *t && (int)n + 1 < most; t++)
        if ((*t > ' ' && *t < 127) || (*t == ' ' && n)) text[n++] = *t;
    text[n] = 0;
}

static void paste(void) {
    char *t = SDL_GetClipboardText();
    if (!t) return;
    type_in(t);
    SDL_free(t);
}

static void finish(int how) {
    state = how;
    SDL_StopTextInput();
    controls_ignore_held();
    settings_save();
}

int typing_event(const SDL_Event *e) {
    if (state != TYPING) return 0;
    if (e->type == SDL_TEXTINPUT)
        type_in(e->text.text);
    else if (e->type != SDL_KEYDOWN)
        return 0;
    else
        switch (e->key.keysym.sym) {
        case SDLK_BACKSPACE:
            if (text[0]) text[strlen(text) - 1] = 0;
            break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER: finish(DONE); break;
        case SDLK_ESCAPE: finish(GIVEN_UP); break;
        case SDLK_v:
            if (e->key.keysym.mod & KMOD_CTRL) paste();
            break;
        default: break;
        }
    return 1;
}
