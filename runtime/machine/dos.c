/* DOS (int 21h, as DOS/4GW extends it), MSCDEX (2Fh), and which interrupt goes where. */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "dos.h"
#include "rt.h"

RtConfig rt_cfg;

void dos_init(const char *exe_dos) {
    static const char env_head[] = "PATH=C:\\\0COMSPEC=C:\\COMMAND.COM\0DOS4G=QUIET\0\0\1\0";
    char env[160];
    size_t n = sizeof env_head - 1, m = strlen(exe_dos);
    memcpy(env, env_head, n);
    if (m > sizeof env - n - 1) m = sizeof env - n - 1;
    memcpy(env + n, exe_dos, m);
    env[n + m] = 0;
    sel_fixed(SEL_CODE, 0);
    sel_fixed(SEL_DATA, 0);
    sel_fixed(SEL_PSP, PSP_BASE);
    sel_fixed(SEL_ENV, ENV_BASE);
    touch(PSP_BASE, 256);
    touch(ENV_BASE, 4096);
    memset(M + PSP_BASE, 0, 256);
    WR16(PSP_BASE, 0x20cd);
    WR16(PSP_BASE + 0x2c, SEL_ENV);
    WR32(PSP_BASE + 0x5c, HEAP_BASE);
    WR8(PSP_BASE + 0x80, 0);
    WR8(PSP_BASE + 0x81, '\r');
    memcpy(M + ENV_BASE, env, n + m + 1);
    dta = PSP_BASE + 0x80;
}

void dos_int21(void) {
    uint8_t ah = BH_(0), al = BL_(0);
    if (dos_file_call(ah, al)) return;
    switch (ah) {
    case 0x02: putchar(BL_(2)); break;
    case 0x06:
        if (BL_(2) == 0xff) {
            BL_(0) = 0;
            LF_ZF(1);
        } else
            putchar(BL_(2));
        break;
    case 0x09: {
        uint32_t a = LIN(S_DS, R(2));
        while (RD8(a) != '$') putchar(RD8(a++));
        break;
    }
    case 0x01:
    case 0x07:
    case 0x08: { /* console input: wait for a key, return its ASCII code */
        Cpu keep = cpu;
        uint16_t k;
        W(0) = 0;
        bios_int16();
        k = W(0);
        cpu = keep;
        BL_(0) = (uint8_t)k;
        break;
    }
    case 0x0b: {
        Cpu keep = cpu;
        int z;
        BH_(0) = 1;
        bios_int16();
        z = cZF();
        cpu = keep;
        BL_(0) = z ? 0 : 0xff;
        break;
    }
    case 0x0e: BL_(0) = 26; break;
    case 0x19: BL_(0) = 2; break; /* C: */
    case 0x1a: dta = LIN(S_DS, R(2)); break;
    case 0x25:
        pm_vec_off[al] = R(2);
        pm_vec_sel[al] = SEGR(S_DS);
        if (rt_cfg.verbose) fprintf(stderr, "[dos] vector %02x -> %08x\n", al, R(2));
        break;
    case 0x2a: {
        time_t t = rt_cfg.virtual_files ? 850000000 : rt_cfg.date ? rt_cfg.date : time(NULL);
        struct tm *tm = rt_cfg.virtual_files || rt_cfg.date ? gmtime(&t) : localtime(&t);
        W(1) = (uint16_t)(tm->tm_year + 1900);
        BH_(2) = (uint8_t)(tm->tm_mon + 1);
        BL_(2) = (uint8_t)tm->tm_mday;
        BL_(0) = (uint8_t)tm->tm_wday;
        break;
    }
    case 0x2c: { /* clock driven by host time: the C runtime calibrates delay() on it */
        uint64_t cs = host_time_us() / 10000u + 12u * 360000u;
        BH_(1) = (uint8_t)(cs / 360000u % 24);
        BL_(1) = (uint8_t)(cs / 6000u % 60);
        BH_(2) = (uint8_t)(cs / 100u % 60);
        BL_(2) = (uint8_t)(cs % 100u);
        break;
    }
    case 0x2f:
        set_seg(S_ES, SEL_DATA);
        R(3) = dta;
        break;
    case 0x30: R(0) = 0x0005u; break; /* DOS 5.0, not Phar Lap */
    case 0x35:
        R(3) = pm_vec_off[al];
        set_seg(S_ES, pm_vec_sel[al] ? pm_vec_sel[al] : SEL_CODE);
        break;
    case 0x36:
        W(0) = 8;
        W(3) = 0x4000;
        W(1) = 512;
        W(2) = 0x8000;
        break;
    case 0x48: dos_error(8); return;
    case 0x49: set_cf(0); return;
    case 0x4a: set_cf(0); return;
    case 0x4c: rt_exit(al); return;
    case 0xff:
        if (W(0) == 0xff00 && W(2) == 0x78) {
            R(0) = 0x4734ff47u;
            return;
        } /* DOS/4G is there */
        break;
    default:
        fprintf(stderr, "[dos] int 21h AH=%02Xh not handled (EAX=%08x)\n", ah, R(0));
        dos_error(1);
        return;
    }
    set_cf(0);
}

/* ------------------------------------------------------------------ interrupts */
void rt_int(uint32_t n) {
    if (rt_cfg.verbose > 1)
        fprintf(stderr, "[int %02x] ax=%04x bx=%04x cx=%04x dx=%04x\n", n, W(0), W(3), W(1), W(2));
    switch (n) {
    case 0x21: dos_int21(); break;
    case 0x31: dpmi_int31(); break;
    case 0x10: bios_int10(); break;
    case 0x16: bios_int16(); break;
    case 0x33: mouse_int33(); break;
    case 0x2f:
        if (W(0) == 0x1500) {
            W(3) = 1;
            W(1) = 3;
        } /* MSCDEX: one drive, D: */
        else if (W(0) == 0x150b) {
            W(0) = 1;
            W(3) = 0xadad;
        } else if (W(0) == 0x1687) {
            W(0) = 1;
        } /* no real DPMI host */
        break;
    case 0x1a: {
        uint32_t t = RD32(0x46c);
        W(1) = (uint16_t)(t >> 16);
        W(2) = (uint16_t)t;
        BL_(0) = 0;
        break;
    }
    default: fprintf(stderr, "[int] interrupt %02x not handled (EAX=%08x)\n", n, R(0)); break;
    }
}

void dos_reset(void) { /* as at power-on */
    files_reset();
    dpmi_reset();
    bios_reset();
}

void dos_state_init(void) {
    files_init();
    dpmi_init();
    bios_init();
}
