/* Do the TV filters draw on this computer? filters PRESET.slangp... (librashader beside this program; check.py runs
 * it) Each one must load, and change a picture without blackening it. */
#define SDL_MAIN_HANDLED
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "video.h"

#ifdef _WIN32
#define APIENTRY_ __stdcall
#else
#define APIENTRY_
#endif

enum { W = 320, H = 240, SCALE = 2 };

static uint32_t picture[W * H];

/* how much of the picture is lit, and how much of it is not as before */
static double light(const uint32_t *px, const uint32_t *plain, int n, double *changed) {
    double sum = 0, other = 0;
    int i, c;
    for (i = 0; i < n; i++)
        for (c = 0; c < 24; c += 8) {
            const int v = px[i] >> c & 255, p = plain[i] >> c & 255;
            sum += v;
            other += abs(v - p) > 8;
        }
    *changed = other / (3.0 * n);
    return sum / (3.0 * n);
}

int main(int argc, char **argv) {
    SDL_Rect all = {0, 0, W * SCALE, H * SCALE};
    SDL_Window *window;
    const unsigned char *(APIENTRY_ * name)(unsigned);
    uint32_t *plain;
    double before, unused;
    int i, w, h, bad = 0;
    setvbuf(stdout, NULL, _IONBF, 0); /* GitHub shows how far it is */
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO)) return fprintf(stderr, "%s\n", SDL_GetError()), 2;
    window = SDL_CreateWindow("filters", 0, 0, all.w, all.h, SDL_WINDOW_OPENGL);
    if (!window || !video_open(window)) return fprintf(stderr, "no OpenGL 3.3: %s\n", SDL_GetError()), 2;
    *(void **)&name = SDL_GL_GetProcAddress("glGetString");
    printf("drawn by %s\n", (const char *)name(0x1F01));
    for (i = 0; i < W * H; i++)
        picture[i] = 0xff000000u | (i / 16 % 2 ? 0xe08030u : 0x3060c0u) ^ (i / W / 12 % 2 ? 0x204080u : 0);
    video_draw(picture, W, H, all, SCALE_SHARP, 0);
    if (!(plain = malloc((size_t)all.w * all.h * 4))) return 2;
    memcpy(plain, video_read(&w, &h), (size_t)all.w * all.h * 4);
    if (w != all.w || h != all.h) return fprintf(stderr, "window of %d x %d\n", w, h), 2;
    before = light(plain, plain, w * h, &unused);
    for (i = 1; i < argc; i++) {
        const uint32_t start = SDL_GetTicks();
        const char *why = video_filter(argv[i]);
        double after = 0, changed = 0;
        int frame, ok;
        for (frame = 0; !why && frame < 2; frame++) {
            video_draw(picture, W, H, all, SCALE_SHARP, 1);
            after = light(video_read(&w, &h), plain, w * h, &changed);
            video_swap();
        }
        ok = !why && after > before / 4 && changed > 0.05;
        printf("%s %s: light %.0f of %.0f, %.0f%% changed, %.1f s %s\n", ok ? "ok " : "BAD", argv[i], after, before,
               100 * changed, (SDL_GetTicks() - start) / 1000.0, why ? why : "");
        bad += !ok;
    }
    return bad || argc < 2;
}
