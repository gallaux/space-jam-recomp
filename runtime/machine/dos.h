/* What the files that stand in for DOS share: dos.c (int 21h), dos_files.c, dpmi.c (int 31h), bios.c (10h, 16h, 33h).
 */
#pragma once
#include <stdint.h>
#include "cpu.h"

#define LIN(seg, off) (SB(seg) + (off)) /* the address in M of seg:off */

static inline void set_cf(int c) { set_eflags((get_eflags() & ~1u) | (c ? 1u : 0u)); }

static inline void dos_error(uint16_t code) {
    R(0) = code;
    set_cf(1);
}

void set_seg(int s, uint16_t sel);
void sel_fixed(uint16_t sel, uint32_t base);
void read_str(uint32_t a, char *out, size_t n); /* a text in M */

int dos_file_call(uint8_t ah, uint8_t al); /* int 21h's functions for files; 0: it is none of them */
extern uint32_t dta;                       /* where find file puts what it finds */

/* as at power-on; and their part of the game's state (snap.c) */
void files_init(void);
void files_reset(void);
void dpmi_reset(void);
void dpmi_init(void);
void bios_reset(void);
void bios_init(void);
