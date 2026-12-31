/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * Shows what the VDI fills: circles, ellipses, boxes with round corners and areas with
 * corners, in any resolution, with colors, patterns and outlines.  After a key it draws
 * 600 of them and says how long that took; another key ends it.
 *
 *   make build/shapes.prg               a program for any TOS; it wants a text screen (.TOS)
 */
#include "../test/trap.h"
#include "page.h"
#include "vdi.h"

static short wide, high, pens;              /* pixels for one of 320 by 200, and colors */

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

/* How the next shape is filled: 1 solid, 2 a pattern, 3 a hatch; color 0, 1, 2 ... of those there are */
static void fill(short interior, short style, short color, short outline)
{
    vdi1(23, interior);
    vdi1(24, style);
    vdi1(25, pens > 4 ? 2 + color : pens > 2 ? 2 + (color & 1) : 1);
    vdi1(104, outline);
}

static void text(short x, short y, const char *s)
{
    short n = 0;

    while (*s)
        intin[n++] = *s++;
    ptsin[0] = x * wide;
    ptsin[1] = y * high;
    vdi(8, 1, n);
}

static void circle(short x, short y, short radius)
{
    ptsin[0] = x * wide;
    ptsin[1] = y * high;
    ptsin[2] = ptsin[3] = ptsin[5] = 0;
    ptsin[4] = radius * wide;
    contrl[5] = 4;
    vdi(11, 3, 0);
}

static void ellipse(short x, short y, short across, short down)
{
    corners(x * wide, y * high, across * wide, down * high);
    contrl[5] = 5;
    vdi(11, 2, 0);
}

static void box(short x1, short y1, short x2, short y2, short filled)
{
    corners(x1 * wide, y1 * high, x2 * wide, y2 * high);
    contrl[5] = filled ? 9 : 8;
    vdi(11, 2, 0);
}

/* Corners in hundredths of a square that is `size` wide, at x and y */
static void area(short x, short y, short size, const signed char *corners_of, short n)
{
    for (short i = 0; i < n; i++) {
        long across = corners_of[2 * i] * size, down = corners_of[2 * i + 1] * size;

        __asm__("divs.w #100,%0" : "+d"(across) : : "cc");
        __asm__("divs.w #100,%0" : "+d"(down) : : "cc");
        ptsin[2 * i] = (x + (short)across) * wide;
        ptsin[2 * i + 1] = (y + (short)down) * high;
    }
    vdi(9, n, 0);
}

static long read_clock(void) { return *(volatile long *)0x4BA; }

static unsigned short seed = 1;

/* 0 to n - 1, the same numbers every time */
static short any(short n)
{
    unsigned long wide_one;

    seed = seed * 25173 + 13849;
    wide_one = (unsigned short)(seed >> 3) * (unsigned long)(unsigned short)n;
    return wide_one >> 13;
}

/* 600 shapes of all kinds and sizes, and the time they took in hundredths of a second */
static void many(const signed char *star, const signed char *six)
{
    static char line[] = "600 shapes in   .   seconds";
    unsigned long start = Supexec(read_clock), ticks;
    unsigned short whole;

    for (short i = 0; i < 600; i++) {
        short x = 10 + any(300), y = 26 + any(160), size = 5 + any(i % 6 ? 16 : 44);

        fill(1 + i % 3, 1 + any(8), i % 14, i & 1);
        switch (i & 3) {
        case 0: circle(x, y, size); break;
        case 1: ellipse(x, y, size, 4 + any(20)); break;
        case 2: box(x - size, y - size / 2, x + size, y + size / 2, 1); break;
        case 3: area(x - size, y - size, 2 * size, i & 4 ? star : six, i & 4 ? 5 : 6); break;
        }
    }
    ticks = (Supexec(read_clock) - start) >> 1;         /* 200 in a second */
    whole = ticks;
    __asm__("divu.w #100,%0" : "+d"(ticks) : : "cc");
    line[14] = (unsigned short)ticks >= 10 ? '0' + (unsigned short)ticks / 10 : ' ';
    line[15] = '0' + (unsigned short)ticks % 10;
    whole = ticks >> 16;
    line[17] = '0' + whole / 10;
    line[18] = '0' + whole % 10;
    vdi1(23, 0);
    vdi1(104, 0);
    corners(0, 0, 320 * wide - 1, 14 * high);
    contrl[5] = 1;
    vdi(11, 2, 0);
    text(8, 10, line);
}

/* Draw them all, and wait for a key. */
long main(const struct page *page)
{
    static const signed char star[] = { 50, 0, 79, 90, 2, 35, 98, 35, 21, 90 };
    static const signed char six[] = { 25, 0, 75, 0, 100, 50, 75, 100, 25, 100, 0, 50 };
    static const signed char three[] = { 0, 100, 55, 0, 100, 80 };
    static const signed char arrow[] = { 0, 30, 55, 30, 55, 0, 100, 50, 55, 100, 55, 70, 0, 70 };
    short handle = open_screen();

    (void)page;
    if (!handle)
        return 1;
    wide = intout[0] > 319 ? 2 : 1;
    high = intout[1] > 199 ? 2 : 1;
    pens = intout[13];
    vdi(123, 0, 0);                         /* v_hide_c */
    corners(0, 0, intout[0], intout[1]);
    intin[0] = 1;
    vdi(129, 2, 1);
    Cconws("\033E\033f");
    text(8, 10, "Circles are round on any monitor");
    fill(1, 1, 0, 1);
    circle(16, 44, 6);
    fill(1, 1, 1, 1);
    circle(46, 44, 11);
    fill(2, 4, 2, 1);
    circle(90, 44, 17);
    fill(2, 9, 3, 1);
    circle(150, 44, 24);
    fill(3, 3, 4, 1);
    circle(232, 44, 30);

    text(8, 88, "Ellipses, and boxes with round corners");
    fill(2, 6, 5, 1);
    ellipse(38, 118, 32, 18);
    fill(3, 6, 6, 1);
    ellipse(94, 118, 14, 24);
    fill(2, 2, 7, 1);
    box(118, 96, 178, 140, 1);
    fill(1, 1, 8, 0);
    box(188, 96, 248, 140, 1);
    vdi1(17, 1);
    box(258, 96, 312, 140, 0);

    text(8, 156, "Areas with any corners");
    fill(1, 1, 9, 1);
    area(10, 160, 36, star, 5);
    fill(3, 5, 10, 1);
    area(70, 160, 36, six, 6);
    fill(2, 8, 11, 1);
    area(130, 160, 36, three, 3);
    fill(2, 16, 12, 1);
    area(190, 160, 36, arrow, 7);
    fill(1, 1, 13, 0);
    area(250, 160, 36, star, 5);
    Crawcin();
    vdi(3, 0, 0);                           /* v_clrwk */
    many(star, six);
    Crawcin();
    vdi(handle == 1 ? 2 : 101, 0, 0);
    return 0;
}
