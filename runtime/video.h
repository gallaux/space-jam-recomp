/* The window's picture, through OpenGL 3.3: scaling, RetroArch filters (.slangp presets, by librashader, a library beside
 * the program: without it there are no filters), and the settings menu on top. */
#pragma once
#include <SDL.h>
#include <stdint.h>
int video_open(SDL_Window *win);                                /* 0: no OpenGL 3.3 */
const char *video_filter(const char *preset);                   /* NULL = none; returns why not, or NULL */
enum { SCALE_SHARP, SCALE_SMOOTH, SCALE_RAW };
/* 0xffRRGGBB pixels, first row on top, into the rectangle; the rest of the window is black */
void video_draw(const uint32_t *px, int w, int h, SDL_Rect where, int scaling, int filtered);
uint32_t *video_read(int *w, int *h);                           /* what is drawn so far: R, G, B, A bytes, first row on top */
void video_over(const uint32_t *rgba, int w, int h);            /* the same layout, over the whole window */
void video_vsync(int on);
void video_swap(void);
