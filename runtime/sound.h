#pragma once
#include <stdint.h>
#define SOUND_RATE 44100
#define SOUND_MAX_FRAMES 4096
void sound_mix(int16_t *out, int frames);   /* stereo, SOUND_RATE; advances the voices */
int sound_due(void);
void sound_speech(int bank, int line);      /* the game starts saying this line; bank 0 = silence */
extern int sound_quiet;                     /* frames run again after a rewind: nobody hears them */
uint32_t sound_hash(uint32_t h);
extern int sound_hushed;                    /* the sound being started is not to be heard; the game sees no difference */
extern unsigned sound_started;              /* statistics */
