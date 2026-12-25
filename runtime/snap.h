/* The whole game as it is at a frame, kept in memory: online play goes back to a frame and runs it again (net.cpp). */
#pragma once
#include <stddef.h>
#include <stdint.h>
#define SNAPS 12                                    /* how many are kept */
void snap_region(void *p, size_t n);                /* at start: a variable that belongs to the game's state */
void snap_begin(void);                              /* once, before the game first runs: remember how everything starts */
void snap_restart(void);                            /* all as it was then, the memory empty */
void *snap_regions(void);                           /* a copy of all that was registered (wide.c) ... */
int snap_regions_back(const void *was);             /* ... and back to it: how many had changed */
void snap_reset(void);                              /* forget all; the next one is the first */
void snap_take(uint64_t frame);                     /* only between frames, in order */
int snap_back(uint64_t frame);                      /* 1 = the game is as it was; later ones are forgotten */
extern int snap_check;
uint32_t snap_hash(void);                           /* of the game's variables: equal on every machine */
