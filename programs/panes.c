/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * Shows the windows of the AES: text that scrolls, and drawings that change with the size.
 *
 *   make build/panes.prg build/panes.rsc    a program for any TOS, and its file
 */
#include "../test/trap.h"
#include "page.h"
#include "vdi.h"
#include "aes.h"
#include "objects.h"

/* As tools/mkrsc.py numbers them when it makes panes.rsc */
enum { DESK = 4, ABOUT = 6, TEXT = 9, DRAWING, CLOSE, QUIT = 13 };

struct rect { short x, y, w, h; };
enum { MOST = 7, LINES = 44, WIDEST = 58 };

/* Name, close, full, move, info, size, arrows and sliders */
enum { TEXT_KIND = 0xFFF, DRAWING_KIND = 0x2F };

static struct pane { short handle, text, number, line, column; struct rect old; char name[16]; } panes[MOST];
static short width, height, letter, high, opened;   /* a letter has 1 << high lines */
static struct rect room;                    /* the desktop */
static struct object *menu;

static const char *const story[LINES] = {
    "NobuOS",
    "",
    "A from-scratch operating system for the",
    "Atari STE. It is meant to be the fastest that",
    "this hardware can run, and it still runs programs",
    "written for GEM.",
    "",
    "Windows",
    "",
    "Drag this window by its title. What is in it comes",
    "along: the Blitter copies the whole window, so there",
    "is no outline, and nothing in it is drawn again.",
    "",
    "What comes into view behind it is drawn at once. Only",
    "that part, and by the program it belongs to.",
    "",
    "Drag the lower right corner to change the size. This",
    "text stays where it is, and the program only draws",
    "what is new.",
    "",
    "The sliders work the same way: the text follows while",
    "you drag. The arrows go one line at a time, and the way",
    "beside a slider a whole page.",
    "",
    "A window behind the others comes to the top with a",
    "click. If you take it by its title, it comes up and",
    "moves right away.",
    "",
    "The button at the left of the title closes a window.",
    "The one at the right makes it as large as the screen,",
    "and as it was before the next time.",
    "",
    "How it works",
    "",
    "The program gets a message for every step, but never",
    "before it has worked off the last one. A slow program",
    "makes larger steps instead of falling behind.",
    "",
    "What a program still has to draw belongs to the window.",
    "It moves with the window, and is put together while",
    "the program is busy.",
    "",
    "",
    "The end.",
};

/* -------------------------------------------------------------- the calls --- */

static struct rect wind_get(short handle, short field)
{
    aes_in[0] = handle;
    aes_in[1] = field;
    aes(104);
    return (struct rect){ aes_out[1], aes_out[2], aes_out[3], aes_out[4] };
}

static void wind_set(short handle, short field, short a, short b, short c, short d)
{
    aes_in[0] = handle;
    aes_set(1, field, a, b, c, d);
    aes(105);
}

static void wind_update(short what)
{
    aes_in[0] = what;
    aes(107);
}

static short ask(const char *text)
{
    aes_in[0] = 1;
    aes_from[0] = (void *)text;
    return aes(52);
}

static short most(short a, short b)  { return a > b ? a : b; }
static short least(short a, short b) { return a < b ? a : b; }

static int common(const struct rect *a, struct rect *b)
{
    short x = most(a->x, b->x), y = most(a->y, b->y), x2 = least(a->x + a->w, b->x + b->w), y2 = least(a->y + a->h, b->y + b->h);

    *b = (struct rect){ x, y, x2 - x, y2 - y };
    return x2 > x && y2 > y;
}

/* --------------------------------------------------------------- drawing --- */

static short length(const char *s)
{
    short n = 0;

    while (s[n])
        n++;
    return n;
}

static void draw_text(const struct pane *p, const struct rect *in, const struct rect *r)
{
    short first = (r->y - in->y) >> high;
    short last = (r->y + r->h - 1 - in->y) >> high;

    for (short i = first; i <= last && p->line + i < LINES; i++) {
        const char *s = story[p->line + i];
        short n = length(s) - p->column;

        if (n <= 0)
            continue;
        for (short k = 0; k < n; k++)
            intin[k] = (unsigned char)s[p->column + k];
        ptsin[0] = in->x + 4;
        ptsin[1] = in->y + i * letter;
        vdi(8, 1, n);
    }
}

/* Lines from edge to edge */
static void draw_curve(const struct pane *p, const struct rect *in)
{
    short steps = 16;

    vdi1(17, width == 320 ? 2 + (unsigned short)p->number % 6 : 1);
    for (short i = 0; i <= steps; i++) {
        short a = (short)((unsigned short)(in->w - 1) * (unsigned short)i >> 4), b = (short)((unsigned short)(in->h - 1) * (unsigned short)i >> 4);

        corners(in->x + a, in->y, in->x + in->w - 1, in->y + b);
        vdi(6, 2, 0);
        corners(in->x + in->w - 1 - a, in->y + in->h - 1, in->x, in->y + in->h - 1 - b);
        vdi(6, 2, 0);
    }
}

/* The part of a window that is inside `part`, and that can be seen */
static void draw(const struct pane *p, const struct rect *part)
{
    struct rect in = wind_get(p->handle, 4), r;

    wind_update(1);
    graf_mouse(256);
    for (r = wind_get(p->handle, 11); r.w && r.h; r = wind_get(p->handle, 12)) {
        if (!common(part, &r))
            continue;
        corners(r.x, r.y, r.x + r.w - 1, r.y + r.h - 1);
        intin[0] = 1;
        vdi(129, 2, 1);
        vdi1(25, 0);                        /* white */
        corners(r.x, r.y, r.x + r.w - 1, r.y + r.h - 1);
        vdi(114, 2, 0);
        if (p->text)
            draw_text(p, &in, &r);
        else
            draw_curve(p, &in);
    }
    graf_mouse(257);
    wind_update(0);
}

static void draw_all(const struct pane *p)
{
    struct rect in = wind_get(p->handle, 4);

    draw(p, &in);
}

/* ------------------------------------------------------------- scrolling --- */

/* a * b / c; the result has to fit a word.  There is no 32-bit arithmetic without libgcc. */
static short part_of(unsigned short a, unsigned short b, unsigned short c)
{
    unsigned long n;

    __asm__("mulu.w %2,%0\n\tmoveq #0,%%d0\n\tmove.w %3,%%d0\n\tlsr.w #1,%%d0\n\tadd.l %%d0,%0\n\tdivu.w %3,%0"
            : "=&d"(n) : "0"((unsigned long)a), "d"(b), "d"(c) : "d0", "cc");
    return n;
}

static short thousandth(short n, short all)
{
    return n >= all ? 1000 : part_of(n, 1000, all);
}

static void set_sliders(const struct pane *p)
{
    struct rect in = wind_get(p->handle, 4);
    short rows = (in.h >> high), columns = (in.w - 8) >> 3;

    if (!p->text)
        return;
    wind_set(p->handle, 16, thousandth(rows, LINES), 0, 0, 0);
    wind_set(p->handle, 15, thousandth(columns, WIDEST), 0, 0, 0);
    wind_set(p->handle, 9, rows >= LINES ? 0 : thousandth(p->line, LINES - rows), 0, 0, 0);
    wind_set(p->handle, 8, columns >= WIDEST ? 0 : thousandth(p->column, WIDEST - columns), 0, 0, 0);
}

/* Go to another line and column.  Up and down, what stays in view is copied. */
static void go_to(struct pane *p, short line, short column)
{
    struct rect in = wind_get(p->handle, 4), r;
    short rows = (in.h >> high), columns = (in.w - 8) >> 3, by;

    line = most(least(line, LINES - rows), 0);
    column = most(least(column, WIDEST - columns), 0);
    if (line == p->line && column == p->column)
        return;
    by = (line - p->line) * letter;
    if (column != p->column)
        by = in.h;
    p->line = line;
    p->column = column;
    set_sliders(p);
    r = wind_get(p->handle, 11);
    if (by < in.h && by > -in.h && r.x == in.x && r.y == in.y && r.w == in.w && r.h == in.h) {
        static struct raster screen;
        short far = by < 0 ? -by : by;

        wind_update(1);
        graf_mouse(256);
        corners(in.x, in.y, in.x + in.w - 1, in.y + in.h - 1);
        intin[0] = 1;
        vdi(129, 2, 1);
        set_raster(7, &screen);
        set_raster(9, &screen);
        corners(in.x, in.y + (by > 0 ? by : 0), in.x + in.w - 1, in.y + in.h - 1 + (by > 0 ? 0 : by));
        ptsin[4] = in.x;
        ptsin[5] = in.y + (by > 0 ? 0 : -by);
        ptsin[6] = in.x + in.w - 1;
        ptsin[7] = in.y + in.h - 1 - (by > 0 ? by : 0);
        intin[0] = 3;
        vdi(109, 4, 1);
        graf_mouse(257);
        wind_update(0);
        if (by > 0)
            in.y += in.h - far;
        in.h = far;
    }
    draw(p, &in);
}

static void arrow(struct pane *p, short code)
{
    struct rect in = wind_get(p->handle, 4);
    short rows = (in.h >> high) - 1, columns = ((in.w - 8) >> 3) - 1;

    switch (code) {
    case 0: go_to(p, p->line - rows, p->column); break;
    case 1: go_to(p, p->line + rows, p->column); break;
    case 2: go_to(p, p->line - 1, p->column); break;
    case 3: go_to(p, p->line + 1, p->column); break;
    case 4: go_to(p, p->line, p->column - columns); break;
    case 5: go_to(p, p->line, p->column + columns); break;
    case 6: go_to(p, p->line, p->column - 1); break;
    case 7: go_to(p, p->line, p->column + 1); break;
    }
}

/* --------------------------------------------------------------- windows --- */

static struct pane *pane_of(short handle)
{
    for (short i = 0; i < MOST; i++)
        if (panes[i].handle == handle && handle > 0)
            return &panes[i];
    return 0;
}

static void open_pane(short text)
{
    struct pane *p = 0;
    struct rect r;
    const char *s = text ? "Text " : "Drawing ";
    short n = 0;

    for (short i = 0; i < MOST && !p; i++)
        if (!panes[i].handle)
            p = &panes[i];
    if (!p) {
        ask("[1][There is no room for|another window.][ OK ]");
        return;
    }
    aes_in[0] = text ? TEXT_KIND : DRAWING_KIND;
    aes_set(1, room.x, room.y, room.w, room.h, 0);
    p->handle = aes(100);
    if (p->handle <= 0) {
        p->handle = 0;
        return;
    }
    p->text = text;
    p->number = ++opened;
    p->line = p->column = 0;
    while (s[n]) {
        p->name[n] = s[n];
        n++;
    }
    if (opened > 9)
        p->name[n++] = '0' + (unsigned short)opened / 10 % 10;
    p->name[n++] = '0' + (unsigned short)opened % 10;
    p->name[n] = 0;
    wind_set(p->handle, 2, (long)p->name >> 16, (long)p->name, 0, 0);
    if (text)
        wind_set(p->handle, 3, (long)"44 lines, read only" >> 16, (long)"44 lines, read only", 0, 0);
    r.w = text ? width * 5 >> 3 : (width == 640 ? 230 : 122);
    r.h = text ? height * 9 >> 4 : height * 7 >> 4;
    n = (unsigned short)(opened - 1) % 6;
    r.x = (text ? 8 : (width >> 1) - 24) + n * 16;
    r.y = room.y + letter + n * (letter + 5);
    if (r.x + r.w > width)
        r.x = width - r.w;
    if (r.y + r.h > height)
        r.y = height - r.h;
    p->old = r;
    aes_in[0] = p->handle;
    aes_set(1, r.x, r.y, r.w, r.h, 0);
    aes(101);
    set_sliders(p);
}

static void close_pane(struct pane *p)
{
    aes_in[0] = p->handle;
    aes(102);
    aes(103);
    p->handle = 0;
}

/* A new place; the size decides whether a drawing has to be made again */
static void put(struct pane *p, struct rect r)
{
    struct rect was = wind_get(p->handle, 5);

    wind_set(p->handle, 5, r.x, r.y, r.w, r.h);
    if (r.w == was.w && r.h == was.h)
        return;
    set_sliders(p);
    if (!p->text)
        draw_all(p);
    else
        go_to(p, p->line, p->column);       /* there may be room below the last line now */
}

static void message(const short *m)
{
    struct pane *p = pane_of(m[3]);
    struct rect r = { m[4], m[5], m[6], m[7] };

    if (!p)
        return;
    switch (m[0]) {
    case 20: draw(p, &r); break;
    case 21: wind_set(p->handle, 10, 0, 0, 0, 0); break;
    case 22: close_pane(p); break;
    case 23: {
        struct rect full = wind_get(p->handle, 7), now = wind_get(p->handle, 5);

        if (now.x == full.x && now.y == full.y && now.w == full.w && now.h == full.h) {
            put(p, p->old);
        } else {
            p->old = now;
            put(p, full);
        }
        break;
    }
    case 24: arrow(p, m[4]); break;
    case 25: go_to(p, p->line, part_of(m[4], most(WIDEST - ((wind_get(p->handle, 4).w - 8) >> 3), 0), 1000)); break;
    case 26: go_to(p, part_of(m[4], most(LINES - (wind_get(p->handle, 4).h >> high), 0), 1000), p->column); break;
    case 27:
    case 28: put(p, r); break;
    }
}

/* -> 1 to end */
static short chosen(short item)
{
    switch (item) {
    case ABOUT: ask("[4][Windows that move with|everything in them][ OK ]"); break;
    case TEXT: open_pane(1); break;
    case DRAWING: open_pane(0); break;
    case CLOSE: {
        struct pane *p;

        aes_in[0] = 0;
        aes_in[1] = 10;
        aes(104);
        if ((p = pane_of(aes_out[1])))
            close_pane(p);
        break;
    }
    case QUIT: return 1;
    }
    return 0;
}

/* Three windows, and more from the menu, until Quit. */
long main(struct page *page)
{
    short m[8], end = 0;

    (void)page;
    if (aes(10) < 0) {
        Cconws("\r\nThis program needs the AES.\r\n\nPress a key.");
        Cnecin();
        return 1;
    }
    aes(77);
    contrl[6] = aes_out[0];
    open_vdi(100);
    width = intout[0] + 1;
    height = intout[1] + 1;
    high = height == 400 ? 4 : 3;
    letter = 1 << high;
    intin[0] = 0;
    intin[1] = 5;                           /* text begins at its upper left corner */
    vdi(39, 0, 2);
    vdi1(23, 1);
    graf_mouse(0);
    aes_from[0] = "PANES.RSC";
    if (aes(110) != 1) {
        ask("[3][PANES.RSC is missing.][ OK ]");
        return 1;
    }
    aes_in[0] = aes_in[1] = 0;
    aes(112);
    menu = aes_to[0];
    aes_in[0] = 1;
    aes_from[0] = menu;
    aes(30);
    room = wind_get(0, 4);
    open_pane(0);
    open_pane(0);
    open_pane(1);
    while (!end) {
        aes_from[0] = m;
        aes(23);
        if (m[0] != 10) {
            message(m);
            continue;
        }
        end = chosen(m[4]);
        aes_in[0] = m[3];
        aes_in[1] = 1;
        aes_from[0] = menu;
        aes(33);
    }
    for (short i = 0; i < MOST; i++)
        if (panes[i].handle)
            close_pane(&panes[i]);
    aes_in[0] = 0;
    aes_from[0] = menu;
    aes(30);
    aes(111);
    vdi(101, 0, 0);
    aes(19);
    return 0;
}
