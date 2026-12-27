#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "rt.h"
#include "consoles.h"

char saturn_dir[600], psx_dir[600];
uint32_t palette_now[256];

static int is_there(const char *dir, const char *file) {
    char path[700];
    FILE *f;
    snprintf(path, sizeof path, "%s/%s", dir, file);
    f = fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}

void consoles_find(const char *dir) {
    snprintf(saturn_dir, sizeof saturn_dir, "%s/saturn", dir);
    snprintf(psx_dir, sizeof psx_dir, "%s/psx", dir);
    if (!is_there(saturn_dir, "data/AAAAAADF")) saturn_dir[0] = 0;
    if (!is_there(psx_dir, "pic/TOONWIN")) psx_dir[0] = 0;
    fprintf(stderr, "[better] Saturn content: %s, PlayStation content: %s\n", saturn_dir[0] ? "yes" : "no",
            psx_dir[0] ? "yes" : "no");
}

int consoles_there(void) { return saturn_dir[0] || psx_dir[0]; }

/* ------------------------------------------------------------------ files */
uint32_t le16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }

uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }

uint8_t *load_file(const char *path, long *size) {
    FILE *f = fopen(path, "rb");
    uint8_t *data;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *size = ftell(f);
    rewind(f);
    data = malloc((size_t)*size + 1);
    if (data && fread(data, 1, (size_t)*size, f) != (size_t)*size) {
        free(data);
        data = NULL;
    }
    fclose(f);
    return data;
}

static uint32_t rgb_of_15_bits(int v) { /* red lowest, as both consoles have it */
    uint32_t r = v & 31, g = v >> 5 & 31, b = v >> 10 & 31;
    return (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
}

static int be16(const uint8_t *p) { return p[0] << 8 | p[1]; }

uint32_t *load_screen(const char *name) {
    char path[700];
    long size = 0;
    uint8_t *data;
    uint32_t *px = NULL;
    int x, y, line;
    const int psx = name && name[0] == 'p';
    if (!name || !(psx ? psx_dir : saturn_dir)[0]) return NULL;
    snprintf(path, sizeof path, psx ? "%s/pic/%s" : "%s/data/AAAAAA%s", psx ? psx_dir : saturn_dir, name + 2);
    if (!(data = load_file(path, &size))) return NULL;
    line = size == 2 * CONSOLE_PIXELS ? SCREEN_W : size == 2 * 512 * CONSOLE_H ? 512 : 0;
    if (line && (px = malloc(CONSOLE_PIXELS * sizeof *px)))
        for (y = 0; y < CONSOLE_H; y++)
            for (x = 0; x < SCREEN_W; x++) {
                int v = be16(data + 2 * (y * line + x));
                px[y * SCREEN_W + x] = (v & 0x8000 ? 0xff000000u : 0) | rgb_of_15_bits(v);
            }
    free(data);
    return px;
}

uint32_t *load_psx_picture(const char *name, int w, int h) {
    char path[700];
    long size = 0;
    uint8_t *data;
    uint32_t *px = NULL;
    int i;
    if (!psx_dir[0]) return NULL;
    snprintf(path, sizeof path, "%s/pic/%s", psx_dir, name);
    data = load_file(path, &size);
    if (data && size == w * h * 2 && (px = malloc((size_t)(w * h) * sizeof *px)))
        for (i = 0; i < w * h; i++) {
            int v = be16(data + 2 * i);
            px[i] = v & 0x7fff ? 0xff000000u | rgb_of_15_bits(v) : 0;
        }
    free(data);
    return px;
}

uint8_t *load_art(const char *data_dir, const char *name, uint8_t *palette) {
    enum { HEADER = 54, PIXELS = 1078 };

    char path[700];
    long size = 0;
    uint8_t *bmp, *px = NULL;
    int y, i, k;
    snprintf(path, sizeof path, "%s/ART/%s.BMP", data_dir, name);
    if (!(bmp = load_file(path, &size))) return NULL;
    if (size >= PIXELS + SCREEN_PIXELS && le32(bmp + 18) == SCREEN_W && le32(bmp + 22) == SCREEN_H &&
        (px = malloc(SCREEN_PIXELS))) {
        for (y = 0; y < SCREEN_H; y++)
            memcpy(px + y * SCREEN_W, bmp + le32(bmp + 10) + (SCREEN_H - 1 - y) * SCREEN_W, SCREEN_W);
        for (i = 0; palette && i < 256; i++)
            for (k = 0; k < 3; k++) palette[i * 3 + k] = bmp[HEADER + i * 4 + 2 - k];
    }
    free(bmp);
    return px;
}

int same_ending(const char *path, const char *ending) {
    size_t n = strlen(path), k = strlen(ending), i;
    if (n < k) return 0;
    for (i = 0; i < k; i++)
        if ((path[n - k + i] | 32) != (ending[i] | 32)) return 0;
    return 1;
}

/* ------------------------------------------------------------------ colours */
void read_palette(void) {
    int i;
    for (i = 0; i < 256; i++) {
        const uint8_t *c = vga_dac + 3 * i;
        palette_now[i] = 0xff000000u | (uint32_t)(c[0] * 255 / 63) << 16 | (uint32_t)(c[1] * 255 / 63) << 8 |
                         (uint32_t)(c[2] * 255 / 63);
    }
}

uint32_t faded(uint32_t rgb, const int light[3]) {
    uint32_t out = 0xff000000u;
    int i;
    for (i = 0; i < 3; i++) {
        int shift = 16 - 8 * i, c = (int)(rgb >> shift & 255) * light[i] >> 8;
        out |= (uint32_t)(c > 255 ? 255 : c) << shift;
    }
    return out;
}

int furthest_channel(uint32_t a, uint32_t b) {
    int most = 0, shift;
    for (shift = 0; shift < 24; shift += 8) {
        int d = abs((int)(a >> shift & 255) - (int)(b >> shift & 255));
        if (d > most) most = d;
    }
    return most;
}

int colour_distance(uint32_t a, uint32_t b) {
    int all = 0, shift;
    for (shift = 0; shift < 24; shift += 8) all += abs((int)(a >> shift & 255) - (int)(b >> shift & 255));
    return all;
}

uint32_t sample_random(void) {
    static uint32_t state = 12345;
    state = state * 1103515245u + 12345u;
    return state >> 8;
}
