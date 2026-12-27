#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "settings.h"
#include "online_ui.h"
#include "net.h"
#include "rt.h"

#define DEFAULTS {[S_PADS] = 1, [S_SONG] = 5}
const int setting_default[NSETTING] = DEFAULTS;
int setting[NSETTING] = DEFAULTS, key_bind[NKEYS][NACT], pad_bind[4][NBTN];
static char file[800];

static const char *const filters[] = {
    "None",      "CRT Geom",           "CRT Lottes",       "CRT Royale",       "CRT Guest", "CRT Light",
    "Scanlines", "Scanlines (strong)", "Scanlines (OSSC)", "Scanlines (dark)", NULL};
static const char *const upscales[] = {"Off", "xBRZ", "ScaleFX", NULL};
static const char *const upscale_presets[] = {NULL, "edge-smoothing/xbrz/xbrz-freescale-multipass.slangp",
                                              "edge-smoothing/scalefx/scalefx.slangp"};
static const char *const presets[] = {NULL,
                                      "crt/crt-geom-mini.slangp",
                                      "crt/crt-lottes.slangp",
                                      "crt/crt-royale.slangp",
                                      "crt/crt-guest-advanced-fast.slangp",
                                      "crt/zfast-crt.slangp",
                                      "scanlines/scanline-fract.slangp",
                                      "pixel-art-scaling/sharp-bilinear-scanlines.slangp",
                                      "scanlines/ossc.slangp",
                                      "scanlines/integer-scaling-scanlines.slangp"};
static const char *const scalings[] = {"Sharp", "Bilinear", "Raw pixels", NULL};
static const char *const shapes[] = {"4:3, as on a TV", "Square pixels", "Fill the window", NULL};
static const char *const volumes[] = {"100%", "80%", "60%", "40%", "20%", "Off", NULL};
static const char *const best[] = {"Best available", "DOS original", NULL};
static const char *const songs[] = {"Song 1", "Song 2", "Song 3", "Song 4", "Song 5", "Short loop, as in 1996", NULL};
static const char *const on_off[] = {"On", "Off", NULL};
static const char *const shown[] = {"PC", "PlayStation", "Saturn", NULL};
static const char *const lettering[] = {"PC", "PlayStation", NULL};
static const char *const outlines[] = {"Off", "Solid", "Soft", NULL};
static const char *const shadows[] = {"See-through", "Solid", NULL};
static const char *const courts[] = {"Off",          "Any",        "Any, or the usual",
                                     "Carrot field", "Night dock", "Moon",
                                     "Western town", "Water",      "Desert",
                                     "City street",  NULL}; /* game.c */
const Feature feature[NSETTING] = {
    {P_DISPLAY, "Filter", "The look of an old TV. Royale is the finest and the slowest, Light the fastest.", filters},
    {P_DISPLAY, "Scaling", "Without filter or upscaling. Sharp: clean pixels. Bilinear: soft.", scalings},
    {P_DISPLAY, "Shape", "The game was made to be shown at 4:3.", shapes},
    {P_DISPLAY, "Whole-number size", "Every line equally tall, with a border around the picture.", NULL},
    {P_DISPLAY, "Full screen", "Also F11 or Alt + Enter.", NULL},
    {P_DISPLAY, "V-sync", "No tearing, but a little more delay.", NULL},
    {P_VERSIONS, "Pictures and videos", "Best available: from your Saturn and PlayStation discs.", best},
    {P_VERSIONS, "Music", "Best available: stereo music from the Saturn disc.", best},
    {P_VERSIONS, "Commentary", "Best available: CD-quality lines from the Saturn disc.", best},
    {P_SOUND, "Volume", "The whole game.", volumes},
    {P_VERSIONS, "Controllers shown", "The controllers on Select Team. Without their disc, the PC ones.", shown},
    {P_DISPLAY, "Widescreen", "Shows more of the court in matches.", on_off},
    {P_DISPLAY, "Upscaling", "Redraws the small picture with smooth outlines. A filter replaces it.", upscales},
    {P_VERSIONS, "Menu lettering", "The words of the main menu and options. PlayStation needs that disc.", lettering},
    {P_LOOKS, "Shadows", "Under Marvin, and under the players when you choose them.", shadows},
    {P_LOOKS, "Player outlines", "A dark line around the players in matches, as on PlayStation.", outlines},
    {P_LOOKS, "Extra ships",
     "Space Race: two of the PlayStation disc's seven, others each time. Off: the rocket and the car.", on_off},
    {P_SOUND, "Menu music", "What plays in the menus. The player selection keeps its short loop.", songs},
    {P_GAME, "Loading screen", "2.5 seconds before a match. Off: it starts at once. Online, the host's choice.",
     on_off},
    {P_LOOKS, "B-Ball costumes", "Seven players as on the SNES, in matches. Needs Looney Tunes B-Ball.", NULL},
    {P_CHEATS, "Big Tune Squad", "Giant toons.", NULL},
    {P_CHEATS, "Little Tune Squad", "Tiny toons.", NULL},
    {P_CHEATS, "Big Monstars", "Giant Monstars.", NULL},
    {P_CHEATS, "Little Monstars", "Tiny Monstars.", NULL},
    {P_CHEATS, "Always make the shot", "Every shot goes in.", NULL},
    {P_CHEATS, "Always dunk", "Shots become dunks.", NULL},
    {P_CHEATS, "Fadeaways", "Shots are taken leaning back.", NULL},
    {P_CHEATS, "Super push", "Stronger pushes.", NULL},
    {P_CHEATS, "Super jump", "Higher jumps.", NULL},
    {P_CHEATS, "Endless turbo", "Turbo never runs out.", NULL},
    {P_CHEATS, "Turbo fly", "Turbo in the air.", NULL},
    {P_CHEATS, "Low gravity", "Everything falls more slowly.", NULL},
    {P_CHEATS, "Fast game", "Everything goes faster.", NULL},
    {P_CHEATS, "No shot clock", "Take all the time you want.", NULL},
    {P_CHEATS, "No inbounds", "No throw-in after a basket.", NULL},
    {P_LOOKS, "Hidden courts", "From the next match on. Any: a different one each time.", courts},
    {P_CHEATS, "No AI", "The computer players stand still.", NULL},
};
static const char *const ini_name[NSETTING] = {
    "filter",      "scaling",      "shape",        "whole_size",      "fullscreen",
    "vsync",       "pictures",     "music",        "commentary",      "volume",
    "controllers", "widescreen",   "upscaler",     "lettering",       "shadows",
    "outlines",    "race_ships",   "menu_music",   "loading_screen",  "bball_costumes",
    "big_toons",   "little_toons", "big_monstars", "little_monstars", "alwaysmakeshot",
    "alwaysdunk",  "fadeaways",    "superpush",    "superjump",       "endlessturbo",
    "turbofly",    "lowgrav",      "fastgame",     "noshotclock",     "noinbounds",
    "courts",      "noai"};

static int choices(int s) {
    int n = 0;
    if (!feature[s].choices) return 2;
    while (feature[s].choices[n]) n++;
    return n;
}

const char *settings_shader(void) {
    return setting[S_FILTER] ? presets[setting[S_FILTER]] : upscale_presets[setting[S_UPSCALE]];
}

int settings_filters(void) { return (int)(sizeof presets / sizeof *presets); }

int settings_percent(void) { return 100 - 20 * setting[S_VOLUME]; }

void settings_load(const char *save_dir) {
    char line[200], name[60];
    int v, a, b, i;
    FILE *f;
    snprintf(file, sizeof file, "%s/settings.ini", save_dir);
    if (!(f = fopen(file, "r"))) return;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "key%d.%d = %d", &a, &b, &v) == 3) {
            if (a >= 1 && a <= NKEYS && b >= 0 && b < NACT && v >= 0 && v < SDL_NUM_SCANCODES) key_bind[a - 1][b] = v;
        } else if (sscanf(line, "pad%d.%d = %d", &a, &b, &v) == 3) {
            if (a >= 1 && a <= 4 && b >= 0 && b < NBTN && v >= 0 && v < BIND_TRIGGER + SDL_CONTROLLER_AXIS_MAX)
                pad_bind[a - 1][b] = v;
        } else if (sscanf(line, "online_name = %15[A-Za-z0-9 ]", online_name) == 1 ||
                   sscanf(line, "online_address = %63s", online_address) == 1) {
        } else if (sscanf(line, "online_people = %d", &v) == 1)
            online_people = v == 2 ? 2 : 1;
        else if (sscanf(line, "%59s = %d", name, &v) == 2)
            for (i = 0; i < NSETTING; i++)
                if (!strcmp(name, ini_name[i]) && v >= 0 && v < choices(i)) setting[i] = v;
    }
    fclose(f);
}

void settings_save(void) {
    FILE *f = file[0] ? fopen(file, "w") : NULL;
    int i, j;
    if (!f) return;
    for (i = 0; i < NSETTING; i++) fprintf(f, "%s = %d\n", ini_name[i], setting[i]);
    fprintf(f, "online_name = %s\nonline_people = %d\n", online_name, online_people);
    if (online_address[0]) fprintf(f, "online_address = %s\n", online_address);
    for (i = 0; i < NKEYS; i++)
        for (j = 0; j < NACT; j++)
            if (key_bind[i][j]) fprintf(f, "key%d.%d = %d\n", i + 1, j, key_bind[i][j]);
    for (i = 0; i < 4; i++)
        for (j = 0; j < NBTN; j++)
            if (pad_bind[i][j]) fprintf(f, "pad%d.%d = %d\n", i + 1, j, pad_bind[i][j]);
    fclose(f);
}
