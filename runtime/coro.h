/* Stackful coroutines whose stacks can be copied and put back, for rewinding the game (snap.c).
 * Number 0 is the host program, 1 the game, CORO_TASK + n the game's own tasks (tasks.c). */
#pragma once
#include <stddef.h>
#include <stdint.h>
#define CORO_HOST 0
#define CORO_GAME 1
#define CORO_TASK 2
#define NCORO (CORO_TASK + 300)
int coro_new(int c, void (*fn)(int), int arg);     /* fn must never return; 0 = no memory */
void coro_run(int c);                               /* from the game: run task c until it yields */
void coro_yield(void);                              /* from a task: back to the game */
void coro_free(int c);
void coro_to_host(void);                            /* from the game or a task: let the host run */
void coro_to_game(void);                            /* from the host: go on where that was */
/* the live part of every stack */
void coro_reset(void);                              /* from the host: none has ever run */
size_t coro_save(uint8_t *out, size_t max);         /* bytes needed; written if they fit */
void coro_restore(const uint8_t *in);
