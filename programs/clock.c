/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * A clock that stays on the screen beside other programs: a desk accessory.  Renamed to
 * CLOCK.PRG it runs as a program.
 *
 *   make build/clock.acc                for any TOS; goes into the root folder of the boot disk
 */
#include "../test/trap.h"
#include "page.h"
#include "vdi.h"
#include "aes.h"

struct rect { short x, y, w, h; };
enum { KIND = 0x2B };                       /* name, close, move, size */

static short window, wide, tall, square, station;
static unsigned short shown;                /* the time in the window, as GEMDOS has it */
static struct rect room;

/* Sines of 0, 6, ... 90 degrees, times 256 */
static const short sines[16] = { 0, 27, 53, 79, 104, 128, 150, 171, 190, 207, 222, 234, 243, 250, 255, 256 };

static short sine(short n)
{
    n = (short)((unsigned short)n % 60);
    return n < 15 ? sines[n] : n < 30 ? sines[30 - n] : n < 45 ? -sines[n - 30] : -sines[60 - n];
}

static struct rect wind_get(short field)
{
    aes_in[0] = window;
    aes_in[1] = field;
    aes(104);
    return (struct rect){ aes_out[1], aes_out[2], aes_out[3], aes_out[4] };
}

static void wind_set(short field, short a, short b, short c, short d)
{
    aes_in[0] = window;
    aes_set(1, field, a, b, c, d);
    aes(105);
}

static short most(short a, short b)  { return a > b ? a : b; }
static short least(short a, short b) { return a < b ? a : b; }

/* n parts of 256 of a length */
static short part(short n, short all)
{
    long both;

    __asm__("move.w %1,%0\n\tmuls.w %2,%0\n\tasr.l #8,%0" : "=&d"(both) : "d"(n), "d"(all) : "cc");
    return both;
}

/* A line from the middle: which way in sixtieths of a turn, and from where to where */
static void hand(const struct rect *in, short way, short from, short to, short thick)
{
    short rx = in->w >> 1, ry = in->h >> 1, x = in->x + rx, y = in->y + ry, s = sine(way), c = sine(way + 15);

    ptsin[0] = thick;
    ptsin[1] = 0;
    vdi(16, 1, 0);
    corners(x + part(part(s, from), rx), y - part(part(c, from), ry), x + part(part(s, to), rx), y - part(part(c, to), ry));
    vdi(6, 2, 0);
}

static void face(struct rect in, unsigned short time)
{
    unsigned short hours = time >> 11, minutes = time >> 5 & 63, seconds = (time & 31) * 2, color = wide == 320;

    vdi1(17, 1);
    for (short i = 0; i < 60; i += 5)
        hand(&in, i, (unsigned short)i % 15 ? 220 : 200, 236, (unsigned short)i % 15 ? 1 : 3);
    hand(&in, (hours % 12) * 5 + minutes / 12, 0, 130, 3);
    hand(&in, minutes, 0, 190, 3);
    vdi1(17, color ? 2 : 1);
    hand(&in, seconds, 0, 215, 1);
}

/* Draw what can be seen of a part of the window. */
static void draw(const struct rect *what)
{
    struct rect in = wind_get(4), r;

    aes_in[0] = 1;
    aes(107);
    graf_mouse(256);
    contrl[6] = station;
    for (r = wind_get(11); r.w && r.h; r = wind_get(12)) {
        short x = most(r.x, what->x), y = most(r.y, what->y);
        short x2 = least(r.x + r.w, what->x + what->w) - 1, y2 = least(r.y + r.h, what->y + what->h) - 1;

        if (x > x2 || y > y2)
            continue;
        corners(x, y, x2, y2);
        intin[0] = 1;
        vdi(129, 2, 1);
        vdi1(25, 0);
        corners(x, y, x2, y2);
        vdi(114, 2, 0);
        face(in, shown);
    }
    graf_mouse(257);
    aes_in[0] = 0;
    aes(107);
}

/* A new time: the name of the window, and the hands */
static void tick(int always)
{
    static char name[] = "00:00:00";
    unsigned short now = Tgettime();
    struct rect in;

    if (now == shown && !always)
        return;
    shown = now;
    for (short i = 0; i < 3; i++) {
        unsigned short n = i == 0 ? now >> 11 : i == 1 ? now >> 5 & 63 : (now & 31) * 2;

        name[3 * i] = '0' + n / 10;
        name[3 * i + 1] = '0' + n % 10;
    }
    wind_set(2, (long)name >> 16, (long)name, 0, 0);
    if (always)
        return;
    in = wind_get(4);
    draw(&in);
}

static void open_clock(void)
{
    if (window > 0) {
        wind_set(10, 0, 0, 0, 0);
        return;
    }
    aes_in[0] = 0;
    aes_in[1] = 4;
    aes(104);
    room = (struct rect){ aes_out[1], aes_out[2], aes_out[3], aes_out[4] };
    aes_in[0] = KIND;
    aes_set(1, room.x, room.y, room.w, room.h, 0);
    window = aes(100);
    if (window <= 0)
        return;
    tick(1);
    aes_in[0] = window;
    aes_set(1, room.x + room.w - 8 * square, room.y + square, 7 * square, tall == 200 && wide == 640 ? 4 * square : 7 * square, 0);
    aes(101);
}

static void close_clock(void)
{
    aes_in[0] = window;
    aes(102);
    aes(103);
    window = 0;
}

/* The clock, until its window is closed; as an accessory for ever. */
long main(struct page *page, long accessory)
{
    short id = aes(10), number = -1, m[8];

    (void)page;
    if (id < 0)
        return 1;
    aes(77);
    contrl[6] = aes_out[0];
    station = open_vdi(100);
    wide = intout[0] + 1;
    tall = intout[1] + 1;
    square = wide == 320 ? 12 : 20;
    vdi1(23, 1);
    vdi1(104, 0);
    if (accessory) {
        aes_in[0] = id;
        aes_from[0] = "  Clock";
        number = aes(35);
    } else {
        graf_mouse(0);
        open_clock();
    }
    for (;;) {
        short what;
        struct rect r;

        aes_in[0] = window > 0 ? MU_MESAG | MU_TIMER : MU_MESAG;
        aes_in[14] = 500;
        aes_in[15] = 0;
        aes_from[0] = m;
        what = aes(25);
        r = (struct rect){ m[4], m[5], m[6], m[7] };
        if (what & MU_MESAG) {
            if (m[0] == 40 && (m[4] == number || m[3] == number))
                open_clock();
            else if (m[0] == 41 && window > 0)
                window = 0;                 /* the AES has closed it */
            else if (window <= 0 || m[3] != window)
                ;
            else if (m[0] == 20)
                draw(&r);
            else if (m[0] == 21)
                wind_set(10, 0, 0, 0, 0);
            else if (m[0] == 28 || m[0] == 27)
                wind_set(5, r.x, r.y, r.w, r.h);
            else if (m[0] == 22) {
                close_clock();
                if (!accessory)
                    break;
            }
            if (m[0] == 27 && window > 0 && m[3] == window) {
                struct rect in = wind_get(4);

                draw(&in);
            }
        }
        if (window > 0)                     /* also while it is being dragged */
            tick(0);
    }
    vdi(101, 0, 0);
    aes(19);
    return 0;
}
