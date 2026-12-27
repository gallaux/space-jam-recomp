/* The game's picture in the window: with OpenGL (video.c), or plainly where there is none. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "enhance.h"
#include "video.h"
#include "wide.h"
#include "app.h"

#define TITLE_W      320
#define FILTER_LINES 240 /* filters want the picture's own lines, or the television's */
#define SHOT_EVERY   100

enum { SHAPE_TV, SHAPE_SQUARE, SHAPE_STRETCH }; /* setting[S_SHAPE] */

static int has_gl;
static SDL_Renderer *renderer; /* without OpenGL */
static SDL_Texture *texture;
static int filtered; /* a filter or an upscaler draws the picture */

/* The last picture: 200 lines, or ENH_H; TITLE_W pixels wide, or WIDE_W in a wide match. */
static uint32_t picture[ENH_W * ENH_H];
static int picture_w = TITLE_W, picture_h;

/* ------------------------------------------------------------------ the window */
static void first_size(int *w, int *h) { /* 960 lines of picture, or what there is room for */
    const int wide = !setting[S_WIDE];
    SDL_Rect room;
    *h = 960;
    if (!SDL_GetDisplayUsableBounds(0, &room))
        while (*h > 400 && (*h > room.h - 40 || (wide ? *h * 16 / 9 : *h * 4 / 3) > room.w)) *h -= 40;
    *w = wide ? *h * 16 / 9 : *h * 4 / 3;
}

static SDL_Window *open_window(uint32_t more) {
    int w, h;
    first_size(&w, &h);
    return SDL_CreateWindow("Space Jam", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h,
                            SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | more);
}

int screen_open(void) {
    window = open_window(SDL_WINDOW_OPENGL);
    if ((has_gl = window && video_open(window))) return 1;
    fprintf(stderr, "no OpenGL 3.3: %s\n", SDL_GetError()); /* the picture without filters or menu */
    if (window) SDL_DestroyWindow(window);
    window = open_window(0);
    renderer = window ? SDL_CreateRenderer(window, -1, 0) : NULL;
    texture = renderer
                  ? SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, TITLE_W, 200)
                  : NULL;
    return texture != NULL;
}

int screen_has_menu(void) { return has_gl; }

/* Where the picture goes in a window w x h. */
static SDL_Rect place(int w, int h) {
    const int square = setting[S_SHAPE] == SHAPE_SQUARE; /* 320 x 200 was shown at 4:3 */
    const int across = picture_w * (square ? 8 : 4), down = TITLE_W * (square ? 5 : 3);
    SDL_Rect r = {0, 0, w, h};
    if (setting[S_SHAPE] != SHAPE_STRETCH) {
        if (w * down > h * across)
            r.w = h * across / down;
        else
            r.h = w * down / across;
    }
    if (setting[S_WHOLE] && r.h >= 200) { /* each line as high as the others */
        const int whole = r.h / 200 * 200;
        r.w = r.w * whole / r.h;
        r.h = whole;
    }
    r.x = (w - r.w) / 2;
    r.y = (h - r.h) / 2;
    return r;
}

static SDL_Rect place_now(void) {
    int w, h;
    SDL_GL_GetDrawableSize(window, &w, &h);
    return place(w, h);
}

static const Glass *glass_at(GlassMemory *memory, int w, SDL_Rect where) {
    int W, H;
    if (!filtered) return NULL;
    SDL_GL_GetDrawableSize(window, &W, &H);
    return glass_of(memory, w, where, W, H);
}

int screen_to_pixels(int x, int y, float *across, float *down) {
    int w, h, W, H;
    SDL_GetWindowSize(window, &w, &h);
    SDL_GL_GetDrawableSize(window, &W, &H);
    if (w <= 0 || h <= 0) return 0;
    *across = (float)x * (float)W / (float)w;
    *down = (float)y * (float)H / (float)h;
    return 1;
}

int screen_to_game(int x, int y, float *game_x, float *game_y) {
    static GlassMemory memory;
    const Glass *glass;
    float across, down;
    SDL_Rect r;
    if (!screen_to_pixels(x, y, &across, &down)) return 0;
    r = place_now();
    glass = glass_at(&memory, picture_w, r);
    if (glass && across >= 0 && down >= 0 && across < (float)glass->W && down < (float)glass->H) {
        const int16_t *moved = glass->from + 2 * ((size_t)down * (size_t)glass->W + (size_t)across);
        across += (float)moved[0] / 16;
        down += (float)moved[1] / 16;
    }
    *game_x = (across - (float)r.x) * TITLE_W / (float)r.w;
    *game_y = (down - (float)r.y) * 200 / (float)r.h;
    return 1;
}

/* ------------------------------------------------------------------ the picture */
static void take_plain(void) {
    uint32_t palette[256];
    int i;
    for (i = 0; i < 256; i++) {
        const uint8_t *c = vga_dac + 3 * i;
        palette[i] = 0xff000000u | (uint32_t)(c[0] * 255 / 63) << 16 | (uint32_t)(c[1] * 255 / 63) << 8 |
                     (uint32_t)(c[2] * 255 / 63);
    }
    for (i = 0; i < 64000; i++) picture[i] = vga_mode == 0x13 ? palette[M[VGA_BASE + i]] : 0xff000000u;
}

void screen_take(void) {
    int wide;
    picture_w = TITLE_W;
    picture_h = ENH_H;
    if (enhance_loading(picture)) return;
    if (has_gl && (wide = wide_picture(picture))) {
        picture_w = wide;
        picture_h = 200;
        return;
    }
    if (enhance_picture(picture)) return;
    picture_h = 200;
    take_plain();
}

/* 1200 lines to 240: the average of each five. */
static const uint32_t *for_filter(void) {
    static uint32_t lines[TITLE_W * FILTER_LINES];
    int x, y, k;
    for (y = 0; y < FILTER_LINES; y++)
        for (x = 0; x < TITLE_W; x++) {
            const uint32_t *p = picture + y * ENH_PER_CONSOLE_LINE * TITLE_W + x;
            uint32_t r = 0, g = 0, b = 0;
            for (k = 0; k < ENH_PER_CONSOLE_LINE; k++, p += TITLE_W) {
                r += *p >> 16 & 255;
                g += *p >> 8 & 255;
                b += *p & 255;
            }
            lines[y * TITLE_W + x] = 0xff000000u | r / ENH_PER_CONSOLE_LINE << 16 | g / ENH_PER_CONSOLE_LINE << 8 |
                                     b / ENH_PER_CONSOLE_LINE;
        }
    return lines;
}

static void draw(void) {
    if (filtered && picture_h == ENH_H)
        video_draw(for_filter(), picture_w, FILTER_LINES, place_now(), setting[S_SCALING], 1);
    else
        video_draw(picture, picture_w, picture_h, place_now(), setting[S_SCALING], filtered);
}

void screen_rest(void) {
    video_draw(picture, picture_w, picture_h ? picture_h : 200, place_now(), setting[S_SCALING], 0);
    video_swap();
}

static void present_plainly(void) {
    SDL_Rect r;
    int w, h, y;
    if (picture_h == ENH_H)
        for (y = 0; y < 200; y++)
            memmove(picture + y * TITLE_W, picture + (y * ENH_PER_DOS_LINE + ENH_PER_DOS_LINE / 2) * TITLE_W,
                    TITLE_W * sizeof *picture);
    SDL_UpdateTexture(texture, NULL, picture, TITLE_W * sizeof *picture);
    SDL_GetRendererOutputSize(renderer, &w, &h);
    r = place(w, h);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, texture, NULL, &r);
    SDL_RenderPresent(renderer);
}

void screen_present(const char *text) {
    static GlassMemory memory;
    screen_take();
    if (!has_gl) {
        present_plainly();
        return;
    }
    if (text) menu_glass(glass_at(&memory, picture_w, place_now())); /* first: it draws other things */
    draw();
    if (text) {
        int w, h;
        uint32_t *p = video_read(&w, &h);
        menu_say(p, w, h, text);
        video_over(p, w, h);
    }
    if (script_shots && frame % SHOT_EVERY == 0) {
        char name[40];
        int w, h;
        const uint32_t *p = video_read(&w, &h);
        snprintf(name, sizeof name, "w%05u", frame);
        screen_shot(p, w, h, name);
    }
    video_swap();
}

/* ------------------------------------------------------------------ the settings menu */
/* Its television goes through the same filter as the main menu. It stands still, so once is enough. */
static const uint32_t *television(const uint32_t *board, SDL_Rect where, int w, int h) {
    static uint32_t *shown;
    static int key[6];
    const int now[6] = {w, h, setting[S_FILTER], setting[S_UPSCALE], setting[S_SCALING], 1 + filtered};
    const size_t size = (size_t)w * (size_t)h * 4;
    int i;
    if (!memcmp(key, now, sizeof key)) return shown;
    for (i = 0; i < (filtered ? 4 : 1); i++) /* some filters look back at the pictures before */
        video_draw(board, TITLE_W, FILTER_LINES, where, setting[S_SCALING], filtered);
    free(shown);
    if ((shown = malloc(size))) {
        memcpy(shown, video_read(&w, &h), size);
        memcpy(key, now, sizeof key);
    }
    return shown;
}

void screen_menu(const char *shot) {
    static GlassMemory memory;
    const uint32_t *board;
    uint32_t *p;
    SDL_Rect r;
    int w, h;
    SDL_GL_GetDrawableSize(window, &w, &h);
    board = menu_board(w, h, &r.x, &r.y, &r.w, &r.h);
    menu_television(board ? television(board, r, w, h) : NULL);
    menu_glass(board ? glass_at(&memory, TITLE_W, r) : NULL);
    draw();
    p = video_read(&w, &h);
    menu_draw(p, w, h);
    video_over(p, w, h);
    if (shot && script_shots) screen_shot(p, w, h, shot);
    video_swap();
}

void screen_apply_filter(void) {
    char path[900];
    const char *preset = settings_shader(), *why_not;
    if (!has_gl) return;
    snprintf(path, sizeof path, "%sshaders/%s", base_dir, preset ? preset : "");
    why_not = video_filter(preset ? path : NULL);
    filtered = preset && !why_not;
    if (!why_not) return;
    menu_note(why_not);
    video_filter(NULL);
    setting[setting[S_FILTER] ? S_FILTER : S_UPSCALE] = 0;
}

void screen_shot(const uint32_t *rgba, int w, int h, const char *name) {
    SDL_Surface *with_alpha =
        SDL_CreateRGBSurfaceWithFormatFrom((void *)rgba, w, h, 32, w * 4, SDL_PIXELFORMAT_ABGR8888);
    SDL_Surface *plain = with_alpha ? SDL_ConvertSurfaceFormat(with_alpha, SDL_PIXELFORMAT_BGR24, 0) : NULL;
    char path[700];
    snprintf(path, sizeof path, "%s/%s.bmp", script_shots, name);
    if (plain) SDL_SaveBMP(plain, path);
    SDL_FreeSurface(plain);
    SDL_FreeSurface(with_alpha);
}
