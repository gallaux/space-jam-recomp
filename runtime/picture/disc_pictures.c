#include "disc_pictures.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "consoles.h"
#include "rt.h"

static uint32_t be(const uint8_t *p, int n) {
    uint32_t v = 0;
    while (n--) v = v << 8 | *p++;
    return v;
}

/* Runs: 0 to 127, that many and one more bytes; 129 to 255, the next byte 257 less that many times. */
static void unpack(uint8_t *to, size_t size, const uint8_t *from, const uint8_t *end) {
    size_t at = 0;
    while (from < end && at < size) {
        int n = *from++;
        if (n < 128) {
            for (n++; n && from < end && at < size; n--) to[at++] = *from++;
        } else if (n > 128 && from < end) {
            for (n = 257 - n; n && at < size; n--) to[at++] = *from;
            from++;
        }
    }
}

static int read_picture(const uint8_t *form, const uint8_t *file_end, DiscPicture *p) {
    const uint8_t *chunk = form + 12, *end = form + 8 + be(form + 4, 4);
    int packed = 0;
    memset(p, 0, sizeof *p);
    if (end > file_end) return 0;
    while (chunk + 8 <= end) {
        const uint32_t n = be(chunk + 4, 4);
        const uint8_t *data = chunk + 8;
        if (n > (uint32_t)(end - data)) break;
        if (!memcmp(chunk, "BMHD", 4) && n > 10) {
            p->w = (int)be(data, 2);
            p->h = (int)be(data + 2, 2);
            packed = data[10];
        } else if (!memcmp(chunk, "CMAP", 4))
            memcpy(p->palette, data, n < 768 ? n : 768);
        else if (!memcmp(chunk, "BODY", 4) && p->w > 0 && p->h > 0 && !p->px) {
            const size_t size = (size_t)p->w * (size_t)p->h;
            if (!(p->px = calloc(size, 1))) return 0;
            if (packed)
                unpack(p->px, size, data, data + n);
            else
                memcpy(p->px, data, n < size ? n : size);
        }
        chunk = data + n + (n & 1);
    }
    return p->px != NULL;
}

int disc_picture(int number, DiscPicture *p) {
    static uint8_t *file; /* kept: 3.5 MB */
    static long size;
    const uint8_t *at, *end;
    char path[900];
    if (!file) {
        snprintf(path, sizeof path, "%s/SJ.DAT", rt_cfg.cd_dir);
        if (!(file = load_file(path, &size))) return 0;
    }
    end = file + size;
    for (at = file; at + 12 < end;) {
        if (memcmp(at, "FORM", 4)) {
            at++;
            continue;
        }
        if (!number--) return read_picture(at, end, p);
        at += 8 + be(at + 4, 4);
    }
    return 0;
}
