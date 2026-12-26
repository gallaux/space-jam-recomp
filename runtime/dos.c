/* DOS (int 21h, as DOS/4GW extends it), DPMI (int 31h), BIOS (10h, 16h), mouse (33h), MSCDEX (2Fh).
 * The game's files are only read; what it writes (settings, saves) goes to a folder of its own. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <dirent.h>
#include <strings.h>
#endif
#include "cpu.h"
#include "rt.h"
#include "sprites.h"
#include "enhance.h"
#include "snap.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

RtConfig rt_cfg;

static void set_cf(int c) { set_eflags((get_eflags() & ~1u) | (c ? 1u : 0u)); }
static void dos_error(uint16_t code) { R(0) = code; set_cf(1); }
#define LIN(seg, off) (SB(seg) + (off))

/* ------------------------------------------------------------------ selectors */
#define NSEL 1024
static uint32_t sel_tab_base[NSEL];
static uint8_t sel_used[NSEL];

uint32_t sel_base(uint16_t sel) {
    unsigned i = sel >> 3;
    return i < NSEL ? sel_tab_base[i] : 0;
}

uint16_t sel_alloc(uint32_t base, uint32_t limit) {
    unsigned i;
    (void)limit;
    for (i = 0x40; i < NSEL; i++)
        if (!sel_used[i]) { sel_used[i] = 1; sel_tab_base[i] = base; return (uint16_t)(i << 3 | 7); }
    rt_fatal("out of selectors");
    return 0;
}

static void sel_fixed(uint16_t sel, uint32_t base) { sel_used[sel >> 3] = 1; sel_tab_base[sel >> 3] = base; }

void set_seg(int s, uint16_t sel) { cpu.seg[s] = sel; cpu.sb[s] = sel_base(sel); }

/* ------------------------------------------------------------------ files */
#define NFILES 40
/* Whole files, kept once opened: an open file is then only a number and a place in it, which can be rewound. */
#define NOBJ 200
static struct { char path[300]; const uint8_t *map; uint8_t *own; size_t size, max; } obj[NOBJ];   /* map: as on the disc; own: written by the game */
static int nobj;
static struct { int obj; uint32_t pos; int writable; } files[NFILES];                              /* obj: its place + 1 */
static uint32_t dta = 0;

static void read_str(uint32_t a, char *out, size_t n) {
    size_t i;
    for (i = 0; i + 1 < n; i++) { out[i] = (char)RD8(a + (uint32_t)i); if (!out[i]) break; }
    out[n - 1] = 0;
}

/* The host path of an existing file, its case corrected if need be; 0 if there is none. Outside Windows names differ by
 * case: the game asks for "SPEECH\X.WAV" and the disc may show lower case. Each missing part is then looked for in its
 * folder, whatever the case (same length, so it is corrected in place). */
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
            if (stat(p, &st) != 0) {                       /* p ends at this part: look for it */
                size_t n = (size_t)(s - p);
                DIR *d;
                struct dirent *e;
                int found = 0;
                if (n >= sizeof parent) found = -1;
                else if (n == 0) snprintf(parent, sizeof parent, ".");
                else { memcpy(parent, p, n); parent[n] = 0; }
                if (!found && (d = opendir(parent)) != NULL) {
                    while ((e = readdir(d)) != NULL)
                        if (!strcasecmp(e->d_name, s)) { memcpy(s, e->d_name, strlen(s)); found = 1; break; }
                    closedir(d);
                }
                if (found != 1) { if (slash) *slash = '/'; return 0; }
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

/* DOS path -> host path. Every drive and the install folder map to the data extracted from the ISO, read-only.
 * Files the game writes (sj.cfg, saves) live in save_dir and take precedence when read back. */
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
    } else if (for_write) return 0;
    snprintf(out, n, "%s/%s", rt_cfg.cd_dir, s);
    return path_nocase(out);
}

static const uint8_t *map_file(const char *path, size_t *n) {
#ifdef _WIN32
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL), m; LARGE_INTEGER z; const uint8_t *p = NULL;
    if (f == INVALID_HANDLE_VALUE) return NULL;
    if (GetFileSizeEx(f, &z) && z.QuadPart > 0 && (m = CreateFileMappingA(f, NULL, PAGE_READONLY, 0, 0, NULL))) { p = MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0); CloseHandle(m); *n = (size_t)z.QuadPart; }
    CloseHandle(f);
    return p;
#else
    int f = open(path, O_RDONLY); struct stat st; void *p = MAP_FAILED;
    if (f < 0) return NULL;
    if (!fstat(f, &st) && st.st_size > 0) { p = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, f, 0); *n = (size_t)st.st_size; }
    close(f);
    return p == MAP_FAILED ? NULL : p;
#endif
}
static int find_obj(const char *path) { int i; for (i = 0; i < nobj; i++) if (!strcmp(obj[i].path, path)) return i; return -1; }
static int new_obj(const char *path) { if (nobj == NOBJ) rt_fatal("too many files"); snprintf(obj[nobj].path, sizeof obj[nobj].path, "%s", path); return nobj++; }
static void own_put(int o, size_t at, const uint8_t *d, size_t n) {
    if (at + n > obj[o].max) { obj[o].max = (at + n) * 2 + 4096; if (!(obj[o].own = realloc(obj[o].own, obj[o].max))) rt_fatal("not enough memory"); }
    if (at > obj[o].size) memset(obj[o].own + obj[o].size, 0, at - obj[o].size);
    if (n) memcpy(obj[o].own + at, d, n);
    if (at + n > obj[o].size) obj[o].size = at + n;
}
static void own_commit(int o) {
    FILE *f; if (rt_cfg.virtual_files || !(f = fopen(obj[o].path, "wb"))) return;
    fwrite(obj[o].own, 1, obj[o].size, f); fclose(f);
}
/* in memory only (online): files of the save folder, by the same paths */
void dos_put_file(const char *name, const void *data, size_t n) { char p[300]; int o; snprintf(p, sizeof p, "%s/%s", rt_cfg.save_dir, name); o = find_obj(p); if (o < 0) o = new_obj(p); obj[o].size = 0; own_put(o, 0, data, n); }
void dos_save_file(const char *name, const void *data, size_t n) { char p[300]; int o; dos_put_file(name, data, n); snprintf(p, sizeof p, "%s/%s", rt_cfg.save_dir, name); if ((o = find_obj(p)) >= 0) own_commit(o); }
size_t dos_get_file(const char *name, void *data, size_t max) {
    char p[300]; FILE *f; size_t n; snprintf(p, sizeof p, "%s/%s", rt_cfg.save_dir, name);
    if (!(f = fopen(p, "rb"))) return 0;
    n = fread(data, 1, max, f); fclose(f); return n;
}
/* where a name leads: 1 and the object if the game wrote it in this run */
static int look(const char *name, char *path, size_t n, int for_write, int *o) {
    int ok = dos_map_path(name, path, n, for_write), k; char own[300];
    *o = -1;
    if (ok && (k = find_obj(path)) >= 0 && obj[k].own) { *o = k; return 1; }
    if (!for_write && dos_map_path(name, own, sizeof own, 1) && (k = find_obj(own)) >= 0 && obj[k].own) { snprintf(path, n, "%s", own); *o = k; return 1; }
    if (ok && !for_write && rt_cfg.virtual_files && !strncmp(path, rt_cfg.save_dir, strlen(rt_cfg.save_dir))) {   /* online: not this machine's own saves */
        const char *b = strrchr(path, '/'); snprintf(own, sizeof own, "%s%s", rt_cfg.cd_dir, b ? b : "/"); snprintf(path, n, "%s", own); return path_nocase(path);
    }
    return ok;
}
static void dos_open(int create) {
    char name[260], path[300];
    int h, o, mode = BL_(0) & 3, w = create || mode != 0;
    read_str(LIN(S_DS, R(2)), name, sizeof name);
    if (!look(name, path, sizeof path, w, &o)) {
        if (rt_cfg.verbose) fprintf(stderr, "[dos] %s: %s\n", w ? "write refused" : "not found", name);
        dos_error(w ? 5 : 2); return;
    }
    if (o < 0 && !w) o = find_obj(path);
    if (o < 0) {
        o = new_obj(path);
        if (w) { size_t n = 0; const uint8_t *m = create ? NULL : map_file(path, &n); own_put(o, 0, m, m ? n : 0);
#ifdef _WIN32
                 if (m) UnmapViewOfFile(m);
#endif
        } else if (!(obj[o].map = map_file(path, &obj[o].size))) { nobj--; dos_error(2); return; }
    }
    if (create) { obj[o].size = 0; own_commit(o); }
    for (h = 5; h < NFILES && files[h].obj; h++) {}
    if (h == NFILES) { dos_error(4); return; }
    files[h].obj = o + 1; files[h].pos = 0; files[h].writable = w;
    sprites_file(name); loading_file(name);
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
    if (!first) { dos_error(18); return; }
    read_str(LIN(S_DS, R(2)), spec, sizeof spec);
    if (strchr(spec, '*') || strchr(spec, '?') || !look(spec, path, sizeof path, 0, &o)) { dos_error(18); return; }
    if (o >= 0) size = (long)obj[o].size;
    else { struct stat st; if (stat(path, &st)) { dos_error(18); return; } size = (long)st.st_size; }
    base = strrchr(spec, '\\'); base = base ? base + 1 : spec;
    WR8(dta + 0x15, 0x20);
    WR16(dta + 0x16, 0); WR16(dta + 0x18, (16 << 9) | (1 << 5) | 1);
    WR32(dta + 0x1a, (uint32_t)size);
    {
        int i;
        for (i = 0; i < 12 && base[i]; i++) WR8(dta + 0x1e + (uint32_t)i, (uint8_t)toupper((unsigned char)base[i]));
        WR8(dta + 0x1e + (uint32_t)i, 0);
    }
    R(0) = 0; set_cf(0);
}

void dos_init(const char *exe_dos) {
    static const char env_head[] = "PATH=C:\\\0COMSPEC=C:\\COMMAND.COM\0DOS4G=QUIET\0\0\1\0";
    char env[160];
    size_t n = sizeof env_head - 1, m = strlen(exe_dos);
    memcpy(env, env_head, n);
    if (m > sizeof env - n - 1) m = sizeof env - n - 1;
    memcpy(env + n, exe_dos, m);
    env[n + m] = 0;
    sel_fixed(SEL_CODE, 0); sel_fixed(SEL_DATA, 0);
    sel_fixed(SEL_PSP, PSP_BASE); sel_fixed(SEL_ENV, ENV_BASE);
    touch(PSP_BASE, 256); touch(ENV_BASE, 4096);
    memset(M + PSP_BASE, 0, 256);
    WR16(PSP_BASE, 0x20cd);
    WR16(PSP_BASE + 0x2c, SEL_ENV);
    WR32(PSP_BASE + 0x5c, HEAP_BASE);
    WR8(PSP_BASE + 0x80, 0); WR8(PSP_BASE + 0x81, '\r');
    memcpy(M + ENV_BASE, env, n + m + 1);
    dta = PSP_BASE + 0x80;
    {
        time_t t = time(NULL);
        (void)t;
    }
}

/* ------------------------------------------------------------------ int 21h */
void dos_int21(void) {
    uint8_t ah = BH_(0), al = BL_(0);
    int f;
    switch (ah) {
    case 0x02: putchar(BL_(2)); break;
    case 0x06: if (BL_(2) == 0xff) { BL_(0) = 0; LF_ZF(1); } else putchar(BL_(2)); break;
    case 0x09: { uint32_t a = LIN(S_DS, R(2)); while (RD8(a) != '$') putchar(RD8(a++)); break; }
    case 0x01: case 0x07: case 0x08: {                              /* console input: wait for a key, return its ASCII code */
        Cpu keep = cpu; uint16_t k;
        W(0) = 0; bios_int16(); k = W(0); cpu = keep;
        BL_(0) = (uint8_t)k; break; }
    case 0x0b: { Cpu keep = cpu; int z; BH_(0) = 1; bios_int16(); z = cZF(); cpu = keep; BL_(0) = z ? 0 : 0xff; break; }
    case 0x0e: BL_(0) = 26; break;
    case 0x19: BL_(0) = 2; break;                                  /* C: */
    case 0x1a: dta = LIN(S_DS, R(2)); break;
    case 0x25: pm_vec_off[al] = R(2); pm_vec_sel[al] = SEGR(S_DS);
        if (rt_cfg.verbose) fprintf(stderr, "[dos] vector %02x -> %08x\n", al, R(2)); break;
    case 0x2a: { time_t t = rt_cfg.virtual_files ? 850000000 : rt_cfg.date ? rt_cfg.date : time(NULL); struct tm *tm = rt_cfg.virtual_files || rt_cfg.date ? gmtime(&t) : localtime(&t);
        W(1) = (uint16_t)(tm->tm_year + 1900); BH_(2) = (uint8_t)(tm->tm_mon + 1); BL_(2) = (uint8_t)tm->tm_mday;
        BL_(0) = (uint8_t)tm->tm_wday; break; }
    case 0x2c: {                                                   /* clock driven by host time: the C runtime calibrates delay() on it */
        uint64_t cs = host_time_us() / 10000u + 12u * 360000u;
        BH_(1) = (uint8_t)(cs / 360000u % 24); BL_(1) = (uint8_t)(cs / 6000u % 60);
        BH_(2) = (uint8_t)(cs / 100u % 60); BL_(2) = (uint8_t)(cs % 100u); break; }
    case 0x2f: set_seg(S_ES, SEL_DATA); R(3) = dta; break;
    case 0x30: R(0) = 0x0005u; break;                              /* DOS 5.0, not Phar Lap */
    case 0x35: R(3) = pm_vec_off[al]; set_seg(S_ES, pm_vec_sel[al] ? pm_vec_sel[al] : SEL_CODE); break;
    case 0x36: W(0) = 8; W(3) = 0x4000; W(1) = 512; W(2) = 0x8000; break;
    case 0x3b: set_cf(0); break;
    case 0x3c: dos_open(1); return;
    case 0x3d: dos_open(0); return;
    case 0x3e:
        f = handle(W(3));
        if (W(3) < 5) { set_cf(0); return; }
        if (f < 0) { dos_error(6); return; }
        files[W(3)].obj = 0; set_cf(0); return;
    case 0x3f: {
        size_t got;
        f = handle(W(3));
        if (f < 0) { if (W(3) == 0) { R(0) = 0; set_cf(0); } else dos_error(6); return; }
        got = files[W(3)].pos < obj[f].size ? obj[f].size - files[W(3)].pos : 0; if (got > R(1)) got = R(1);
        touch(LIN(S_DS, R(2)), (uint32_t)got);
        if (got) memcpy(M + (LIN(S_DS, R(2)) & MEM_MASK), (obj[f].own ? obj[f].own : obj[f].map) + files[W(3)].pos, got);
        files[W(3)].pos += (uint32_t)got;
        R(0) = (uint32_t)got; set_cf(0); return;
    }
    case 0x40: {
        uint32_t a = LIN(S_DS, R(2)), i;
        if (W(3) == 1 || W(3) == 2) {
            for (i = 0; i < R(1); i++) fputc(RD8(a + i), W(3) == 1 ? stdout : stderr);
            R(0) = R(1); set_cf(0); return;
        }
        f = handle(W(3));
        if (f < 0 || !files[W(3)].writable) { dos_error(5); return; }
        own_put(f, files[W(3)].pos, M + (a & MEM_MASK), R(1)); files[W(3)].pos += R(1); R(0) = R(1); own_commit(f);
        set_cf(0); return;
    }
    case 0x41: dos_error(5); return;
    case 0x42: {
        long off = (long)(int32_t)(((uint32_t)W(1) << 16) | W(2));   /* CX:DX is signed (long has 64 bits outside Windows) */
        f = handle(W(3));
        if (f < 0) { dos_error(6); return; }
        off += al == 0 ? 0 : al == 1 ? (long)files[W(3)].pos : (long)obj[f].size; if (off < 0) off = 0;
        files[W(3)].pos = (uint32_t)off;
        W(0) = (uint16_t)off; W(2) = (uint16_t)((uint32_t)off >> 16);
        set_cf(0); return;
    }
    case 0x43: {
        char name[260], path[300];
        read_str(LIN(S_DS, R(2)), name, sizeof name);
        if (look(name, path, sizeof path, 0, &f)) { W(1) = 0x20; set_cf(0); } else dos_error(2);
        return;
    }
    case 0x44:
        if (al == 0) { W(2) = W(3) < 3 ? 0x80d3 : 0x0002; set_cf(0); return; }
        if (al == 8) { R(0) = 1; set_cf(0); return; }
        dos_error(1); return;
    case 0x47: { const char *cwd = "ACCLAIM\\SPACEJAM"; uint32_t a = LIN(S_DS, R(6)), i;
        for (i = 0; i <= strlen(cwd); i++) WR8(a + i, (uint8_t)cwd[i]);
        set_cf(0); return; }
    case 0x48: dos_error(8); return;
    case 0x49: set_cf(0); return;
    case 0x4a: set_cf(0); return;
    case 0x4c: rt_exit(al); return;
    case 0x4e: find_file(1); return;
    case 0x4f: find_file(0); return;
    case 0x57: W(1) = 0; W(2) = (16 << 9) | (1 << 5) | 1; set_cf(0); return;
    case 0xff:
        if (W(0) == 0xff00 && W(2) == 0x78) { R(0) = 0x4734ff47u; return; }   /* DOS/4G is there */
        break;
    default:
        fprintf(stderr, "[dos] int 21h AH=%02Xh not handled (EAX=%08x)\n", ah, R(0));
        dos_error(1);
        return;
    }
    set_cf(0);
}

/* ------------------------------------------------------------------ DPMI */
uint32_t pm_vec_off[256];
uint16_t pm_vec_sel[256];
static uint32_t rm_vec[256];
static uint32_t low_top = LOWMEM_BASE;

/* blocks in use, by address; what is between them is free (first fit) */
#define NBLOCK 1024
static struct { uint32_t at, size; } block[NBLOCK]; static int nblock;
static uint32_t heap_alloc(uint32_t size) {
    uint32_t a = HEAP_BASE; int i, k;
    size = size ? (size + 0xfffu) & ~0xfffu : 0x1000u;
    if (nblock == NBLOCK) return 0;
    for (i = 0; i < nblock; i++) { if (block[i].at - a >= size) break; a = block[i].at + block[i].size; }
    if (size > TASK_STACKS || a + size > TASK_STACKS) return 0;
    for (k = nblock++; k > i; k--) block[k] = block[k - 1];
    block[i].at = a; block[i].size = size;
    memset(M + a, 0, size); touch(a, size);
    if (rt_cfg.verbose) fprintf(stderr, "[mem] +%x at %x, %d blocks\n", size, a, nblock);
    return a;
}
static int heap_find(uint32_t a) { int i; for (i = 0; i < nblock; i++) if (block[i].at == a) return i; return -1; }
static int heap_free(uint32_t a) {
    int i = heap_find(a); if (i < 0) return 0;
    for (nblock--; i < nblock; i++) block[i] = block[i + 1];
    if (rt_cfg.verbose) fprintf(stderr, "[mem] free %x, %d blocks\n", a, nblock);
    return 1;
}
static uint32_t heap_room(void) { uint32_t a = HEAP_BASE, best = 0; int i; for (i = 0; i <= nblock; i++) { uint32_t e = i < nblock ? block[i].at : TASK_STACKS; if (e - a > best) best = e - a; if (i < nblock) a = e + block[i].size; } return best; }

static void real_mode_int(uint8_t n, uint32_t rs);

void dpmi_int31(void) {
    uint16_t ax = W(0);
    set_cf(0);
    switch (ax) {
    case 0x0000: { unsigned i; uint16_t first = 0;
        for (i = 0; i < W(1); i++) { uint16_t s = sel_alloc(0, 0xffffffffu); if (!i) first = s; }
        W(0) = first; return; }
    case 0x0001: return;
    case 0x0002: W(0) = sel_alloc((uint32_t)W(3) << 4, 0xffff); return;
    case 0x0003: W(0) = 8; return;
    case 0x0006: { uint32_t b = sel_base(W(3)); W(1) = (uint16_t)(b >> 16); W(2) = (uint16_t)b; return; }
    case 0x0007: sel_tab_base[(W(3) >> 3) % NSEL] = ((uint32_t)W(1) << 16) | W(2);
        { int s; for (s = 0; s < 6; s++) if (cpu.seg[s] == W(3)) cpu.sb[s] = sel_base(W(3)); }
        return;
    case 0x0008: case 0x0009: case 0x000c: return;
    case 0x000a: W(0) = sel_alloc(sel_base(W(3)), 0xffffffffu); return;
    case 0x000b: { uint32_t a = LIN(S_ES, R(7)), i; for (i = 0; i < 8; i++) WR8(a + i, 0);
        WR16(a, 0xffff); WR16(a + 2, (uint16_t)sel_base(W(3))); WR8(a + 4, (uint8_t)(sel_base(W(3)) >> 16));
        WR8(a + 5, 0xf2); WR8(a + 6, 0xcf); WR8(a + 7, (uint8_t)(sel_base(W(3)) >> 24)); return; }
    case 0x0100: {
        uint32_t size = (uint32_t)W(3) << 4, a = (low_top + 15u) & ~15u;
        if (a + size > LOWMEM_END) { W(0) = 8; W(3) = (uint16_t)((LOWMEM_END - a) >> 4); set_cf(1); return; }
        low_top = a + size;
        W(0) = (uint16_t)(a >> 4);
        W(2) = sel_alloc(a, size);
        return;
    }
    case 0x0101: case 0x0102: return;
    case 0x0200: W(1) = (uint16_t)(rm_vec[BL_(3)] >> 16); W(2) = (uint16_t)rm_vec[BL_(3)]; return;
    case 0x0201: rm_vec[BL_(3)] = ((uint32_t)W(1) << 16) | W(2); return;
    case 0x0202: case 0x0203: return;
    case 0x0204: W(1) = pm_vec_sel[BL_(3)] ? pm_vec_sel[BL_(3)] : SEL_CODE; R(2) = pm_vec_off[BL_(3)]; return;
    case 0x0205: pm_vec_sel[BL_(3)] = W(1); pm_vec_off[BL_(3)] = R(2);
        if (rt_cfg.verbose) fprintf(stderr, "[dpmi] vector %02x -> %04x:%08x\n", BL_(3), W(1), R(2));
        return;
    case 0x0300: real_mode_int(BL_(3), LIN(S_ES, R(7))); return;
    case 0x0301: case 0x0302:
        fprintf(stderr, "[dpmi] real mode call %04x not handled\n", ax); set_cf(1); return;
    case 0x0303: W(1) = 0xf000; W(2) = 0x0100; return;
    case 0x0304: return;
    case 0x0400: W(0) = 0x005a; W(3) = 0x0005; BL_(1) = 4; BH_(2) = 0x08; BL_(2) = 0x70; return;
    case 0x0500: { uint32_t a = LIN(S_ES, R(7)), i, fr = heap_room();
        for (i = 0; i < 48; i += 4) WR32(a + i, 0xffffffffu);
        WR32(a, fr); WR32(a + 4, fr >> 12); WR32(a + 8, fr >> 12); WR32(a + 0x14, fr >> 12);
        WR32(a + 0x18, MEM_SIZE >> 12); WR32(a + 0x1c, fr >> 12); return; }
    case 0x0501: {
        uint32_t size = ((uint32_t)W(3) << 16) | W(1), a = heap_alloc(size);
        if (!a) { set_cf(1); W(0) = 0x8013; return; }
        W(3) = (uint16_t)(a >> 16); W(1) = (uint16_t)a; W(6) = (uint16_t)(a >> 16); W(7) = (uint16_t)a;
        return;
    }
    case 0x0502: if (!heap_free((uint32_t)W(6) << 16 | W(7))) { set_cf(1); W(0) = 0x8023; } return;
    case 0x0503: {
        uint32_t size = ((uint32_t)W(3) << 16) | W(1), old = ((uint32_t)W(6) << 16) | W(7);
        int b = heap_find(old); uint32_t had = b < 0 ? 0 : block[b].size, a;
        if (b < 0) { set_cf(1); W(0) = 0x8023; return; }
        if (size <= had) return;
        if (!(a = heap_alloc(size))) { set_cf(1); W(0) = 0x8013; return; }
        memcpy(M + a, M + old, had); heap_free(old);
        W(3) = (uint16_t)(a >> 16); W(1) = (uint16_t)a; W(6) = (uint16_t)(a >> 16); W(7) = (uint16_t)a;
        return;
    }
    case 0x0600: case 0x0601: case 0x0602: case 0x0603: case 0x0702: case 0x0703: return;
    case 0x0604: W(3) = 0; W(1) = 0x1000; return;
    case 0x0800: return;                                         /* physical address = linear */
    case 0x0801: return;
    case 0x0900: case 0x0901: case 0x0902: BL_(0) = 1; return;
    default:
        fprintf(stderr, "[dpmi] int 31h AX=%04Xh not handled\n", ax);
        set_cf(1);
        return;
    }
}

/* DPMI 0300h: the real mode call structure */
static void real_mode_int(uint8_t n, uint32_t rs) {
    Cpu saved = cpu;
    uint32_t es_base;
    R(7) = RD32(rs); R(6) = RD32(rs + 4); R(5) = RD32(rs + 8);
    R(3) = RD32(rs + 0x10); R(2) = RD32(rs + 0x14); R(1) = RD32(rs + 0x18); R(0) = RD32(rs + 0x1c);
    es_base = (uint32_t)RD16(rs + 0x22) << 4;
    cpu.sb[S_ES] = es_base; cpu.sb[S_DS] = (uint32_t)RD16(rs + 0x24) << 4;
    set_eflags(0x202);
    rt_int(n);
    WR32(rs, R(7)); WR32(rs + 4, R(6)); WR32(rs + 8, R(5));
    WR32(rs + 0x10, R(3)); WR32(rs + 0x14, R(2)); WR32(rs + 0x18, R(1)); WR32(rs + 0x1c, R(0));
    WR16(rs + 0x20, (uint16_t)get_eflags());
    cpu = saved;
    set_cf(0);
}

/* ------------------------------------------------------------------ BIOS */
int vga_mode = 3;

void bios_int10(void) {
    switch (BH_(0)) {
    case 0x00: vga_mode = BL_(0) & 0x7f; if (!(BL_(0) & 0x80) && vga_mode == 0x13) { touch(VGA_BASE, 64000); memset(M + VGA_BASE, 0, 64000); } break;
    case 0x0f: BL_(0) = (uint8_t)vga_mode; BH_(0) = 40; BH_(3) = 0; break;
    case 0x10:
        if (BL_(0) == 0x10) { vga_dac[BL_(3) * 3] = BH_(2) & 63; vga_dac[BL_(3) * 3 + 1] = BH_(1) & 63; vga_dac[BL_(3) * 3 + 2] = BL_(1) & 63; }
        else if (BL_(0) == 0x12) { uint32_t i, a = LIN(S_ES, R(2));
            for (i = 0; i < (uint32_t)W(1) * 3 && W(3) * 3 + i < 768; i++) vga_dac[W(3) * 3 + i] = RD8(a + i) & 63; }
        else if (BL_(0) == 0x17) { uint32_t i, a = LIN(S_ES, R(2));
            for (i = 0; i < (uint32_t)W(1) * 3 && W(3) * 3 + i < 768; i++) WR8(a + i, vga_dac[W(3) * 3 + i]); }
        break;
    case 0x1a: BL_(0) = 0x1a; W(3) = 0x0008; break;
    default: break;
    }
}

/* the BIOS only keeps presses: drop the releases first in the queue */
static int bios_peek(uint8_t *sc) {
    while (host_key_peek(sc)) {
        if (!(*sc & 0x80)) return 1;
        host_key_pop(sc);
    }
    return 0;
}

static const char kbd_ascii[0x3a] = {
    0, 27, '1','2','3','4','5','6','7','8','9','0','-','=', 8, 9,
    'q','w','e','r','t','y','u','i','o','p','[',']', 13, 0, 'a','s',
    'd','f','g','h','j','k','l',';', 39, '`', 0, 92, 'z','x','c','v',
    'b','n','m',',','.','/', 0, '*', 0, ' '
};

void bios_int16(void) {
    uint8_t sc;
    switch (BH_(0)) {
    case 0x00: case 0x10:
        while (!bios_peek(&sc)) rt_wait_loop();
        host_key_pop(&sc);
        W(0) = (uint16_t)(sc << 8 | (sc < 0x3a ? (uint8_t)kbd_ascii[sc] : 0)); return;
    case 0x01: case 0x11:
        if (bios_peek(&sc)) { W(0) = (uint16_t)(sc << 8 | (sc < 0x3a ? (uint8_t)kbd_ascii[sc] : 0)); LF_ZF(0); }
        else LF_ZF(1);
        return;
    case 0x02: BL_(0) = 0; return;
    default: return;
    }
}

static int mouse_minx = 0, mouse_maxx = 639, mouse_miny = 0, mouse_maxy = 199;
static int mouse_lastx, mouse_lasty;

/* the position is absolute, in 320 x 200 pixels, within the range set if any */
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void mouse_int33(void) {
    int x, y, b;
    x = 160; y = 100; b = 0;                    /* the game has no mouse support */
    x = clampi(x, mouse_minx, mouse_maxx);
    y = clampi(y, mouse_miny, mouse_maxy);
    switch (W(0)) {
    case 0x00: W(0) = 0xffff; W(3) = 2; break;
    case 0x01: case 0x02: break;
    case 0x03: W(3) = (uint16_t)b; W(1) = (uint16_t)x; W(2) = (uint16_t)y; break;
    case 0x04: break;
    case 0x05: case 0x06: W(0) = (uint16_t)b; W(3) = 0; W(1) = (uint16_t)x; W(2) = (uint16_t)y; break;
    case 0x07: mouse_minx = (int16_t)W(1); mouse_maxx = (int16_t)W(2); break;
    case 0x08: mouse_miny = (int16_t)W(1); mouse_maxy = (int16_t)W(2); break;
    case 0x0b: W(1) = (uint16_t)(x - mouse_lastx); W(2) = (uint16_t)(y - mouse_lasty); mouse_lastx = x; mouse_lasty = y; break;
    case 0x0c: fprintf(stderr, "[mouse] event handler wanted (not handled)\n"); break;
    case 0x0f: case 0x1a: case 0x1d: break;
    case 0x21: W(0) = 0xffff; W(3) = 2; break;
    case 0x24: W(3) = 0x0626; BH_(1) = 4; BL_(1) = 0; break;
    default: fprintf(stderr, "[mouse] function %04x not handled\n", W(0)); break;
    }
}

/* ------------------------------------------------------------------ interrupts */
void rt_int(uint32_t n) {
    if (rt_cfg.verbose > 1) fprintf(stderr, "[int %02x] ax=%04x bx=%04x cx=%04x dx=%04x\n", n, W(0), W(3), W(1), W(2));
    switch (n) {
    case 0x21: dos_int21(); break;
    case 0x31: dpmi_int31(); break;
    case 0x10: bios_int10(); break;
    case 0x16: bios_int16(); break;
    case 0x33: mouse_int33(); break;
    case 0x2f:
        if (W(0) == 0x1500) { W(3) = 1; W(1) = 3; }                 /* MSCDEX: one drive, D: */
        else if (W(0) == 0x150b) { W(0) = 1; W(3) = 0xadad; }
        else if (W(0) == 0x1687) { W(0) = 1; }                       /* no real DPMI host */
        break;
    case 0x1a: { uint32_t t = RD32(0x46c); W(1) = (uint16_t)(t >> 16); W(2) = (uint16_t)t; BL_(0) = 0; break; }
    default:
        fprintf(stderr, "[int] interrupt %02x not handled (EAX=%08x)\n", n, R(0));
        break;
    }
}

/* DOS, DPMI and mouse as at power-on */
void dos_reset(void) {
    int i;
    (void)i; memset(files, 0, sizeof files);
    memset(sel_tab_base, 0, sizeof sel_tab_base);
    memset(sel_used, 0, sizeof sel_used);
    memset(pm_vec_off, 0, sizeof pm_vec_off);
    memset(pm_vec_sel, 0, sizeof pm_vec_sel);
    memset(rm_vec, 0, sizeof rm_vec);
    nblock = 0;
    low_top = LOWMEM_BASE;
    vga_mode = 3;
    mouse_minx = 0; mouse_maxx = 639; mouse_miny = 0; mouse_maxy = 199;
}

uint32_t dos_heap_top(void) { return nblock ? block[nblock - 1].at + block[nblock - 1].size : HEAP_BASE; }
void files_init(void) {
#define S_(v) snap_region(&v, sizeof v)
    S_(files); S_(dta); S_(sel_tab_base); S_(sel_used); S_(pm_vec_off); S_(pm_vec_sel); S_(rm_vec); S_(block); S_(nblock); S_(low_top); S_(vga_mode);
    S_(mouse_minx); S_(mouse_maxx); S_(mouse_miny); S_(mouse_maxy); S_(mouse_lastx); S_(mouse_lasty);
}
void dos_forget_files(void) { int i; for (i = 0; i < nobj; i++) if (obj[i].own) { free(obj[i].own); obj[i].own = NULL; obj[i].size = obj[i].max = 0; obj[i].path[0] = 0; } }
