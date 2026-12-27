/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS - bring up the parts programs rely on, once RAM is known good.
 */
#include "boot.h"
#include "../test/trap.h"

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
    static const u8 pen[16] = { 0, 15, 1, 2, 4, 6, 3, 5, 7, 8, 9, 10, 12, 14, 11, 13 };
    extern u16 asked[16][3];                /* vdi.s: 0 to 1000 for each gun */
    u8 rez = REG8(0x44C);

    for (u16 i = 0; i < 16; i++) {
        /* the last color in use is black in medium and in high */
        u16 c = (rez == 1 && i == 3) || (rez == 2 && i == 1) ? 0 : rgb[i];

        /* the STE keeps the lowest bit of each gun in bit 3 */
        ((volatile u16 *)0xFFFF8240)[i] = (c >> 1 & 0x777) | (c & 0x111) << 3;

        c = rgb[pen[i]];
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

    vectors_init();
    move_screen();
    REG32(0x4F2) = 0xE00000;        /* _sysbase */
    REG32(0x4C2) = 0;               /* _drvbits: no drives yet */
    blit_state = 3;                 /* boot_main has checked it is there */
    traps_init(cpu);
    interrupts_init();
    bcon_init();
    keyboard_init();
    mem_init();
    process_init();
    vdi_init();

    n = cookie(n, 0x5F435055, cpu);                             /* _CPU */
    n = cookie(n, 0x5F56444F, ste ? 0x10000 : 0);               /* _VDO */
    n = cookie(n, 0x5F534E44, ste ? 3 : 1);                     /* _SND */
    n = cookie(n, 0x5F4D4348, mste ? 0x10010 : ste ? 0x10000 : 0); /* _MCH */
    cookie(n, 0, sizeof cookies / 8);
    REG32(0x5A0) = (u32)cookies;    /* _p_cookies */
}

static void kilobytes(u16 n)
{
    char s[8], *p = s + 7;

    *p = 0;
    do
        *--p = '0' + n % 10;
    while (n /= 10);
    Cconws(p);
    Cconws(" KB");
}

/*
 * Stands in for a desktop until there are disks: runs the one program that is
 * built into the ROM, over and over.
 */
void shell(void)
{
    extern const u16 welcome[];
    u32 start = REG32(0x4BA);

    while (REG32(0x4BA) < start + 300)      /* leave the RAM result up a moment */
        ;
    set_palette();
    console_init();
    for (;;) {
        long page = load_image(welcome, 0, 0);

        if (page < 0) {
            Cconws("\033ENot enough memory to start a program.");
            for (;;)
                ;
        }
        /* The program's memory is not free now; Malloc(-1) tells afterwards. */
        long result = Pexec(6, 0L, page, 0L);

        /* It may have left the console in any state. */
        Cconws("\033q\033v\r\n\nThe program ended");
        if (result)
            Cconws((short)result == -32 ? " with Control-C" : " with an error");
        Cconws(".\r\nFree memory: ");
        kilobytes(Malloc(-1L) >> 10);
        Cconws(".\r\nPress a key to run it again.");
        Cnecin();
    }
}
