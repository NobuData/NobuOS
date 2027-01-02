/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * Time the same system calls on any TOS.  Each one is repeated for about a
 * second, with interrupts running as usual, and shown in calls per second.
 *
 *   make build/bench.prg                a program for any TOS
 *   make B=build/bench PROGRAM=bench    a ROM that runs it
 *
 * The results also go to BENCH.TXT if there are files.
 */
#include "../test/trap.h"
#include "page.h"
#include "vdi.h"

static short width, height;

static long read_clock(void) { return *(volatile long *)0x4BA; }

static void rectangle(short x1, short y1, short x2, short y2)
{
    corners(x1, y1, x2, y2);
    vdi(114, 2, 0);
}

static void solid(short color)
{
    vdi1(23, 1);
    vdi1(25, color);
}

static void line(short x2, short y2)
{
    corners(0, 0, x2, y2);
    vdi(6, 2, 0);
}

static void letters(short x, short n)
{
    for (short i = 0; i < n; i++)
        intin[i] = 'A' + (i & 15);
    ptsin[0] = x;
    ptsin[1] = 50;
    vdi(8, 1, n);
}

static void bold20(void)
{
    vdi1(106, 1);                           /* vst_effects */
    letters(80, 20);
    vdi1(106, 0);
}
static void upward20(void)
{
    vdi1(13, 900);                          /* vst_rotation */
    letters(160, 20);
    vdi1(13, 0);
}

static void console_line(void)  { Cconws("\033HThe quick brown fox jumps over the dog"); }
static void console_scroll(void) { Cconws("\033Y8 \n"); }
static void memory(void)        { Mfree(Malloc(1000L)); }
static void small(void)         { rectangle(8, 60, 23, 75); }
static void large(void)         { rectangle(0, 0, 319, 99); }
static void row(void)           { rectangle(120, 60, 199, 60); }
static void hidden(void)        { rectangle(0, 1000, 319, 1099); }
static void letter(void)        { letters(16, 1); }
static void words40(void)       { letters(0, 40); }
static void words40_shifted(void) { letters(3, 39); }
static void level(void)         { line(319, 0); }
static void upright(void)       { line(0, 199); }
static void diagonal(void)      { line(199, 199); }
static void shallow(void)       { line(319, 20); }
static void scroll(void)
{
    static const struct raster screen;

    corners(0, 8, width, height);
    ptsin[4] = 0;
    ptsin[5] = 0;
    ptsin[6] = width;
    ptsin[7] = height - 8;
    set_raster(7, &screen);
    set_raster(9, &screen);
    intin[0] = 3;
    vdi(109, 4, 1);
}
static void pattern(void)
{
    vdi1(23, 2);
    vdi1(24, 9);
    rectangle(0, 0, 319, 99);
    vdi1(23, 1);
}

static void circle(short radius)
{
    ptsin[0] = 160;
    ptsin[1] = 100;
    ptsin[2] = ptsin[3] = ptsin[5] = 0;
    ptsin[4] = radius;
    contrl[5] = 4;
    vdi(11, 3, 0);
}
static void circle8(void)       { circle(8); }
static void circle50(void)      { circle(50); }
static void ellipse(void)
{
    vdi1(23, 2);
    vdi1(24, 9);
    corners(160, 100, 150, 90);
    contrl[5] = 5;
    vdi(11, 2, 0);
    vdi1(23, 1);
}
static void rounded(void)
{
    corners(100, 60, 219, 139);
    contrl[5] = 9;
    vdi(11, 2, 0);
}
static void pie(void)
{
    intin[0] = 300;
    intin[1] = 1200;
    ptsin[0] = 160;
    ptsin[1] = 100;
    ptsin[2] = ptsin[3] = ptsin[4] = ptsin[5] = ptsin[7] = 0;
    ptsin[6] = 50;
    contrl[5] = 3;
    vdi(11, 4, 2);
}
static void arc(void)
{
    intin[0] = 0;
    intin[1] = 3600;
    ptsin[0] = 160;
    ptsin[1] = 100;
    ptsin[2] = ptsin[3] = ptsin[4] = ptsin[5] = ptsin[7] = 0;
    ptsin[6] = 50;
    contrl[5] = 2;
    vdi(11, 4, 2);
}
static void wide_line(void)
{
    ptsin[0] = 7;
    vdi(16, 1, 0);                          /* vsl_width */
    corners(60, 40, 260, 160);
    vdi(6, 2, 0);
    ptsin[0] = 1;
    vdi(16, 1, 0);
}
static void marks(void)
{
    for (short i = 0; i < 8; i++) {
        ptsin[2 * i] = 20 + 38 * i;
        ptsin[2 * i + 1] = 40 + 16 * i;
    }
    vdi(7, 8, 0);
}
/* v_contourfill fills in the color that is there, so every call finds the same: first the
   inside of a circle, then a rectangle that the clipping cuts out.  The two are the last:
   they leave the clipping rectangle and the fill color as they need them. */
static void pour(void)
{
    ptsin[0] = 160;
    ptsin[1] = 100;
    intin[0] = 1;                           /* up to black */
    vdi(103, 1, 1);
}
static void pour_round(void)
{
    static short ready;

    if (!ready) {
        ready = 1;
        solid(0);
        corners(100, 40, 219, 159);
        vdi(114, 2, 0);                     /* vr_recfl */
        arc();
    }
    pour();
}
static void pour_box(void)
{
    static short ready;

    if (!ready) {
        ready = 1;
        corners(100, 60, 219, 139);
        vdi(114, 2, 0);
        intin[0] = 1;
        vdi(129, 2, 1);
    }
    pour();
}
static void triangle(void)
{
    corners(60, 20, 260, 100);
    ptsin[4] = 100;
    ptsin[5] = 180;
    vdi(9, 3, 0);
}

/* Reading a file that is in the cache: what is timed is the copying. */
static char room[8002] __attribute__((aligned(2)));
static short file_of(void)
{
    static short file;

    if (!file) {
        file = Fcreate("BENCH.TMP", 0);
        Fwrite(file, 8000L, room);
    }
    Fseek(0L, file, 0);
    return file;
}
static void read_even(void)     { Fread(file_of(), 8000L, room); }
static void read_odd(void)      { Fread(file_of(), 8000L, room + 1); }
static void read_small(void)    { Fread(file_of(), 40L, room); }
static void read_small_odd(void) { Fread(file_of(), 40L, room + 1); }

static const struct test { const char *name; void (*run)(void); } tests[] = {
    { "Malloc and Mfree      ", memory },
    { "Cconws, 38 letters    ", console_line },
    { "console, scroll a line", console_scroll },
    { "rectangle 16 x 16     ", small },
    { "rectangle 80 x 1      ", row },
    { "rectangle 320 x 100   ", large },
    { "the same, pattern     ", pattern },
    { "the same, clipped away", hidden },
    { "text, 1 letter        ", letter },
    { "text, 40 letters      ", words40 },
    { "text, 39 at column 3  ", words40_shifted },
    { "line, level 320       ", level },
    { "line, upright 200     ", upright },
    { "line, 45 degrees 200  ", diagonal },
    { "line, 320 x 20        ", shallow },
    { "scroll all the screen ", scroll },
    { "circle, radius 8      ", circle8 },
    { "circle, radius 50     ", circle50 },
    { "ellipse 300 x 180, pat", ellipse },
    { "round box 120 x 80    ", rounded },
    { "triangle 200 x 160    ", triangle },
    { "pie, radius 50, 90 deg", pie },
    { "arc, radius 50, round ", arc },
    { "line 200 x 120, 7 wide", wide_line },
    { "8 markers, 11 high    ", marks },
    { "text, 20 letters, bold", bold20 },
    { "text, 20 letters, up  ", upward20 },
    { "Fread 8000 bytes      ", read_even },
    { "the same, odd address ", read_odd },
    { "Fread 40 bytes        ", read_small },
    { "the same, odd address ", read_small_odd },
    { "pour, circle radius 50", pour_round },
    { "pour, box 120 x 80    ", pour_box },
};
enum { TESTS = sizeof tests / sizeof *tests };

/* n / d without the 32-bit division a 68000 lacks; the answer fits 16 bits */
static unsigned short divide(unsigned long n, unsigned short d)
{
    __asm__("divu.w %1,%0" : "+d"(n) : "d"(d) : "cc");
    return n;
}

static char report[TESTS * 34 + 1];

/* The AES owns the screen if it runs; its handle opens a virtual workstation. */
static short open_screen(void)
{
    static short aes[5] = { 10, 0, 1, 0, 0 }, global[15], in[16], out[8];
    static long addresses[4];
    static void *const block[6] = { aes, global, in, out, addresses, addresses };
    register long d0 __asm__("d0") = 200;
    register const void *d1 __asm__("d1") = block;

    __asm__ volatile("trap #2" : "+d"(d0) : "d"(d1) : "d2", "a0", "a1", "a2", "cc", "memory");  /* appl_init */
    if (!global[0])
        return open_vdi(1);
    aes[0] = 77;                        /* graf_handle */
    aes[2] = 5;
    d0 = 200;
    d1 = block;
    __asm__ volatile("trap #2" : "+d"(d0) : "d"(d1) : "d2", "a0", "a1", "a2", "cc", "memory");
    contrl[6] = out[0];
    return open_vdi(100);
}

/* Run every test, then show and save the results. */
long main(const struct page *page)
{
    short handle = open_screen(), length = 0;
    char *s = report;

    (void)page;
    if (!handle)
        return 1;
    width = intout[0];
    height = intout[1];
    vdi(123, 0, 0);                         /* v_hide_c */
    corners(0, 0, width, height);
    intin[0] = 1;
    vdi(129, 2, 1);                         /* clip to the screen */
    solid(1);
    Cconws("\033f");
    for (short i = 0; i < TESTS; i++) {
        unsigned long start = Supexec(read_clock), now;
        unsigned short calls = 0, ticks, whole;

        while ((unsigned long)Supexec(read_clock) == start)
            ;
        start++;
        do {
            for (short k = 0; k < 4; k++)
                tests[i].run();
            calls += 4;
            now = Supexec(read_clock);
        } while (now < start + 200 && calls < 60000);
        ticks = now - start;
        whole = divide(calls * 200UL, ticks);
        for (const char *n = tests[i].name; *n;)
            *s++ = *n++;
        for (short k = 6; k > 0; k--) {
            s[k] = whole || k == 6 ? '0' + whole % 10 : ' ';
            whole /= 10;
        }
        *s = ' ';
        s += 7;
        *s++ = '\r';
        *s++ = '\n';
    }
    *s = 0;
    length = s - report;
    vdi(3, 0, 0);
    Cconws("\033E\033vCalls per second\r\n\n");
    Cconws(report);
    {
        long file = TRAP(1, W(3) L(2) W(1), 8, IW(0x3C), IL("BENCH.TXT"), IW(0));

        if ((short)file >= 0) {
            TRAP(1, L(4) L(3) W(2) W(1), 12, IW(0x40), IW(file), IL((long)length), IL(report));
            T_ww(1, 0x3E, file);
        }
    }
    Fclose(file_of());
    Fdelete("BENCH.TMP");
    Crawcin();
    vdi(handle == 1 ? 2 : 101, 0, 0);
    return 0;
}
