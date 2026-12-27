/* The pictures in SJ.DAT, one after another in IFF form ("FORM PBM "). docs/formats.md says which is which. */
#pragma once
#include <stdint.h>

typedef struct {
    int w, h;
    uint8_t *px; /* to be freed */
    uint8_t palette[768];
} DiscPicture;

int disc_picture(int number, DiscPicture *p); /* from 0; 0: there is none */
