/* The game's files. They are only read; what it writes (settings, saves) goes to a folder of its own. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <strings.h>
#include <sys/mman.h>
#include <unistd.h>
#endif
#include "dos.h"
#include "rt.h"
#include "sprites.h"
#include "enhance.h"
#include "snap.h"

#define NFILES    40
#define FILE_DATE ((16 << 9) | (1 << 5) | 1) /* 1 January 1996 */
/* Whole files, kept once opened: an open file is then only a number and a place in it, which can be rewound.
 */
#define NOBJ 200

static struct {
    char path[300];
    const uint8_t *map;
    uint8_t *own;
    size_t size, max;
} obj[NOBJ]; /* map: as on the disc; own: written by the game */

static int nobj;

static struct {
    int obj;
    uint32_t pos;
    int writable;
} files[NFILES]; /* obj: its place + 1 */

uint32_t dta;

void read_str(uint32_t a, char *out, size_t n) {
    size_t i;
    for (i = 0; i + 1 < n; i++) {
        out[i] = (char)RD8(a + (uint32_t)i);
        if (!out[i]) break;
    }
    out[n - 1] = 0;
}

/* The host path of an existing file, its case corrected if need be; 0 if there is none. Outside Windows names
 * differ by case: the game asks for "SPEECH\X.WAV" and the disc may show lower case. Each missing part is
 * then looked for in its folder, whatever the case (same length, so it is corrected in place). */
int path_nocase(char *p) {
    struct stat st;
    if (stat(p, &st) == 0) return 1;
#ifndef _WIN32
    {
        char *s = p, parent[700];
        while (*s == '/') s++;
        while (*s) {
            char *slash = strchr(s, '/');
            if (slash) *slash = 0;
            if (stat(p, &st) != 0) { /* p ends at this part: look for it */
                size_t n = (size_t)(s - p);
                DIR *d;
                struct dirent *e;
                int found = 0;
                if (n >= sizeof parent)
                    found = -1;
                else if (n == 0)
                    snprintf(parent, sizeof parent, ".");
                else {
                    memcpy(parent, p, n);
                    parent[n] = 0;
                }
                if (!found && (d = opendir(parent)) != NULL) {
                    while ((e = readdir(d)) != NULL)
                        if (!strcasecmp(e->d_name, s)) {
                            memcpy(s, e->d_name, strlen(s));
                            found = 1;
                            break;
                        }
                    closedir(d);
                }
                if (found != 1) {
                    if (slash) *slash = '/';
                    return 0;
                }
            }
            if (!slash) return 1;
            *slash = '/';
            s = slash + 1;
            while (*s == '/') s++;
        }
        return 1;
    }
#else
    return 0;
#endif
}

/* DOS path -> host path. Every drive and the install folder map to the data extracted from the ISO,
 * read-only. Files the game writes (sj.cfg, saves) live in save_dir and take precedence when read back. */
int dos_map_path(const char *dos, char *out, size_t n, int for_write) {
    char p[260], *s = p;
    size_t k;
    for (k = 0; dos[k] && k + 1 < sizeof p; k++) p[k] = (char)toupper((unsigned char)(dos[k] == '\\' ? '/' : dos[k]));
    p[k] = 0;
    if (s[0] && s[1] == ':') s += 2;
    while (*s == '/') s++;
    if (!strncmp(s, "ACCLAIM/SPACEJAM/", 17)) s += 17;
    if (strstr(s, "..") || strchr(s, ':')) return 0;
    if (!strchr(s, '/')) {
        snprintf(out, n, "%s/%s", rt_cfg.save_dir, s);
        if (for_write || path_nocase(out)) return 1;
    } else if (for_write)
        return 0;
    snprintf(out, n, "%s/%s", rt_cfg.cd_dir, s);
    return path_nocase(out);
}

static const uint8_t *map_file(const char *path, size_t *n) {
#ifdef _WIN32
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL), m;
    LARGE_INTEGER z;
    const uint8_t *p = NULL;
    if (f == INVALID_HANDLE_VALUE) return NULL;
    if (GetFileSizeEx(f, &z) && z.QuadPart > 0 && (m = CreateFileMappingA(f, NULL, PAGE_READONLY, 0, 0, NULL))) {
        p = MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0);
        CloseHandle(m);
        *n = (size_t)z.QuadPart;
    }
    CloseHandle(f);
    return p;
#else
    int f = open(path, O_RDONLY);
    struct stat st;
    void *p = MAP_FAILED;
    if (f < 0) return NULL;
    if (!fstat(f, &st) && st.st_size > 0) {
        p = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, f, 0);
        *n = (size_t)st.st_size;
    }
    close(f);
    return p == MAP_FAILED ? NULL : p;
#endif
}

static int find_obj(const char *path) {
    int i;
    for (i = 0; i < nobj; i++)
        if (!strcmp(obj[i].path, path)) return i;
    return -1;
}

static int new_obj(const char *path) {
    if (nobj == NOBJ) rt_fatal("too many files");
    snprintf(obj[nobj].path, sizeof obj[nobj].path, "%s", path);
    return nobj++;
}

static void own_put(int o, size_t at, const uint8_t *d, size_t n) {
    if (at + n > obj[o].max) {
        obj[o].max = (at + n) * 2 + 4096;
        if (!(obj[o].own = realloc(obj[o].own, obj[o].max))) rt_fatal("not enough memory");
    }
    if (at > obj[o].size) memset(obj[o].own + obj[o].size, 0, at - obj[o].size);
    if (n) memcpy(obj[o].own + at, d, n);
    if (at + n > obj[o].size) obj[o].size = at + n;
}

static void own_commit(int o) {
    FILE *f;
    if (rt_cfg.virtual_files || !(f = fopen(obj[o].path, "wb"))) return;
    fwrite(obj[o].own, 1, obj[o].size, f);
    fclose(f);
}

/* in memory only (online): files of the save folder, by the same paths */
void dos_put_file(const char *name, const void *data, size_t n) {
    char p[300];
    int o;
    snprintf(p, sizeof p, "%s/%s", rt_cfg.save_dir, name);
    o = find_obj(p);
    if (o < 0) o = new_obj(p);
    obj[o].size = 0;
    own_put(o, 0, data, n);
}

void dos_save_file(const char *name, const void *data, size_t n) {
    char p[300];
    int o;
    dos_put_file(name, data, n);
    snprintf(p, sizeof p, "%s/%s", rt_cfg.save_dir, name);
    if ((o = find_obj(p)) >= 0) own_commit(o);
}

size_t dos_get_file(const char *name, void *data, size_t max) {
    char p[300];
    FILE *f;
    size_t n;
    snprintf(p, sizeof p, "%s/%s", rt_cfg.save_dir, name);
    if (!(f = fopen(p, "rb"))) return 0;
    n = fread(data, 1, max, f);
    fclose(f);
    return n;
}

/* where a name leads: 1 and the object if the game wrote it in this run */
static int look(const char *name, char *path, size_t n, int for_write, int *o) {
    int ok = dos_map_path(name, path, n, for_write), k;
    char own[300];
    *o = -1;
    if (ok && (k = find_obj(path)) >= 0 && obj[k].own) {
        *o = k;
        return 1;
    }
    if (!for_write && dos_map_path(name, own, sizeof own, 1) && (k = find_obj(own)) >= 0 && obj[k].own) {
        snprintf(path, n, "%s", own);
        *o = k;
        return 1;
    }
    if (ok && !for_write && rt_cfg.virtual_files &&
        !strncmp(path, rt_cfg.save_dir, strlen(rt_cfg.save_dir))) { /* online: not this machine's own saves */
        const char *b = strrchr(path, '/');
        snprintf(own, sizeof own, "%s%s", rt_cfg.cd_dir, b ? b : "/");
        snprintf(path, n, "%s", own);
        return path_nocase(path);
    }
    return ok;
}

static void dos_open(int create) {
    char name[260], path[300];
    int h, o, mode = BL_(0) & 3, w = create || mode != 0;
    read_str(LIN(S_DS, R(2)), name, sizeof name);
    if (!look(name, path, sizeof path, w, &o)) {
        if (rt_cfg.verbose) fprintf(stderr, "[dos] %s: %s\n", w ? "write refused" : "not found", name);
        dos_error(w ? 5 : 2);
        return;
    }
    if (o < 0 && !w) o = find_obj(path);
    if (o < 0) {
        o = new_obj(path);
        if (w) {
            size_t n = 0;
            const uint8_t *m = create ? NULL : map_file(path, &n);
            own_put(o, 0, m, m ? n : 0);
#ifdef _WIN32
            if (m) UnmapViewOfFile(m);
#endif
        } else if (!(obj[o].map = map_file(path, &obj[o].size))) {
            nobj--;
            dos_error(2);
            return;
        }
    }
    if (create) {
        obj[o].size = 0;
        own_commit(o);
    }
    for (h = 5; h < NFILES && files[h].obj; h++) {
    }
    if (h == NFILES) {
        dos_error(4);
        return;
    }
    files[h].obj = o + 1;
    files[h].pos = 0;
    files[h].writable = w;
    sprites_file(name);
    loading_file(name);
    if (rt_cfg.verbose) fprintf(stderr, "[dos] open %s -> %d\n", name, h);
    R(0) = (uint32_t)h;
    set_cf(0);
}

static int handle(int h) { return h >= 0 && h < NFILES && files[h].obj ? files[h].obj - 1 : -1; }

/* find file (4Eh/4Fh): exact names only */
static void find_file(int first) {
    char spec[260], path[300];
    long size;
    int o;
    const char *base;
    if (!first) {
        dos_error(18);
        return;
    }
    read_str(LIN(S_DS, R(2)), spec, sizeof spec);
    if (strchr(spec, '*') || strchr(spec, '?') || !look(spec, path, sizeof path, 0, &o)) {
        dos_error(18);
        return;
    }
    if (o >= 0)
        size = (long)obj[o].size;
    else {
        struct stat st;
        if (stat(path, &st)) {
            dos_error(18);
            return;
        }
        size = (long)st.st_size;
    }
    base = strrchr(spec, '\\');
    base = base ? base + 1 : spec;
    WR8(dta + 0x15, 0x20);
    WR16(dta + 0x16, 0);
    WR16(dta + 0x18, FILE_DATE);
    WR32(dta + 0x1a, (uint32_t)size);
    {
        int i;
        for (i = 0; i < 12 && base[i]; i++) WR8(dta + 0x1e + (uint32_t)i, (uint8_t)toupper((unsigned char)base[i]));
        WR8(dta + 0x1e + (uint32_t)i, 0);
    }
    R(0) = 0;
    set_cf(0);
}

/* ------------------------------------------------------------------ int 21h */
static void answer(uint32_t eax) {
    R(0) = eax;
    set_cf(0);
}

static void dos_close(uint16_t h) {
    if (h >= 5 && handle(h) < 0) {
        dos_error(6);
        return;
    }
    if (h >= 5) files[h].obj = 0;
    set_cf(0);
}

static void dos_read(uint16_t h, uint32_t to, uint32_t most) {
    const int o = handle(h);
    size_t n;
    if (o < 0) {
        if (h == 0)
            answer(0); /* the keyboard: nothing */
        else
            dos_error(6);
        return;
    }
    n = files[h].pos < obj[o].size ? obj[o].size - files[h].pos : 0;
    if (n > most) n = most;
    touch(to, (uint32_t)n);
    if (n) memcpy(M + (to & MEM_MASK), (obj[o].own ? obj[o].own : obj[o].map) + files[h].pos, n);
    files[h].pos += (uint32_t)n;
    answer((uint32_t)n);
}

static void dos_write(uint16_t h, uint32_t from, uint32_t n) {
    const int o = handle(h);
    uint32_t i;
    if (h == 1 || h == 2) {
        for (i = 0; i < n; i++) fputc(RD8(from + i), h == 1 ? stdout : stderr);
        answer(n);
        return;
    }
    if (o < 0 || !files[h].writable) {
        dos_error(5);
        return;
    }
    own_put(o, files[h].pos, M + (from & MEM_MASK), n);
    files[h].pos += n;
    own_commit(o);
    answer(n);
}

static void dos_seek(uint16_t h, uint8_t from) { /* CX:DX: how far, signed (long has 64 bits outside Windows) */

    enum { FROM_START, FROM_HERE };

    const int o = handle(h);
    long at = (long)(int32_t)((uint32_t)W(1) << 16 | W(2));
    if (o < 0) {
        dos_error(6);
        return;
    }
    if (from != FROM_START) at += from == FROM_HERE ? (long)files[h].pos : (long)obj[o].size;
    if (at < 0) at = 0;
    files[h].pos = (uint32_t)at;
    W(0) = (uint16_t)at;
    W(2) = (uint16_t)((uint32_t)at >> 16);
    set_cf(0);
}

static void dos_attributes(void) {
    char name[260], path[300];
    int o;
    read_str(LIN(S_DS, R(2)), name, sizeof name);
    if (!look(name, path, sizeof path, 0, &o)) {
        dos_error(2);
        return;
    }
    W(1) = 0x20;
    set_cf(0);
}

static void dos_device(uint8_t what) {
    if (what == 0) { /* is it one? */
        W(2) = W(3) < 3 ? 0x80d3 : 0x0002;
        set_cf(0);
    } else if (what == 8)
        answer(1); /* not removable */
    else
        dos_error(1);
}

static void dos_folder(void) {
    static const char folder[] = "ACCLAIM\\SPACEJAM";
    uint32_t i;
    for (i = 0; i < sizeof folder; i++) WR8(LIN(S_DS, R(6)) + i, (uint8_t)folder[i]);
    set_cf(0);
}

int dos_file_call(uint8_t ah, uint8_t al) {
    switch (ah) {
    case 0x3b: set_cf(0); break; /* change folder */
    case 0x3c: dos_open(1); break;
    case 0x3d: dos_open(0); break;
    case 0x3e: dos_close(W(3)); break;
    case 0x3f: dos_read(W(3), LIN(S_DS, R(2)), R(1)); break;
    case 0x40: dos_write(W(3), LIN(S_DS, R(2)), R(1)); break;
    case 0x41: dos_error(5); break; /* delete */
    case 0x42: dos_seek(W(3), al); break;
    case 0x43: dos_attributes(); break;
    case 0x44: dos_device(al); break;
    case 0x47: dos_folder(); break;
    case 0x4e: find_file(1); break;
    case 0x4f: find_file(0); break;
    case 0x57: /* when it was written */
        W(1) = 0;
        W(2) = FILE_DATE;
        set_cf(0);
        break;
    default: return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
void files_reset(void) { memset(files, 0, sizeof files); }

void files_init(void) {
    snap_region(&files, sizeof files);
    snap_region(&dta, sizeof dta);
}

void dos_forget_files(void) {
    int i;
    for (i = 0; i < nobj; i++)
        if (obj[i].own) {
            free(obj[i].own);
            obj[i].own = NULL;
            obj[i].size = obj[i].max = 0;
            obj[i].path[0] = 0;
        }
}
