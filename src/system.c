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

    n = cookie(n, 0x5F435055, cpu);                             /* _CPU */
    n = cookie(n, 0x5F56444F, ste ? 0x10000 : 0);               /* _VDO */
    n = cookie(n, 0x5F534E44, ste ? 3 : 1);                     /* _SND */
    n = cookie(n, 0x5F4D4348, mste ? 0x10010 : ste ? 0x10000 : 0); /* _MCH */
    cookie(n, 0, sizeof cookies / 8);
    REG32(0x5A0) = (u32)cookies;    /* _p_cookies */
}
