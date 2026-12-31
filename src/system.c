/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS - bring up the parts programs rely on, once RAM is known good.
 */
#include "boot.h"
#include "../test/trap.h"
#include "../programs/settings.h"

extern struct settings settings;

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
#ifdef TESTS
    REG32(0x432) = 0x14000;         /* 8 KB for the tests; see test/room.h */
#else
    REG32(0x432) = 0x12000;         /* _membot: after the boot stack, and 8 KB for shapes.s below it */
#endif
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
 * void set_palette(void): the colors of the System Settings.  Those that are standard have the
 * same roles as the VDI's default pens, so programs that never set a palette look right, but
 * they are picked from the STE's 4096 colors.
 */
void set_palette(void)
{
    static const u8 pen[16] = { 0, 15, 1, 2, 4, 6, 3, 5, 7, 8, 9, 10, 12, 14, 11, 13 };
    extern u16 asked[16][3];                /* vdi.s: 0 to 1000 for each gun */
    u8 rez = REG8(0x44C);

    for (u16 i = 0; i < 16; i++) {
        /* medium has white, blue, light gray and black; in high there are only two */
        u16 c = rez == 1 && i < 4 ? settings.medium[i] : settings.colors[i];

        if (rez == 2 && i < 2)
            c = i == settings.value[S_INVERSE] ? 0xFFF : 0;

        /* the STE keeps the lowest bit of each gun in bit 3 */
        ((volatile u16 *)0xFFFF8240)[i] = (c >> 1 & 0x777) | (c & 0x111) << 3;

        c = rez == 1 && (i == 2 || i == 3) ? settings.medium[i - 1] : rez == 2 ? (i ? 0 : 0xFFF) : settings.colors[pen[i]];
        for (u16 gun = 0; gun < 3; gun++, c <<= 4)
            asked[i][gun] = (u16)((c >> 8 & 15) * 1000 + 7) / 15;
    }
}

/* Install vectors, clocks, system calls, system variables and the cookie jar. */
void system_init(void)
{
    int cpu = cpu_type();
    int mste = probe_byte(&REG8(0xFFFF8E21));
    int ste = mste || probe_byte(&REG8(0xFFFF8901));
    u16 n = 0;

    settings_init();
    vectors_init();
    move_screen();
    REG32(0x4F2) = 0xE00000;        /* _sysbase */
    REG32(0x4C2) = 0;               /* _drvbits: no drives yet */
    blit_state = 3;                 /* boot_main has checked it is there */
    traps_init(cpu);
    interrupts_init();
    bcon_init();
    keyboard_init();
    floppy_vectors();
    cache_init();                   /* takes its memory from the top */
    mem_init();
    process_init();
    clock_init();
    files_init();
    vdi_init();
    aes_init();

    n = cookie(n, 0x5F435055, cpu);                             /* _CPU */
    n = cookie(n, 0x5F56444F, ste ? 0x10000 : 0);               /* _VDO */
    n = cookie(n, 0x5F534E44, ste ? 3 : 1);                     /* _SND */
    n = cookie(n, 0x5F4D4348, mste ? 0x10010 : ste ? 0x10000 : 0); /* _MCH */
    n = cookie(n, SETTINGS_COOKIE, (u32)&settings);
    cookie(n, 0, sizeof cookies / 8);
    REG32(0x5A0) = (u32)cookies;    /* _p_cookies */
}
