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
#ifdef TESTS
    REG32(0x432) = 0x12000;         /* 8 KB for the tests; see test/room.h */
#else
    REG32(0x432) = 0x10000;         /* _membot: first byte after the boot stack */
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
    cookie(n, 0, sizeof cookies / 8);
    REG32(0x5A0) = (u32)cookies;    /* _p_cookies */
}

/* ------------------------------------------------- until there is a desktop --- */

struct dta {
    char system[21];
    u8 attributes;
    u16 time, date, length[2];
    char name[14];
};

enum { MOST = 18 };                     /* programs shown at once */

static void number(u16 n)
{
    char s[8], *p = s + 7;

    *p = 0;
    do
        *--p = '0' + n % 10;
    while (n /= 10);
    Cconws(p);
}

static void copy_name(char *to, const char *from)
{
    while ((*to++ = *from++))
        ;
}

/* Start every program in the AUTO folder of the current drive, as TOS does. */
static void run_auto(void)
{
    static struct dta found;
    static char path[24];

    Fsetdta(&found);
    for (long r = Fsfirst("\\AUTO\\*.PRG", 7); r == 0; r = Fsnext()) {
        copy_name(path, "\\AUTO\\");
        copy_name(path + 6, found.name);
        Pexec(0, path, "", 0L);
        Fsetdta(&found);
    }
}

/* Say how the last program ended. */
static void ended(long result)
{
    Cconws("\033q\033v\r\n\n");
    if (result < 0) {
        Cconws(result == -39 ? "Not enough memory" : result == -66 ? "This is not a program, or it is damaged"
                                                                   : "The program could not be loaded");
        Cconws(" (");
        Cconout('-');
        number(-result);
        Cconws(").");
    } else {
        Cconws("The program ended");
        if (result)
            Cconws((short)result == -32 ? " with Control-C" : " with an error");
        Cconws(". Free memory: ");
        number(Malloc(-1L) >> 10);
        Cconws(" KB.");
    }
    Cconws("\r\nPress a key.");
    Cnecin();
}

/*
 * Stands in for a desktop: runs the AUTO folder of drive C, or of A if there is no
 * hard disk, then shows the programs on that drive and starts the one that is picked.
 */
void shell(void)
{
    extern const u16 welcome[];
    static struct dta found;
    static char names[MOST][16];
    static const char *const kinds[] = { "\\*.PRG", "\\*.TOS", "\\*.TTP" };
    u32 start = REG32(0x4BA);

    floppy_init();
    if (!(REG8(REG32(0xE00024)) & 8))       /* Alternate held: leave hard disks alone */
        hard_init();
    while (REG32(0x4BA) < start + 300)      /* leave the RAM result up a moment */
        ;
    set_palette();
    console_init();
    if (REG32(0x4C2) & 4) {                 /* start from drive C */
        *(volatile u16 *)0x446 = 2;
        Dsetdrv(2);
    }
    run_auto();
    for (;;) {
        u16 count = 0, drive = Dgetdrv();
        long result = -33;
        char key;

        Cconws("\033E\033q\033v\033f\033pNobuOS\033q  Drive ");
        Cconout('A' + drive);
        Cconws("\r\n\n1  the demo in this ROM\r\n");
        Fsetdta(&found);
        for (u16 k = 0; k < 3; k++) {
            result = Fsfirst(kinds[k], 1);
            for (long r = result; r == 0 && count < MOST; r = Fsnext())
                copy_name(names[count++], found.name);
            if (result != 0 && result != -33)
                break;                      /* no disk: once is enough */
        }
        for (u16 i = 0; i < count; i++) {
            Cconout('A' + i);
            Cconws("  ");
            Cconws(names[i]);
            Cconws("\r\n");
        }
        if (!count)
            Cconws(result == -33 ? "\r\nNo programs on this drive.\r\n"
                                 : "\r\nNo disk that can be read.\r\n");
        Cconws("\r\nPress a key to start one, Space to\r\nlook again, or Tab for another drive.");

        key = Cnecin();
        if (key >= 'a' && key <= 'z')
            key -= 32;
        if (key == '\t') {
            u32 there = REG32(0x4C2);

            do
                drive = (drive + 1) & 15;
            while (!(there >> drive & 1) && drive);
            Dsetdrv(drive);
        } else if (key == '1') {
            long page = load_image(welcome, 0, 0);

            Cconws("\033E");
            ended(page < 0 ? page : Pexec(6, 0L, page, 0L));
        } else if (key >= 'A' && key < 'A' + count) {
            static char path[20];

            copy_name(path, "\\");
            copy_name(path + 1, names[key - 'A']);
            Cconws("\033E");
            ended(Pexec(0, path, "", 0L));
        }
    }
}
