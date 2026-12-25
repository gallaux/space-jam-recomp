/* The online screens, inside the game (its main menu's Network Play), and what they need from the program around it. */
#pragma once
extern char online_name[16], online_address[64];    /* the player's own, and the address last joined: kept in settings.ini */
extern int online_people;                           /* 1 or 2 at this machine */
extern int online_forward;                          /* hosting: ask the router to let players in (UPnP, NAT-PMP) */
extern int online_leave;                            /* the player here chose to leave the match */
/* typing: begin with a text; 1 = still typing, 0 = done, -1 = given up. `out` always holds what is typed so far. */
void host_text_begin(const char *now, int max);
int host_text(char *out, int max);
