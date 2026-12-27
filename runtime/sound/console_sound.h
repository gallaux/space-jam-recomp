/* Better music and commentary from the Saturn disc, and the PlayStation's match sounds. Each says 1 if it filled
 * `out` (stereo, SOUND_RATE) in place of the game's own. `at` counts frames since the sound began, and may go
 * back (online). Volumes are of 127. */
#pragma once
#include <stdint.h>
int console_music(int track, uint32_t at, int volume, int16_t *out, int frames);
int console_speech(int bank_size, int number, uint32_t at, int volume, int16_t *out, int frames);
/* A whole song where the menus repeat 2.5 seconds. It is on the DOS disc too. */
void menu_song_init(const char *data_dir);
int menu_song_play(uint32_t at, int volume, int16_t *out, int frames);
#define MENU_SONGS 5
extern int menu_song;                                        /* 0 to 4, or MENU_SONGS: as it was */
#define CONSOLE_RATE 15762                                   /* of these: a pitch of 1464, where 4096 is 44100 */
const int16_t *console_match_sound(int number, int *frames); /* NULL: the game's own */
