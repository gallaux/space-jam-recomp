#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "costumes.h"
#include "costumes.inc"
#include "rt.h"
#define WHO (int)(sizeof worn / sizeof *worn)
int costumes_on;
static int there;

static struct {
    uint8_t pal[768];
    int n;
    const uint8_t **pose, *head;
} one[sizeof worn / sizeof *worn];

int costumes_worn(void) { return there && costumes_on; }

int costume_player(int set) { /* Bugs, Daffy, Elmer, Wile E., Taz, Sam, Sylvester: the order of costumes.inc */
    static const int8_t who[] = {0, 1, 5, -1, -1, -1, 6, 4, 3, -1, -1, -1, -1, -1, -1, -1, 2};
    return costumes_worn() && set >= 0 && set < (int)sizeof who ? who[set] : -1;
}

static int L16(const uint8_t *p) { return p[0] | p[1] << 8; }

void costumes_init(const char *dir) { /* for each: 16 colours, how many pictures, those, and the face: width,
                                         height, pixels */
    char name[800];
    FILE *f;
    long size, at = 6, i;
    uint8_t *all;
    int k;
    snprintf(name, sizeof name, "%s/snes/COSTUMES", dir);
    if (there || !(f = fopen(name, "rb"))) return;
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    rewind(f);
    all = malloc((size_t)size + 1);
    if (!all || fread(all, 1, (size_t)size, f) != (size_t)size) size = 0;
    fclose(f);
    if (size < 6 || memcmp(all, "BBALL3", 6)) return;
    for (k = 0; k < WHO; k++) {
        if (at + 50 > size) return;
        memcpy(one[k].pal, all + at, 48);
        one[k].n = L16(all + at + 48);
        at += 50;
        if (!(one[k].pose = calloc((size_t)one[k].n + 1, sizeof *one[k].pose))) return;
        for (i = 0; i <= one[k].n; i++) {
            if (at + 4 > size) return;
            if (i < one[k].n)
                one[k].pose[i] = all + at;
            else
                one[k].head = all + at;
            at += 4 + (long)L16(all + at) * L16(all + at + 2);
            if (at > size) return;
        }
    }
    there = 1;
    fprintf(stderr, "[better] costumes\n");
}

static void cloth(Cloth *c, const uint8_t *p, int who) {
    c->w = L16(p);
    c->h = L16(p + 2);
    c->px = p + 4;
    c->pal = one[who].pal;
}

/* the game shows this picture for long, and several poses take turns in it: which one now, or -1 */
static int turns(int who, int frame) {
    int i;
    for (i = 0; i < (int)(sizeof turning / sizeof *turning); i++)
        if (turning[i].who == who && turning[i].frame == frame)
            return turning[i].first + (int)(clock_now() * 60 / 1000000 / turning[i].every % turning[i].n);
    return -1;
}

int costume_pose(int who, int frame, Cloth *c, int *dx, int *dy) {
    const Worn *w;
    int t;
    if (frame < 0 || frame >= nworn[who]) return 0;
    if ((t = turns(who, frame)) >= 0 && turn[t].pose < one[who].n) {
        cloth(c, one[who].pose[turn[t].pose], who);
        *dx = turn[t].dx;
        *dy = turn[t].dy;
        return 1;
    }
    w = worn[who] + frame;
    if (w->pose == -2) {
        static const uint8_t none[4];
        cloth(c, none, who);
        *dx = *dy = 0;
        return 1;
    } /* out of sight */
    if (w->pose < 0 || w->pose >= one[who].n) return 0;
    cloth(c, one[who].pose[w->pose], who);
    *dx = w->dx;
    *dy = w->dy;
    return 1;
}

int costume_head(int face, Cloth *c) {
    static const int8_t who[] = {0, 3, 2, 1, 5, -1, -1, -1, -1, 6, 4};
    int k = costumes_worn() && face >= 0 && face < (int)sizeof who ? who[face] : -1;
    if (k < 0) return 0;
    cloth(c, one[k].head, k);
    return 1;
}

int costume_ball(int who, int frame, int *x, int *y) {
    int i;
    if ((i = turns(who, frame)) >= 0) {
        *x = turn[i].x;
        *y = turn[i].y;
        return 1;
    }
    for (i = 0; i < (int)(sizeof held / sizeof *held); i++)
        if (held[i].who == who && held[i].frame == frame) {
            *x = held[i].x;
            *y = held[i].y;
            return held[i].y == 127 ? 2 : 1;
        }
    return 0;
}
