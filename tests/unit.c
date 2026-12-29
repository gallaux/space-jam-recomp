/* What can be tested without the game: the processor, going back in time, files, settings, the menu's letters.
 * No arguments; says which checks failed. Built with the real translation or with tools/stub.py's stand-in. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "code.h"
#include "consoles.h"
#include "cpu.h"
#include "menu_paint.h"
#include "online_ui.h"
#include "rt.h"
#include "settings.h"
#include "snap.h"
#ifdef _WIN32
#include <direct.h>
#define make_folder(name) _mkdir(name)
#else
#include <sys/stat.h>
#define make_folder(name) mkdir(name, 0700)
#endif

static int checks, failures;

static int check_(int ok, const char *what, int line) {
    checks++;
    if (!ok && ++failures <= 20) printf("  line %d: %s\n", line, what);
    return ok;
}

#define CHECK(condition) check_((condition) != 0, #condition, __LINE__)

/* ------------------------------------------------------------------ the host, as far as the runtime needs one */
void host_message(const char *title, const char *text) { fprintf(stderr, "%s: %s\n", title, text); }

void host_exit(int code) { exit(code); }

void host_frame(void) {}

void host_apply(int s) { (void)s; }

void host_text_begin(const char *now, int max) {
    (void)now;
    (void)max;
}

int host_text(char *out, int max) {
    (void)out;
    return max * 0;
}

/* ------------------------------------------------------------------ the processor: against one bit at a time */
enum { CARRY = 1, PARITY = 4, ZERO = 0x40, SIGN = 0x80, OVERFLOW_ = 0x800 };

static unsigned flags_of(unsigned result, int bits) {
    unsigned ones = 0, i, f = 0;
    for (i = 0; i < 8; i++) ones += result >> i & 1;
    if (!(ones & 1)) f |= PARITY;
    if (!result) f |= ZERO;
    if (result >> (bits - 1) & 1) f |= SIGN;
    return f;
}

static unsigned flags_now(unsigned which) { return get_eflags() & which; }

static void test_add_and_subtract(void) {
    const unsigned all = CARRY | PARITY | ZERO | SIGN | OVERFLOW_;
    int a, b, c;
    for (a = 0; a < 256; a++)
        for (b = 0; b < 256; b++)
            for (c = 0; c < 2; c++) {
                const int sum = a + b + c, sum_signed = (int8_t)a + (int8_t)b + c;
                const int rest = a - b - c, rest_signed = (int8_t)a - (int8_t)b - c;
                unsigned expected = flags_of(sum & 255, 8) | (sum > 255 ? CARRY : 0) |
                                    (sum_signed != (int8_t)sum_signed ? OVERFLOW_ : 0);
                LF(c ? LF_ADC : LF_ADD, 8, (uint32_t)a, (uint32_t)b, (uint32_t)sum & 255, (uint32_t)c);
                CHECK(flags_now(all) == expected);
                expected = flags_of(rest & 255, 8) | (rest < 0 ? CARRY : 0) |
                           (rest_signed != (int8_t)rest_signed ? OVERFLOW_ : 0);
                LF(c ? LF_SBB : LF_SUB, 8, (uint32_t)a, (uint32_t)b, (uint32_t)rest & 255, (uint32_t)c);
                CHECK(flags_now(all) == expected);
            }
}

typedef uint32_t Shift(uint32_t value, uint32_t count);

enum { SHL, SHR, SAR, ROL, ROR, RCL, RCR, SHIFTS };

/* The result, and the carry in *carry. */
static uint32_t shift_slowly(int which, uint32_t v, unsigned count, int bits, int *carry) {
    const uint32_t top = 1u << (bits - 1), mask = top | (top - 1);
    while (count--) {
        const int low = v & 1, high = (v & top) != 0, was = *carry;
        const int goes_left = which == SHL || which == ROL || which == RCL;
        *carry = goes_left ? high : low;
        v = goes_left ? v << 1 & mask : v >> 1;
        if (which == ROL) v |= (uint32_t)high;
        if (which == RCL) v |= (uint32_t)was;
        if ((which == SAR && high) || (which == ROR && low) || (which == RCR && was)) v |= top;
    }
    return v;
}

static void test_shifts_of(int bits, Shift *const *shifts) {
    static const uint32_t values[] = {0,    1,      2,      0x55,   0x7f,       0x80,       0x81,
                                      0xff, 0x1234, 0x8001, 0xffff, 0x12345678, 0x80000001, 0xffffffff};
    const uint32_t mask = bits == 32 ? 0xffffffffu : (1u << bits) - 1;
    int which, count, carry_in;
    size_t i;
    for (which = 0; which < SHIFTS; which++)
        for (i = 0; i < sizeof values / sizeof *values; i++)
            for (count = 0; count < 32; count++)
                for (carry_in = 0; carry_in < 2; carry_in++) {
                    const uint32_t v = values[i] & mask;
                    int carry = carry_in;
                    const uint32_t expected = shift_slowly(which, v, (unsigned)count, bits, &carry);
                    uint32_t got;
                    set_eflags(carry_in ? CARRY : 0);
                    got = shifts[which](v, (uint32_t)count) & mask;
                    CHECK(got == expected);
                    if (count && count <= bits) CHECK((int)flags_now(CARRY) == carry);
                }
}

static void test_shifts(void) {
    static Shift *const s8[] = {SHL8, SHR8, SAR8, ROL8, ROR8, RCL8, RCR8};
    static Shift *const s16[] = {SHL16, SHR16, SAR16, ROL16, ROR16, RCL16, RCR16};
    static Shift *const s32[] = {SHL32, SHR32, SAR32, ROL32, ROR32, RCL32, RCR32};
    test_shifts_of(8, s8);
    test_shifts_of(16, s16);
    test_shifts_of(32, s32);
}

static void test_divisions(void) {
    R(2) = 1;
    R(0) = 5;
    DIV32(16, 0);
    CHECK(R(0) == 0x10000000u && R(2) == 5);
    R(0) = (uint32_t)-17;
    R(2) = 0xffffffffu;
    IDIV32(5, 0);
    CHECK((int32_t)R(0) == -3 && (int32_t)R(2) == -2); /* towards 0, as the processor does */
}

static void test_memory(void) {
    WR32(0x2000, 0x12345678);
    CHECK(RD8(0x2000) == 0x78 && RD16(0x2001) == 0x3456 && RD32(0x2000) == 0x12345678);
    R(4) = 0x3000;
    PUSH32(7);
    PUSH32(8);
    CHECK(R(4) == 0x2ff8 && POP32() == 8 && POP32() == 7 && R(4) == 0x3000);
}

/* ------------------------------------------------------------------ going back in time */
static void test_snapshots(void) {
    static int registered;
    uint64_t frame;
    snap_region(&registered, sizeof registered);
    snap_reset();
    for (frame = 1; frame <= 20; frame++) {
        registered = (int)frame;
        WR32(0x4000, (uint32_t)frame);
        if (frame == 15) WR32(0x9000, 1); /* a page that is new */
        snap_take(frame);
    }
    CHECK(snap_back(14));
    CHECK(registered == 14 && RD32(0x4000) == 14 && RD32(0x9000) == 0);
    CHECK(!snap_back(16)); /* forgotten */
    CHECK(snap_back(20 - SNAPS + 1));
    CHECK(registered == 20 - SNAPS + 1);
    CHECK(!snap_back(2)); /* too long ago */
}

/* ------------------------------------------------------------------ files */
static void write_text(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    if (CHECK(f != NULL)) {
        fputs(text, f);
        fclose(f);
    }
}

static void test_files(void) {
    char path[300];
    make_folder("unit_data");
    make_folder("unit_data/SOUND");
    make_folder("unit_saves");
    write_text("unit_data/SOUND/A.WAV", "sound");
    write_text("unit_data/SJ.CFG", "disc");
    remove("unit_saves/SJ.CFG");
    rt_cfg.cd_dir = "unit_data";
    rt_cfg.save_dir = "unit_saves";
    CHECK(dos_map_path("D:\\sound\\a.wav", path, sizeof path, 0) && !strcmp(path, "unit_data/SOUND/A.WAV"));
    CHECK(dos_map_path("C:\\ACCLAIM\\SPACEJAM\\SJ.CFG", path, sizeof path, 0) && !strcmp(path, "unit_data/SJ.CFG"));
    write_text("unit_saves/SJ.CFG", "saved"); /* the player's own comes first */
    CHECK(dos_map_path("SJ.CFG", path, sizeof path, 0) && !strcmp(path, "unit_saves/SJ.CFG"));
    CHECK(!dos_map_path("SOUND\\B.WAV", path, sizeof path, 0));
    CHECK(!dos_map_path("SOUND\\A.WAV", path, sizeof path, 1));   /* the disc is not written to */
    CHECK(!dos_map_path("..\\..\\SECRET", path, sizeof path, 1)); /* and nothing outside */
    CHECK(same_ending("C:\\smack\\Fluff.CSF", "fluff.csf") && !same_ending("fluff.ids", "fluff.csf"));
}

/* ------------------------------------------------------------------ settings */
static void test_settings(void) {
    char long_line[600];
    int was;
    write_text("unit_saves/settings.ini",
               "filter = 3\nscaling = 999\nnonsense = 1\nkey1.2 = 80\nkey9.2 = 80\nonline_name = Lola\n");
    was = setting[S_SCALING];
    settings_load("unit_saves");
    CHECK(setting[S_FILTER] == 3 && setting[S_SCALING] == was);
    CHECK(key_bind[0][2] == 80 && !strcmp(online_name, "Lola"));
    setting[S_VOLUME] = 2;
    settings_save();
    setting[S_VOLUME] = 0;
    settings_load("unit_saves");
    CHECK(setting[S_VOLUME] == 2 && settings_percent() == 60);
    memset(long_line, 'x', sizeof long_line - 1); /* somebody else's file must do no harm */
    long_line[sizeof long_line - 1] = 0;
    write_text("unit_saves/settings.ini", long_line);
    settings_load("unit_saves");
    CHECK(setting[S_VOLUME] == 2);
}

/* ------------------------------------------------------------------ the menu's letters */
static void test_text_has_letters(const char *s) {
    for (; s && *s; s++)
        if (*s != ' ' && !CHECK(menu_glyph(*s, 0) != NULL)) printf("  no letter %c\n", *s);
}

static void test_letters(void) {
    const Glyph *o;
    int i, c;
    for (i = 0; i < NSETTING; i++) {
        test_text_has_letters(feature[i].title);
        test_text_has_letters(feature[i].text);
        for (c = 0; feature[i].choices && feature[i].choices[c]; c++) test_text_has_letters(feature[i].choices[c]);
    }
    for (c = 'A'; c <= 'Z'; c++) CHECK(menu_glyph(c, 0) != NULL && menu_glyph(c + 'a' - 'A', 0) == menu_glyph(c, 0));
    CHECK(menu_glyph('c', 1) != menu_glyph('C', 1));
    CHECK(menu_glyph(' ', 0) == NULL);
    if (CHECK((o = menu_glyph('O', 0)) != NULL)) { /* empty in the middle, filled at its left */
        const float *row = o->distance + (3 * GLYPH_EDGE + GLYPH_FINE / 2) * o->fine_w;
        CHECK(row[o->fine_w / 2] > 0 && row[GLYPH_EDGE + 8] < 0 && row[1] > 0);
    }
}

static void test_codes(void) {
    static const char *const addresses[] = {"1.2.3.4:7996", "255.255.255.255:7996", "0.0.0.1:7996", "203.0.113.77:1",
                                            "198.51.100.9:65535"};
    char code[20], address[40], text[20];
    int i, k, found = 0, wrong = 0;
    for (i = 0; i < (int)(sizeof addresses / sizeof *addresses); i++) {
        CHECK(code_of_address(addresses[i], code, sizeof code));
        CHECK(strlen(code) == (i < 3 ? 8 : 11));
        CHECK(address_of_code(code, address, sizeof address) && !strcmp(address, addresses[i]));
        for (k = 0; code[k]; k++) /* as somebody may type it */
            if (code[k] >= 'A') code[k] = (char)(code[k] + 'a' - 'A');
        CHECK(address_of_code(code, address, sizeof address) && !strcmp(address, addresses[i]));
    }
    CHECK(code_of_address("1.2.3.4", code, sizeof code) && address_of_code(code, address, sizeof address));
    CHECK(!strcmp(address, "1.2.3.4:7996"));
    for (i = 0; code[i]; i++) /* one letter wrong */
        for (k = 0; k < 26 && code[i] != '-'; k++) {
            strcpy(text, code);
            text[i] = (char)('A' + k);
            if (address_of_code(text, address, sizeof address) && !strcmp(address, "1.2.3.4:7996")) continue;
            wrong++;
            found += !address_of_code(text, address, sizeof address);
        }
    CHECK(found * 10 > wrong * 7);
    CHECK(!code_of_address("example.com:7996", code, sizeof code));
    CHECK(!address_of_code("1.2.3.4:7996", address, sizeof address) && !address_of_code("", address, sizeof address));
    CHECK(!address_of_code("example.com", address, sizeof address));
}

int main(void) {
    static const struct {
        const char *name;
        void (*run)(void);
    } tests[] = {{"add and subtract", test_add_and_subtract},
                 {"shifts", test_shifts},
                 {"divisions", test_divisions},
                 {"memory and stack", test_memory},
                 {"snapshots", test_snapshots},
                 {"files", test_files},
                 {"settings", test_settings},
                 {"letters", test_letters},
                 {"online codes", test_codes}};

    size_t i;
    for (i = 0; i < sizeof tests / sizeof *tests; i++) {
        const int before = failures;
        tests[i].run();
        printf("%-6s %s\n", failures == before ? "ok" : "FAILED", tests[i].name);
    }
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
