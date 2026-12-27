/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS - bring up the parts programs rely on, once RAM is known good.
 */
#include "boot.h"

static u32 cookies[16];             /* name, value pairs; a zero name ends it */
extern u16 blit_state;              /* traps.s */

/* Move the display to the top of RAM, where programs expect it. */
static void move_screen(void)
{
    const u32 *from = (const u32 *)0x10000;
    u32 at = (REG32(0x42E) - 0x8000) & ~0xFFUL;
    u32 *to = (u32 *)at;

    for (u16 i = 0; i < 32000 / 4; i++)
        to[i] = from[i];
    REG32(0x44E) = at;
    screen_at(at);
    REG32(0x432) = 0x10000;         /* _membot: first byte after the boot stack */
    REG32(0x436) = at;              /* _memtop */
}

/* Add a cookie; `used` counts pairs. */
static u16 cookie(u16 used, u32 name, u32 value)
{
    cookies[2 * used] = name;
    cookies[2 * used + 1] = value;
    return used + 1;
}

/*
 * The first 16 colors.  Same roles as the VDI's default pens, so programs that
 * never set a palette look right, but picked from the STE's 4096 colors.
 */
void set_palette(void)
{
    static const u16 rgb[16] = {
        0xFFF, 0xD33, 0x293, 0xEB3, 0x36C, 0x94B, 0x2AB, 0xCCC,
        0x777, 0xF99, 0x9D9, 0xFE9, 0x9BF, 0xD9E, 0x9DE, 0x000 };
    u8 rez = REG8(0x44C);

    for (u16 i = 0; i < 16; i++) {
        /* the last color in use is black in medium and in high */
        u16 c = (rez == 1 && i == 3) || (rez == 2 && i == 1) ? 0 : rgb[i];

        /* the STE keeps the lowest bit of each gun in bit 3 */
        ((volatile u16 *)0xFFFF8240)[i] = (c >> 1 & 0x777) | (c & 0x111) << 3;
    }
}

/* Install vectors, clocks, system calls, system variables and the cookie jar. */
void system_init(void)
{
    int cpu = cpu_type();
    int mste = probe_byte(&REG8(0xFFFF8E21));
    int ste = mste || probe_byte(&REG8(0xFFFF8901));
    u16 n = 0;

    vectors_init();
    move_screen();
    REG32(0x4F2) = 0xE00000;        /* _sysbase */
    REG32(0x4C2) = 0;               /* _drvbits: no drives yet */
    blit_state = 3;                 /* boot_main has checked it is there */
    traps_init(cpu);
    interrupts_init();
    bcon_init();
    keyboard_init();

    n = cookie(n, 0x5F435055, cpu);                             /* _CPU */
    n = cookie(n, 0x5F56444F, ste ? 0x10000 : 0);               /* _VDO */
    n = cookie(n, 0x5F534E44, ste ? 3 : 1);                     /* _SND */
    n = cookie(n, 0x5F4D4348, mste ? 0x10010 : ste ? 0x10000 : 0); /* _MCH */
    cookie(n, 0, sizeof cookies / 8);
    REG32(0x5A0) = (u32)cookies;    /* _p_cookies */
}

static long gemdos_l(u16 call, const char *text)
{
    register long d0 __asm__("d0");
    __asm__ volatile("move.l %1,-(sp)\n\tmove.w %2,-(sp)\n\ttrap #1\n\taddq.l #6,sp"
                     : "=d"(d0) : "g"(text), "dg"(call) : "d1", "d2", "a0", "a1", "a2", "cc", "memory");
    return d0;
}

/*
 * Stands in for a desktop until programs can be loaded: shows what is typed.
 * Goes through the same system calls a program would use.
 */
void typewriter(void)
{
    u32 start = REG32(0x4BA);
    char s[4] = { 0 };                      /* even size: see the Makefile */

    while (REG32(0x4BA) < start + 300)      /* leave the RAM result up a moment */
        ;
    set_palette();
    console_init();
    gemdos_l(9, "\033pNobuOS\033q  Nothing to boot yet.\r\n\nType to try the keyboard.\r\n\n\033e");
    for (;;) {
        s[0] = gemdos_l(8, 0);              /* Cnecin */
        s[1] = s[0] == '\r' ? '\n' : 0;
        gemdos_l(9, s);
    }
}
