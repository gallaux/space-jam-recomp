/* PlayStation STR videos: MDEC pictures and XA ADPCM sound, in 2336-byte sectors. */
#pragma once
#include <stdint.h>
typedef struct Str Str;
Str *str_open(const char *path);
void str_close(Str *s);
int str_frames(const Str *s);
void str_size(const Str *s, int *w, int *h);
const uint32_t *str_picture(Str *s, int frame);      /* 0xffRRGGBB */
/* XA sound of one channel (-1 = any): decodes everything, 16 bits, interleaved; caller frees */
int16_t *xa_decode(const char *path, int channel, int *rate, int *channels, uint32_t *frames);
