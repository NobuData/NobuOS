/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - system calls, checked from user mode against the published
 * documentation.
 *
 * Built into the ROM with TESTS=1, and as CALLTEST.PRG (make tos-test) so the
 * same checks can be run on another TOS to test the tests.
 */
#include "trap.h"

#ifndef PROGRAM
#include "../src/boot.h"
#include "draw.h"
#else
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;
#endif

/* The log: "ok   name" or "FAIL name" lines, read by tools/runtests.py. */
struct log { u32 magic; u16 length; u16 passed; u16 failed; char text[2560]; };
struct log test_log;

/* Medium resolution gets the same tests, marked in the log. */
static const char *where;

static void put(const char *s)
{
    while (*s)
        test_log.text[test_log.length++] = *s++;
}

/* Record one result, and show it.  When the log gets long, only failures are kept. */
void check(const char *name, int ok)
{
    u16 from = test_log.length;

    put(ok ? "ok   " : "FAIL ");
    if (where)
        put(where);
    put(name);
    put("\r\n");
    test_log.text[test_log.length] = 0;
    Cconws(test_log.text + from);
    if (ok && from > 1536)
        test_log.length = from;
    if (ok)
        test_log.passed++;
    else
        test_log.failed++;
}

/* ------------------------------------------------ supervisor-mode helpers --- */

static volatile u32 peek_at;
static long peek_l(void) { return *(volatile u32 *)peek_at; }
static u32 sysvar(u32 a) { peek_at = a; return Supexec(peek_l); }

static volatile u32 poke_value;
static long poke_l(void) { *(volatile u32 *)peek_at = poke_value; return 0; }
static void set_sysvar(u32 a, u32 v) { peek_at = a; poke_value = v; Supexec(poke_l); }

static long get_sr(void)
{
    short sr;
    __asm__ volatile("move.w sr,%0" : "=d"(sr));
    return sr;
}

/*
 * Changes every register a trap has to keep.  Pure assembly: a compiled
 * function would politely restore them itself and prove nothing.
 */
extern long trash(void);
__asm__(".text\n"
        ".globl trash\ntrash: moveq #-1,d3\n\tmove.l d3,d4\n\tmove.l d3,d5\n\tmove.l d3,d6\n\t"
        "move.l d3,d7\n\tmove.l d3,a3\n\tmove.l d3,a4\n\tmove.l d3,a5\n\tmove.l d3,a6\n\t"
        "move.l #0x12345678,d0\n\trts\n");

/* 1 if Supexec kept d3-d7/a3-a6 while trash() destroyed them */
static int keeps_registers(void)
{
    long bad;
    __asm__ volatile(
        "movem.l d3-d7/a3-a6,-(sp)\n\t"
        "move.l #0x33333333,d3\n\tmove.l #0x44444444,d4\n\tmove.l #0x55555555,d5\n\t"
        "move.l #0x66666666,d6\n\tmove.l #0x77777777,d7\n\tmove.l #0x3A3A3A3A,a3\n\t"
        "move.l #0x4A4A4A4A,a4\n\tmove.l #0x5A5A5A5A,a5\n\tmove.l #0x6A6A6A6A,a6\n\t"
        "pea trash\n\tmove.w #38,-(sp)\n\ttrap #14\n\taddq.l #6,sp\n\t"
        "moveq #0,d0\n\t"
        "cmp.l #0x33333333,d3\n\tbne.s 1f\n\tcmp.l #0x44444444,d4\n\tbne.s 1f\n\t"
        "cmp.l #0x55555555,d5\n\tbne.s 1f\n\tcmp.l #0x66666666,d6\n\tbne.s 1f\n\t"
        "cmp.l #0x77777777,d7\n\tbne.s 1f\n\tcmp.l #0x3A3A3A3A,a3\n\tbne.s 1f\n\t"
        "cmp.l #0x4A4A4A4A,a4\n\tbne.s 1f\n\tcmp.l #0x5A5A5A5A,a5\n\tbne.s 1f\n\t"
        "cmp.l #0x6A6A6A6A,a6\n\tbne.s 1f\n\tmoveq #1,d0\n"
        "1:\tmovem.l (sp)+,d3-d7/a3-a6\n\tmove.l d0,%0"
        : "=g"(bad) : : "d0", CLOBBER);
    return bad;
}

/* ------------------------------------------------------------- interrupts --- */

static volatile u16 ticks;
static void __attribute__((used)) count_vbl(void) { ticks++; }

/* Timer A: count, then acknowledge (bit 5 of in-service register A). */
extern void timer_a(void);
extern void on_illegal(void);
extern void on_timer_tick(void);
extern volatile u16 timer_a_count, illegal_count, etv_count;
__asm__(".text\n"
        ".globl timer_a, on_illegal, on_timer_tick\ntimer_a: addq.w #1,timer_a_count\n\tmove.b #0xDF,0xfffffa0f.w\n\trte\n"
        "on_illegal: addq.w #1,illegal_count\n\taddq.l #2,2(sp)\n\trte\n"
        "on_timer_tick: addq.w #1,etv_count\n\tmove.l old_etv,-(sp)\n\trts\n"
        ".comm timer_a_count,2\n.comm illegal_count,2\n.comm etv_count,2\n.comm old_etv,4\n");
extern u32 old_etv;

static void wait_frames(u16 n)
{
    while (n--)
        Vsync();
}

/* ------------------------------------------------------------------ tests --- */

static void test_gemdos(void)
{
    long ssp;

    check("Sversion", Sversion() != 0 && Sversion() != 0xFFE0);
    check("Super ask", Super(1) == 0);
    ssp = Super(0);
    int entered = Super(1) == -1 && (get_sr() & 0x2000);
    Super(ssp);
    check("Super enter", entered);
    check("Super leave", Super(1) == 0);
    check("unknown GEMDOS", T_w(1, 0x7F) == -32);
}

static void test_bios(void)
{
    u32 old = Setexc(4, -1);

    check("Setexc ask", old == sysvar(0x10));
    check("Setexc set", (u32)Setexc(4, on_illegal) == old && (u32)Setexc(4, -1) == (u32)on_illegal);
    illegal_count = 0;
    __asm__ volatile("illegal");
    check("exceptions", illegal_count == 1);
    Setexc(4, old);
    check("Tickcal", Tickcal() == 20);
    check("Drvmap", (u32)Drvmap() == sysvar(0x4C2));
}

static void test_screen(void)
{
    static u16 palette[16];
    u32 log = Logbase(), phys = Physbase();
    int ok;
    u16 c;

    check("Logbase", log == sysvar(0x44E));
    check("Physbase", phys == log && !(phys & 255));
    check("Getrez", Getrez() >= 0 && Getrez() <= 2 && Getrez() == (short)(sysvar(0x44C) >> 24));
    Setscreen(log - 0x100, -1L, -1);
    ok = (u32)Logbase() == log - 0x100 && (u32)Physbase() == phys;
    Setscreen(log, phys - 0x100, -1);
    check("Setscreen log", ok);
    Vsync();
    check("Setscreen phys", (u32)Logbase() == log && (u32)Physbase() == phys - 0x100);
    Setscreen(-1L, phys, -1);

    for (u16 i = 0; i < 16; i++)
        palette[i] = Setcolor(i, -1);
    c = palette[5];
    check("Setcolor", (u16)Setcolor(5, 0x123) == c && Setcolor(5, -1) == 0x123);
    Setpalette(palette);
    wait_frames(2);
    check("Setpalette", (u16)Setcolor(5, -1) == c);
    check("Blitmode ask", (Blitmode(-1) & ~3) == 0);
    if (Blitmode(-1) & 2) {
        short old = Blitmode(-1);
        Blitmode(0);
        int off = Blitmode(-1) == 2;
        Blitmode(1);
        check("Blitmode set", off && Blitmode(-1) == 3);
        Blitmode(old);
    }
}

static void test_supervisor(void)
{
    check("Supexec", Supexec(get_sr) & 0x2000);
    check("Supexec result", Supexec(trash) == 0x12345678);
    check("Supexec regs", keeps_registers());
}

/* a * b modulo 2^32 with the 68000's 16-bit multiply */
static u32 mul(u32 a, u32 b)
{
    return (u32)(u16)a * (u16)b +
           (((u32)(u16)(a >> 16) * (u16)b + (u32)(u16)a * (u16)(b >> 16)) << 16);
}

/* Random returns seed >> 8, so the next value has only 256 possible seeds. */
static int follows(u32 now, u32 next)
{
    for (u16 low = 0; low < 256; low++)
        if ((mul(now << 8 | low, 3141592621UL) + 1) >> 8 == next)
            return 1;
    return 0;
}

static void test_random(void)
{
    u32 a = Random(), b = Random(), c = Random();
    u32 all_or = 0, all_and = 0xFFFFFFFF, last = Random();
    int repeats = 0;

    for (u16 i = 0; i < 200; i++) {
        u32 r = Random();
        repeats += r == last;
        all_or |= r;
        all_and &= r;
        last = r;
    }
    check("Random formula", follows(a, b) && follows(b, c));
    check("Random 24 bits", all_or == 0xFFFFFF && all_and == 0);
    check("Random changes", repeats == 0);
}

static void test_clocks(void)
{
    u32 f, h, queue;

    Vsync();
    f = sysvar(0x466);
    h = sysvar(0x4BA);
    wait_frames(60);
    f = sysvar(0x466) - f;
    h = sysvar(0x4BA) - h;
    check("Vsync", f >= 60 && f <= 61);
    check("200 Hz clock", h >= 165 && h <= 245);    /* 60 frames at 50-71 Hz */

    old_etv = Setexc(0x100, on_timer_tick);
    etv_count = 0;
    wait_frames(60);
    Setexc(0x100, old_etv);
    check("etv_timer", etv_count >= 41 && etv_count <= 62);

    queue = sysvar(0x456) + 4 * 7;
    set_sysvar(queue, (u32)count_vbl);
    ticks = 0;
    wait_frames(10);
    set_sysvar(queue, 0);
    check("VBL queue", ticks >= 9 && ticks <= 11);
}

static void test_mfp(void)
{
    u16 n;

    Xbtimer(0, 7, 246, timer_a);            /* 2.4576 MHz / 200 / 246 = 50 Hz */
    timer_a_count = 0;
    wait_frames(60);
    n = timer_a_count;
    check("Xbtimer", n >= 41 && n <= 62);
    Jdisint(13);
    n = timer_a_count;
    wait_frames(10);
    check("Jdisint", timer_a_count == n);
    Jenabint(13);
    wait_frames(10);
    check("Jenabint", timer_a_count > n);
    Xbtimer(0, 0, 0, -1L);
    Jdisint(13);
    Mfpint(13, timer_a);
    check("Mfpint", sysvar(0x134) == (u32)timer_a);
    Jdisint(13);
}

static void test_sound_chip(void)
{
    u8 old = Giaccess(0, 11);
    int ok;

    Giaccess(0xA5, 11 | 0x80);
    ok = Giaccess(0, 11) == 0xA5;
    Giaccess(old, 11 | 0x80);
    check("Giaccess", ok && Giaccess(0, 11) == old);
    old = Giaccess(0, 14);
    Ongibit(0x40);
    check("Ongibit", Giaccess(0, 14) == (old | 0x40));
    Offgibit(0xBF);
    check("Offgibit", Giaccess(0, 14) == (old & 0xBF));
    Giaccess(old, 14 | 0x80);
}

static void test_cookies(void)
{
    u32 jar = sysvar(0x5A0), name;
    int found = 0;

    for (u16 i = 0; jar && i < 32 && (name = sysvar(jar)) != 0; i++, jar += 8)
        found |= name == 0x5F4D4348;        /* _MCH */
    check("cookie jar", found);
}

/* End with a clean screen: the totals, and whatever failed. */
static void report(void)
{
    char number[8];
    const char *line = test_log.text;

    Cconws("\033E");
    for (u16 i = 0; i < 2; i++) {
        u16 n = i ? test_log.failed : test_log.passed, at = 7;

        number[at] = 0;
        do {
            number[--at] = '0' + n % 10;
            n /= 10;
        } while (n);
        Cconws(number + at);
        Cconws(i ? " failed\r\n\n" : " passed, ");
    }
    while (line < test_log.text + test_log.length) {
        char *end = (char *)line;

        while (*end != '\n')
            end++;
        if (line[0] == 'F') {
            char keep = end[1];

            end[1] = 0;
            Cconws(line);
            end[1] = keep;
        }
        line = end + 1;
    }
}

static void test_all(void)
{
    test_gemdos();
    test_bios();
    test_supervisor();
    test_screen();
    test_random();
    test_clocks();
    test_mfp();
    test_sound_chip();
    test_cookies();
#ifndef PROGRAM
    Supexec(test_console);
    test_memory();
    test_programs();
    test_aes();
    test_resources();
    test_menus();
    test_asking();
    test_frames();
    test_beside();
    test_launch();
    test_files();
    test_formatting();
    test_copying();
#endif
}

static volatile u8 shifter;
static long read_shifter(void) { return shifter = *(volatile u8 *)0xFFFF8260 & 3; }

/* Change resolution and make sure both the system and the Shifter did. */
static int switch_to(short rez)
{
    Setscreen(-1L, -1L, rez);
    Supexec(read_shifter);
#ifndef PROGRAM
    Supexec(set_palette);
#endif
    return Getrez() == rez && shifter == rez && sysvar(0x44C) >> 24 == (u32)rez;
}

/*
 * Run everything in every resolution the monitor can show: low and medium on
 * a color monitor, high on a mono one.  Called in user mode.
 */
void test_main(void)
{
    test_all();
    if (Getrez() == 0) {
        int ok = switch_to(1);

        where = "medium: ";
        test_all();
        where = 0;
        check("to medium", ok);
        check("back to low", switch_to(0));
    }
    report();
    test_log.magic = 0x54455354;            /* "TEST": the log is complete */
}

#ifndef PROGRAM
/* The ROM's test run: drawing first, then the system calls in user mode. */
void run_tests(void)
{
    set_palette();
    console_init();
    floppy_init();
    hard_init();
    shell_init();
    test_blitter();
    test_vdi();
    test_objects();
    __asm__ volatile("move.l %0,usp\n\tmove.l %1,a0\n\tmove.w #0x0300,sr\n\tjsr (a0)"
                     : : "a"(TEST_STACK), "g"(test_main) : "d0", CLOBBER);
    for (;;)
        ;
}
#endif
