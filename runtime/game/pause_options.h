/* "Options" in the pause menu (pause_options.c). */
#pragma once
#include <stdint.h>

#define PANEL_W 190
#define PANEL_H 112

/* The menu as it was drawn last, for showing it in other colours (picture/pause_menu.c). */
typedef struct {
    int there;
    int x, y; /* of the panel */
    const uint8_t *panel;
    int gun_x, gun_y, gun_w, gun_h; /* the pointer */
    uint8_t behind[320 * 200];      /* the screen without the menu */
} PauseDrawn;

extern PauseDrawn pause_drawn;

void pause_options_init(void);
int pause_draws_panel(void);    /* 0x2718c draws a picture: is it the menu? 1 = drawn */
void pause_moves_pointer(void); /* 0x26918 does: if it is the menu's pointer, to its line */
