/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * The program NobuOS starts until there are disks to start one from.  An
 * ordinary TOS program: it only makes system calls and runs in user mode.
 */
#include "../test/trap.h"
#include "page.h"
#include "vdi.h"

static void number(unsigned short n)
{
    char s[8], *p = s + 7;

    *p = 0;
    do
        *--p = '0' + n % 10;
    while (n /= 10);
    Cconws(p);
}

static void address(const void *a)
{
    unsigned long v = (unsigned long)a;
    char s[8];

    for (short i = 5; i >= 0; i--, v >>= 4)
        s[i] = "0123456789ABCDEF"[v & 15];
    s[6] = 0;
    Cconws(s);
}

static void free_memory(void)
{
    number(Malloc(-1L) >> 10);
    Cconws(" KB free\r\n");
}

/* ------------------------------------------------------------- a picture --- */

enum { REPLACE = 1, TRANSPARENT, XOR };
enum { HOLLOW, SOLID, PATTERN, HATCH };
enum { WHITE, BLACK, RED, GREEN, BLUE, CYAN, YELLOW, MAGENTA };

static void fill_as(short interior, short style, short color)
{
    vdi1(23, interior);
    vdi1(24, style);
    vdi1(25, color);
}

static void bar(short x1, short y1, short x2, short y2)
{
    corners(x1, y1, x2, y2);
    contrl[5] = 1;
    vdi(11, 2, 0);
}

static void clip(short on, short x1, short y1, short x2, short y2)
{
    corners(x1, y1, x2, y2);
    intin[0] = on;
    vdi(129, 2, 1);
}

static void print(short x, short y, const char *s)
{
    short n = 0;

    while (*s)
        intin[n++] = *s++;
    ptsin[0] = x;
    ptsin[1] = y;
    vdi(8, 1, n);
}

static void align(short h, short v)
{
    intin[0] = h;
    intin[1] = v;
    vdi(39, 0, 2);
}

/* A window with a title; `t` is the height of a line of text. */
static void window(short x1, short y1, short x2, short y2, short t, const char *title)
{
    vdi1(32, REPLACE);
    fill_as(SOLID, 1, BLACK);
    bar(x1 + 4, y1 + 4, x2 + 4, y2 + 4);
    fill_as(HOLLOW, 1, BLACK);
    bar(x1, y1, x2, y2);
    fill_as(PATTERN, 2, BLACK);
    bar(x1, y1, x2, y1 + t + 3);
    align(1, 5);
    vdi1(22, BLACK);
    print((x1 + x2) >> 1, y1 + 2, title);
    align(0, 5);
}

static void line(short x1, short y1, short x2, short y2)
{
    corners(x1, y1, x2, y2);
    vdi(6, 2, 0);
}

enum { TRAIL = 4 };

/* A triangle whose corners bounce, partly outside the window */
struct corner { short x, y, vx, vy; };

static void move(struct corner *c, short x1, short y1, short x2, short y2)
{
    c->x += c->vx;
    c->y += c->vy;
    if (c->x < x1 || c->x > x2)
        c->vx = -c->vx;
    if (c->y < y1 || c->y > y2)
        c->vy = -c->vy;
}

static void triangle(const short *p)
{
    for (short i = 0; i < 8; i++)
        ptsin[i] = p[i];
    vdi(6, 4, 0);
}

/* Boxes with patterns, lines and text behind the edge of a window, a pointer. */
static void draw(void)
{
    static const char line_of_text[] = "   Every letter that leaves the window is cut at its edge.  "
                               "The Blitter draws only what can be seen.";
    short handle = open_vdi(1), w, h, t, colors, x1, y1, x2, y2, bx, by, vx, vy, at = 0;
    short size, step, mx, my, newest = 0;
    static short trail[TRAIL][8];
    struct corner corner[3];

    if (!handle)
        return;
    w = intout[0];
    h = intout[1];
    colors = intout[13];
    vdi1(12, 0);
    t = ptsout[3];

    fill_as(PATTERN, 4, GREEN);                             /* the desktop */
    vdi1(104, 0);
    bar(0, 0, w, h);
    vdi1(104, 1);
    fill_as(HOLLOW, 1, BLACK);
    bar(-1, -1, w + 1, t + 2);
    align(0, 5);
    print(8, 1, w > 400 ? "Hold the left button to draw.  Any key goes back." : "Left button draws, any key ends");

    /* every pattern */
    x1 = w >> 5;
    y1 = t * 2 + 4;
    size = (w >> 1) - x1 - (x1 >> 1);
    x2 = x1 + size;
    y2 = h - t * 3;
    window(x1, y1, x2, y2, t, "Patterns");
    vx = (size - 8) >> 2;
    vy = (unsigned short)(y2 - y1 - t - 10) / 9;
    for (unsigned short i = 0; i < 36; i++) {
        short px = x1 + 6 + (i & 3) * vx, py = y1 + t + 8 + (i >> 2) * vy;

        fill_as(i < 24 ? PATTERN : HATCH, i < 24 ? i + 1 : i - 23, colors > 4 ? 1 + i % 7 : 1 + i % 3);
        bar(px, py, px + vx - 5, py + vy - 3);
    }

    /* and one to move things in */
    x1 = (w >> 1) + (x1 >> 1);
    x2 = x1 + size;
    y1 += t * 2;
    window(x1, y1, x2, y2, t, "Lines");
    x1++;
    x2--;
    y1 += t + 4;
    y2 -= t + 6;
    step = h > 300 ? 2 : 1;
    bx = (x2 - x1) >> 3;
    by = (y2 - y1) >> 3;
    for (short i = 0; i < 3; i++) {
        corner[i].x = x1 + (i + 1) * bx * 2;
        corner[i].y = y1 + (3 - i) * by;
        corner[i].vx = step * (i + 1);
        corner[i].vy = step * (3 - i);
    }
    for (short i = 0; i < TRAIL; i++)
        for (short j = 0; j < 8; j++)
            trail[i][j] = -1;                               /* off the screen */

    vdi1(17, BLACK);
    vdi1(122, 0);                                           /* show the pointer */
    vdi(124, 0, 0);
    mx = ptsout[0];
    my = ptsout[1];
    for (;;) {
        short x, y, near, *p = trail[newest];

        Vsync();
        vdi(124, 0, 0);
        x = ptsout[0];
        y = ptsout[1];
        near = x > x1 - 80 && y > y1 - 80;                  /* it could get there meanwhile */
        if (near)
            vdi(123, 0, 0);

        clip(1, x1, y1, x2, y2);
        vdi1(32, XOR);
        triangle(p);                                        /* drawn again, the oldest goes */
        for (short i = 0; i < 3; i++) {
            short out = i == 2 ? 1 : 0;                     /* one corner leaves the window */

            move(&corner[i], x1 - (out ? bx : 0), y1 - (out ? by : 0), x2 + (out ? bx : 0), y2 + (out ? by : 0));
            p[2 * i] = corner[i].x;
            p[2 * i + 1] = corner[i].y;
        }
        p[6] = p[0];
        p[7] = p[1];
        triangle(p);
        newest = (newest + 1) & (TRAIL - 1);

        /* a line of text goes by, a pixel at a time */
        vdi1(32, REPLACE);
        clip(1, x1, y2 + 3, x2, y2 + 3 + t);
        print(x1 - (at & 7), y2 + 3, line_of_text + (at >> 3));
        if (++at >= (short)(sizeof line_of_text - 1) * 8)
            at = 0;
        clip(0, 0, 0, 0, 0);
        if (near)
            vdi1(122, 1);

        vdi(124, 0, 0);
        if (intout[0] & 1 && (x != mx || y != my)) {        /* paint */
            vdi(123, 0, 0);
            vdi1(17, RED);
            line(mx, my, x, y);
            line(mx + 1, my, x + 1, y);
            vdi1(17, BLACK);
            vdi1(122, 1);
        }
        mx = x;
        my = y;
        if (Cconis())
            break;
    }
    Crawcin();
    contrl[6] = handle;
    vdi(2, 0, 0);
}

/* Show where the program is, then act on keys until told to quit. */
long main(const struct page *page)
{
again:
    Cconws("\033E\033pNobuOS\033q  A program is running.\r\n\nLoaded at ");
    address(page->text);
    Cconws(", ");
    number(page->text_size + page->data_size);
    Cconws(" bytes\r\n");
    free_memory();
    Cconws("\nM  take 64 KB and never free it\r\n"
           "D  draw with the VDI\r\n"
           "Q  quit\r\n"
           "Any other key is shown.\r\n\n\033e");
    for (;;) {
        char key = Cnecin();

        if (key == 'q' || key == 'Q')
            return 0;
        if (key == 'd' || key == 'D') {
            draw();
            goto again;
        }
        if (key == 'm' || key == 'M') {
            char *block = (char *)Malloc(65536L);

            if (block) {
                Cconws("\r\n64 KB at ");
                address(block);
                Cconws(", ");
            } else {
                Cconws("\r\nNo 64 KB left, ");
            }
            free_memory();
        } else {
            Cconout(key);
            if (key == '\r')
                Cconout('\n');
        }
    }
}
