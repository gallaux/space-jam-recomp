/* "Options" in the pause menu (pause_options.c). */
#pragma once

void pause_options_init(void);
int pause_draws_panel(void);    /* 0x2718c draws a picture: is it the menu? 1 = drawn */
void pause_moves_pointer(void); /* 0x26918 does: if it is the menu's pointer, to its line */
