/* Online play for 2 to 4 people at 2 to 4 machines, with rollback. Every machine runs the whole game with everybody's
 * controls; those not yet arrived are guessed, and a wrong guess is put right by going back (snap.c) and running again. */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define NET_PORT 7996
/* what a player holds, for both ways the game may read it: which one counts depends on the screen of that very frame */
enum { RAW_UP = 1, RAW_DOWN = 2, RAW_LEFT = 4, RAW_RIGHT = 8, RAW_PASS = 0x10, RAW_SHOOT = 0x20, RAW_TURBO = 0x40, RAW_SWITCH = 0x80, RAW_PAUSE = 0x100,
       RAW_CONFIRM = 0x200, RAW_CANCEL = 0x400, RAW_START = 0x800 };
typedef struct {
    int hosting, players, people;                   /* players in the match (hosting), people at this machine (1 or 2) */
    int port, delay, forward;                       /* delay: frames; forward: ask the router to let players in */
    const char *address;                            /* joining: "ADDRESS[:PORT]", or "" = look on this network */
    const char *name;                               /* shown to the others */
    int lag, jitter, loss;                          /* tests: ms, ms, percent */
} NetOptions;
int net_open(const NetOptions *o, const char *data_dir);   /* 0: net_text() says why not */
int net_waiting(void);                              /* call often. 1 = everybody is here, 0 = not yet, -1 = failed */
const char *net_text(void);                         /* what is going on, or why it ended */
const char *net_address(void);                      /* hosting: where the others join, known so far */
/* the lobby: everybody who is here so far, in the order they will play */
typedef struct { char name[16]; int here; } NetPlayer;      /* here: at this machine */
int net_players(NetPlayer out[4]);
int net_player_here(int player);                     /* is this player (from 0) at this machine? */
void net_start(void);                               /* hosting: begin with those who are here (2 at least) */
/* matches waiting for players on this network */
typedef struct { char name[16], address[64]; int players; } NetGame;
int net_search(int on);                             /* look for them, or stop */
int net_games(NetGame out[6]);
void net_put_files(void);
int net_game(void);                                 /* the lobby: what will be played, 0 = a match, or a mini-game (rt.h) */
uint32_t net_cheats(void);                          /* the host's, for the match (game.c) */
int net_on(void);                                   /* a match was agreed; the game runs through it */
int net_booting(void);                              /* the start-up everybody runs alone, unseen */
/* Between two frames of the game. ready: 0 = wait a little and ask again. frame: then exactly once, before the game goes on. */
int net_ready(void);
void net_frame(const uint16_t raw[2]);
int net_final(void);                                /* everything run so far is certain */
void net_close(void);
void net_stats(int *ping, int *rollbacks, int *deepest);
const char *net_ended(void);                        /* NULL while it goes on */
uint32_t net_last_hash(uint32_t *frame);            /* tests */
#ifdef __cplusplus
}
#endif
