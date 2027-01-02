/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - windows, from user mode.  Random windows are opened, moved, resized, put
 * on top and closed.  The program here draws only what it is told to draw.  Afterwards the
 * screen has to be what a simple model says, and what it is after everything is drawn anew.
 */
#include "../src/boot.h"
#include "trap.h"
#include "../programs/aes.h"
#include "../programs/vdi.h"
#include "../programs/objects.h"
#include "draw.h"
#include "script.h"
#include "child.h"

struct rect { short x, y, w, h; };
enum { MOST = 16 };

/* What this program knows of its windows */
struct pane { short handle, open; u16 kind; struct rect now; char name[12]; };
#ifdef PROGRAM      /* the ROM's tests have this room at a fixed place */
static u8 test_windows[3072] __attribute__((aligned(4)));
#undef TEST_WINDOWS
#define TEST_WINDOWS test_windows
#endif
static struct pane *const panes = (struct pane *)TEST_WINDOWS;
static struct pane **const order = (struct pane **)(TEST_WINDOWS + 0x300);   /* from the top */
static struct act *const steps = (struct act *)(TEST_WINDOWS + 0x380);
static u16 n_order, n_steps;

static u16 rez_now;
static short line, wide, tall, station;
static u32 *before;
static short last[8], n_heard;              /* the last message, and how many there were */
static u32 redrawn;                         /* pixels that this program was told to draw */

static void step(u16 after, char what, u16 value, short x, short y)
{
    struct act *a = &steps[n_steps++];

    a->after = after;
    a->what = what;
    a->value = value;
    a->x = x;
    a->y = y;
    a[1].what = 0;
}
static void begin(void) { play(n_steps ? steps : 0); }
static void over(void)
{
    finish_script();
    n_steps = 0;
}
static void press(u16 after, short x, short y)
{
    step(after, 'm', 0, x, y);
    step(1, 'b', 2, 0, 0);
}
static void click(u16 after, short x, short y)
{
    press(after, x, y);
    step(1, 'b', 0, 0, 0);
}

/* -------------------------------------------------------------- the calls --- */

static short get(short handle, short field, struct rect *r)
{
    short ok;

    aes_in[0] = handle;
    aes_in[1] = field;
    ok = aes(104);
    *r = (struct rect){ aes_out[1], aes_out[2], aes_out[3], aes_out[4] };
    return ok;
}

static short set(short handle, short field, short a, short b, short c, short d)
{
    aes_in[0] = handle;
    aes_set(1, field, a, b, c, d);
    return aes(105);
}

static short with_rect(short call, short first, const struct rect *r)
{
    aes_in[0] = first;
    aes_set(1, r->x, r->y, r->w, r->h, 0);
    return aes(call);
}

static struct rect calc(short what, u16 kind, const struct rect *r)
{
    aes_in[0] = what;
    aes_in[1] = kind;
    aes_set(2, r->x, r->y, r->w, r->h, 0);
    aes(108);
    return (struct rect){ aes_out[1], aes_out[2], aes_out[3], aes_out[4] };
}

static void update(short what)
{
    aes_in[0] = what;
    aes(107);
}

static int equal(const struct rect *a, const struct rect *b)
{
    return a->x == b->x && a->y == b->y && a->w == b->w && a->h == b->h;
}

/* ------------------------------------------------------------ the program --- */

/* What is in a window: a pen of its own, and a grid whose size depends on the window */
static u16 pen_of(const struct pane *p) { return rez_now ? 0 : 2 + (u16)p->handle % 6; }
static u16 grid_x(const struct pane *p) { return 13 + p->handle; }
static u16 grid_y(const struct pane *p) { return 31 - p->handle; }

static void bar(short x, short y, short x2, short y2)
{
    corners(x, y, x2, y2);
    vdi(114, 2, 0);
}

static void paint(const struct pane *p, const struct rect *part)
{
    struct rect in, r;
    u16 dx = grid_x(p), dy = grid_y(p);

    update(1);
    graf_mouse(256);
    contrl[6] = station;
    get(p->handle, 4, &in);
    for (get(p->handle, 11, &r); r.w && r.h; get(p->handle, 12, &r)) {
        short x = r.x > part->x ? r.x : part->x, y = r.y > part->y ? r.y : part->y;
        short x2 = r.x + r.w < part->x + part->w ? r.x + r.w - 1 : part->x + part->w - 1;
        short y2 = r.y + r.h < part->y + part->h ? r.y + r.h - 1 : part->y + part->h - 1;

        if (x > x2 || y > y2)
            continue;
        corners(x, y, x2, y2);
        intin[0] = 1;
        vdi(129, 2, 1);
        vdi1(25, pen_of(p));
        bar(x, y, x2, y2);
        vdi1(25, 1);
        for (short a = in.x; a <= x2; a += dx)
            if (a >= x)
                bar(a, y, a, y2);
        for (short a = in.y; a <= y2; a += dy)
            if (a >= y)
                bar(x, a, x2, a);
    }
    graf_mouse(257);
    update(0);
}

static struct pane *pane_of(short handle)
{
    for (u16 i = 0; i < MOST; i++)
        if (panes[i].handle == handle)
            return &panes[i];
    return 0;
}

static void to_place(struct pane *p, u16 to)
{
    u16 from = 0;

    while (order[from] != p)
        from++;
    for (; from > to; from--)
        order[from] = order[from - 1];
    for (; from < to; from++)
        order[from] = order[from + 1];
    order[to] = p;
}

static void put(struct pane *p, const struct rect *r)
{
    set(p->handle, 5, r->x, r->y, r->w, r->h);
    p->now = *r;
}

/* Do what a message asks for, as programs do. */
static void obey(void)
{
    struct pane *p = pane_of(last[3]);
    struct rect r = { last[4], last[5], last[6], last[7] };

    if (!p || !p->open)
        return;
    if (last[0] == 20) {
        redrawn += (u32)(u16)r.w * (u16)r.h;
        paint(p, &r);
    } else if (last[0] == 21) {
        set(p->handle, 10, 0, 0, 0, 0);
        to_place(p, 0);
    } else if (last[0] == 27 || last[0] == 28) {
        put(p, &r);
    } else if (last[0] == 25 || last[0] == 26) {
        set(p->handle, last[0] - 17, last[4], 0, 0, 0);
    }
}

/* Read messages until there are none for some milliseconds.  -> the last one that was not
   about drawing, or 0; it stays in `last` */
static short pump(short ms)
{
    short kept[8] = { 0 };

    n_heard = 0;
    for (;;) {
        aes_in[0] = MU_MESAG | MU_TIMER;
        aes_in[14] = ms;
        aes_in[15] = 0;
        aes_from[0] = last;
        if (!(aes(25) & MU_MESAG))
            break;
        obey();
        if (last[0] == 20)
            continue;
        n_heard++;
        for (u16 i = 0; i < 8; i++)
            kept[i] = last[i];
    }
    for (u16 i = 0; i < 8; i++)
        last[i] = kept[i];
    return last[0];
}

static struct pane *open_one(u16 kind, const struct rect *r)
{
    struct pane *p = pane_of(0);
    struct rect full = { 0, line + 3, wide, tall - line - 3 };

    p->kind = kind;
    p->handle = with_rect(100, kind, &full);
    if (p->handle <= 0) {
        p->handle = 0;
        return 0;
    }
    for (u16 i = 0; i < 6; i++)
        p->name[i] = "Window"[i];
    p->name[6] = ' ';
    p->name[7] = '@' + p->handle;
    p->name[8] = 0;
    set(p->handle, 2, (long)p->name >> 16, (long)p->name, 0, 0);
    set(p->handle, 3, (long)p->name >> 16, (long)p->name, 0, 0);
    set(p->handle, 15, 300, 0, 0, 0);
    set(p->handle, 16, 200 + 60 * p->handle, 0, 0, 0);
    p->now = *r;
    p->open = with_rect(101, p->handle, r) == 1;
    order[n_order++] = p;
    to_place(p, 0);
    return p;
}

static void close_one(struct pane *p)
{
    aes_in[0] = p->handle;
    aes(102);
    aes(103);
    to_place(p, n_order - 1);
    n_order--;
    p->handle = p->open = 0;
}

static void close_all(void)
{
    while (n_order)
        close_one(order[0]);
}

/* ------------------------------------------------------------- the screen --- */

static u16 dot(short x, short y)
{
    static const u8 bits[] = { 4, 2, 1 };
    u16 n = bits[rez_now], color = 0;
    const u16 *p = (const u16 *)Logbase() + ((((u16)y << 2) + y) << (rez_now == 2 ? 3 : 4)) + ((x >> 4) << (2 - rez_now));

    for (u16 i = 0; i < n; i++)
        color |= (p[i] >> (15 - (x & 15)) & 1) << i;
    return color;
}

/* Colors of the hardware for pen 1, 8 and the pens of pen_of */
static u16 hard(u16 pen)
{
    static const u8 low[] = { 0, 15, 1, 2, 4, 6, 3, 5, 7 };

    return !pen ? 0 : rez_now == 0 ? low[pen] : rez_now == 1 ? 3 : 1;
}

/* Does the screen show what the model says?  Every pixel in a grid, and a different one
   each time */
static int as_model(void)
{
    int ok = 1;

    graf_mouse(256);
    for (short y = line + 3 + below(5); y < tall; y += 5)
        for (short x = below(7); x < wide; x += 7) {
            struct pane *p = 0;
            struct rect in;
            short a, b;
            u16 is = dot(x, y);

            for (u16 i = 0; i < n_order && !p; i++) {
                struct rect *r = &order[i]->now;

                if (x >= r->x && y >= r->y && x < r->x + r->w && y < r->y + r->h)
                    p = order[i];
            }
            if (!p) {
                if (rez_now != 2)
                    ok &= is == (rez_now ? 2 : hard(8));    /* light gray */
                continue;
            }
            in = calc(1, p->kind, &p->now);
            a = x - in.x;
            b = y - in.y;
            if (a >= 0 && b >= 0 && a < in.w && b < in.h) {
                u16 dx = grid_x(p), dy = grid_y(p), over_x = (u16)a % dx, over_y = (u16)b % dy;

                ok &= is == hard(!over_x || !over_y ? 1 : pen_of(p));
            } else if (x == p->now.x || y == p->now.y || x == p->now.x + p->now.w - 1 || y == p->now.y + p->now.h - 1) {
                ok &= is == hard(1);
            } else if (p->kind & 0xF && y == p->now.y + 1) {        /* the title */
                ok &= is == (p == order[0] ? rez_now ? 1 : 4 : 0);
            }
        }
    graf_mouse(257);
    return ok;
}

/* Is it still the same after everything has been destroyed and drawn again? */
static int as_new(void)
{
    u32 *now = (u32 *)Logbase();
    struct rect all = { 0, 0, wide, tall };
    int ok = 1;

    graf_mouse(256);
    for (u16 i = 0; i < 8000; i++)
        before[i] = now[i];
    for (u16 i = (u16)(line + 3) * (u16)(rez_now == 2 ? 20 : 40); i < 8000; i++)
        now[i] = 0x5A0FF0A5;
    graf_mouse(257);
    aes_in[0] = 3;                          /* a dialog is over that nobody has announced */
    aes_set(1, 0, 0, 0, 0, all.x);
    aes_in[6] = all.y;
    aes_in[7] = all.w;
    aes_in[8] = all.h;
    aes(51);
    pump(0);
    graf_mouse(256);
    for (u16 i = 0; i < 8000; i++)
        ok &= before[i] == now[i];
    graf_mouse(257);
    return ok;
}

static struct rect random_rect(void)
{
    struct rect r;

    r.w = 70 + below(wide / 2U);
    r.h = 4 * line + 14 + below(tall / 2U);
    r.x = below(wide - 30) - (below(4) ? 0 : 20);
    r.y = line + 3 + below(tall - line - 30);
    return r;
}

/* ------------------------------------------------------------------ tests --- */

static int measures(void)
{
    struct rect r = { 20, 30, 200, 120 }, out, in, is;
    short up = rez_now ? 17 : 13, low = rez_now == 2 ? 17 : 13;
    int ok = 1;

    /* as docs/CALLS.md says */
    in = calc(1, 0, &r);
    is = (struct rect){ 21, 31, 198, 118 };
    ok &= equal(&in, &is);
    in = calc(1, 0xFFF, &r);
    is = (struct rect){ 21, 30 + 2 * line + 7, 199 - up, 120 - 2 * line - 7 - low };
    ok &= equal(&in, &is);
    in = calc(1, 0x2B, &r);
    is = (struct rect){ 21, 30 + line + 4, 199 - up, 119 - line - 4 };
    ok &= equal(&in, &is);
    in = calc(1, 0x821, &r);
    is = (struct rect){ 21, 30 + line + 4, 198, 120 - line - 4 - low };
    ok &= equal(&in, &is);
    for (u16 i = 0; i < 200; i++) {
        u16 kind = rnd() & 0xFFF;

        r = random_rect();
        out = calc(0, kind, &r);
        in = calc(1, kind, &out);
        ok &= equal(&in, &r);
    }
    get(0, 4, &r);
    is = (struct rect){ 0, line + 3, wide, tall - line - 3 };
    ok &= equal(&r, &is);
    get(0, 5, &r);
    is = (struct rect){ 0, 0, wide, tall };
    ok &= equal(&r, &is);
    ok &= get(0, 17, &r) == 1 && r.w == 0 && r.h == 12000 && r.x | r.y;
    return ok;
}

static int handles(void)
{
    struct rect r = { 40, 50, 100, 80 }, s, full = { 1, 2, 3, 4 };
    short made[17], n = 0;
    int ok = 1;

    ok &= get(5, 4, &s) == 0 && set(5, 10, 0, 0, 0, 0) == 0 && with_rect(101, 5, &r) == 0;
    while (n < 17 && (made[n] = with_rect(100, 0xFF, &full)) > 0)
        n++;
    ok &= n == 16 && made[16] == -1;
    ok &= get(made[3], 7, &s) == 1 && equal(&s, &full);
    ok &= get(made[3], 11, &s) == 1 && s.w == 0 && s.h == 0;                /* not open */
    ok &= get(0, 10, &s) == 1 && s.x == 0;
    ok &= with_rect(101, made[3], &r) == 1 && with_rect(101, made[3], &r) == 0;
    ok &= get(made[3], 5, &s) == 1 && equal(&s, &r) && get(0, 10, &s) && s.x == made[3];
    ok &= with_rect(101, made[4], &r) == 1 && get(0, 10, &s) && s.x == made[4] && s.w == made[3];
    ok &= get(0, 25, &s) == 1 && s.x == made[3];
    aes_in[0] = 45;
    aes_in[1] = 55;
    ok &= aes(106) == made[4];
    aes_in[0] = 39;
    ok &= aes(106) == 0;
    ok &= get(made[4], 20, &s) && s.x == aes_global[2] && s.y == 1 && s.w == 0 && s.h == made[3];
    aes_in[0] = made[4];
    ok &= aes(103) == 1 && aes(103) == 0;                   /* closes it, too */
    ok &= get(0, 10, &s) && s.x == made[3];
    ok &= set(made[3], 5, 60, 70, 90, 77) == 1 && get(made[3], 6, &s) && equal(&s, &r);
    ok &= with_rect(100, 1, &full) == made[4];
    aes(109);                               /* all gone */
    return ok && get(0, 10, &s) && s.x == 0 && with_rect(100, 1, &full) == 1 && aes(109) == 1;
}

/* Any window may move, change, come up or go down, while others lie over it. */
static int random_windows(u16 rounds)
{
    int ok = 1;

    for (u16 i = 0; i < rounds && ok; i++) {
        struct pane *p = n_order ? order[below(n_order)] : 0;
        struct rect r;
        u16 what = below(12);

        if (!n_order || (what < 2 && n_order < 9)) {
            r = random_rect();
            open_one(rnd() & 0xFFF, &r);
        } else if (what == 2) {
            close_one(p);
        } else if (what < 7) {              /* a short way, or a long one */
            r = p->now;
            if (what < 5) {
                r.x += (short)below(41) - 20;
                r.y += (short)below(31) - 15;
            } else {
                struct rect other = random_rect();

                r.x = other.x;
                r.y = other.y;
            }
            put(p, &r);
        } else if (what < 9) {
            r = random_rect();
            if (what == 7) {                /* the corner stays */
                r.x = p->now.x;
                r.y = p->now.y;
            }
            put(p, &r);
        } else if (what == 9) {
            set(p->handle, 10, 0, 0, 0, 0);
            to_place(p, 0);
        } else if (what == 10) {
            set(p->handle, 25, 0, 0, 0, 0);
            to_place(p, n_order - 1);
        } else {
            set(p->handle, 8 + (i & 1), below(1001), 0, 0, 0);
            set(p->handle, 15 + (i & 1), below(1100), 0, 0, 0);
            p->name[0] = 'A' + below(26);
            set(p->handle, 2, (long)p->name >> 16, (long)p->name, 0, 0);
            set(p->handle, 3, (long)p->name >> 16, (long)p->name, 0, 0);
        }
        if (below(2))
            continue;                       /* let more happen before it is drawn */
        pump(0);
        ok &= as_model();
        if (below(2))
            ok &= as_new();
    }
    pump(0);
    return ok && as_model() && as_new();
}

/* A program draws what is really uncovered, and all of it. */
static int uncovered(void)
{
    struct rect r = { 20, line + 23, 280, tall / 2 + 30 }, s;
    struct pane *low, *top;
    int ok = 1;

    close_all();
    low = open_one(0, &r);
    s = (struct rect){ 60, line + 43, 100, 60 };
    top = open_one(0xF, &s);
    pump(0);
    redrawn = 0;
    s.x += 5;
    s.y += 4;
    put(top, &s);                           /* two strips, not all that is around them */
    pump(0);
    ok &= redrawn == 100 * 4 + 5 * 56 && as_model();
    redrawn = 0;
    s.w += 10;
    s.h += 10;
    put(top, &s);                           /* of its inside only the new part */
    pump(0);
    ok &= redrawn == 10 * (70 - line - 5) + 98 * 10 && as_model();
    redrawn = 0;
    set(low->handle, 10, 0, 0, 0, 0);
    to_place(low, 0);
    pump(0);
    ok &= redrawn == 110 * 70 && as_model();
    set(top->handle, 10, 0, 0, 0, 0);
    to_place(top, 0);
    s = (struct rect){ 80, line + 60, 90, 60 };
    close_one(open_one(0xF, &s));           /* the title of the next one is lit again */
    pump(0);
    ok &= as_new();
    redrawn = 0;
    s = (struct rect){ 200, line + 60, 60, 30 };
    close_one(open_one(0, &s));             /* two pieces with much between them */
    s = (struct rect){ 200, line + 60 + 45, 60, 30 };
    close_one(open_one(0, &s));
    pump(0);
    ok &= redrawn == 2 * 60 * 30 && as_new();
    close_one(top);
    /* seven at once, far from each other: more than a window keeps apart */
    for (short i = 0; i < 7; i++) {
        s = (struct rect){ 24 + 38 * i, line + 26 + (i & 1 ? 60 : 0), 20, 30 };
        open_one(0, &s);
    }
    pump(0);
    while (order[0] != low)
        close_one(order[0]);
    pump(0);
    ok &= as_model() && as_new();
    /* a window behind another that is shorter than its bar: the arrows are left out */
    s = (struct rect){ 40, line + 30, 90, 40 };
    open_one(0xFC1, &s);
    pump(0);
    ok &= as_model() && as_new();
    set(order[0]->handle, 16, 1000, 0, 0, 0);
    ok &= as_new();
    set(order[0]->handle, 16, 500, 0, 0, 0);
    ok &= as_new();
    s = (struct rect){ 60, line + 35, 150, 110 };           /* and here they turn gray, and back */
    open_one(0xFC1, &s);
    pump(0);
    for (u16 i = 0; i < 4; i++) {
        set(order[0]->handle, 15 + (i & 1), i < 2 ? 1000 : 400, 0, 0, 0);
        ok &= as_new();
    }
    return ok;
}

/* The mouse at the frame of the window at the top */
static int by_mouse(void)
{
    struct rect r = { 30, line + 20, 180, 9 * line + 20 }, in, s, want;
    short right = 30 + 180 - (rez_now ? 9 : 7), low = line + 20 + 9 * line + 20 - (rez_now == 2 ? 9 : 7);
    struct pane *p, *q;
    int ok = 1;

    close_all();
    p = open_one(0xFFF, &r);
    set(p->handle, 15, 400, 0, 0, 0);
    set(p->handle, 16, 400, 0, 0, 0);
    pump(0);
    get(p->handle, 4, &in);

    click(4, r.x + 8, r.y + 6);             /* close, full size */
    begin();
    ok &= pump(300) == 22 && n_heard == 1 && last[3] == p->handle && last[1] == aes_global[2];
    over();
    click(4, r.x + r.w - 7, r.y + 6);
    begin();
    ok &= pump(300) == 23 && n_heard == 1;
    over();
    press(4, r.x + 8, r.y + 6);             /* pressed, but moved away */
    step(3, 'm', 2, r.x + 80, r.y + 60);
    step(3, 'b', 0, 0, 0);
    begin();
    ok &= pump(300) == 0;
    over();
    step(3, 'm', 0, r.x + 8, r.y + 6);      /* the other button */
    step(1, 'b', 1, 0, 0);
    step(1, 'b', 0, 0, 0);
    begin();
    ok &= pump(200) == 0;
    over();

    for (short i = 0; i < 8; i++) {         /* arrows, and the way beside the sliders */
        static const u8 codes[] = { 2, 0, 1, 3, 6, 4, 5, 7 };
        short upright = i < 4, along = upright ? in.h : in.w, k = i & 3;
        short place = k == 0 ? 5 : k == 1 ? rez_now ? 20 : 16 : k == 2 ? along - 25 : along - 5;

        set(p->handle, 8, k == 1 ? 1000 : 0, 0, 0, 0);
        set(p->handle, 9, k == 1 ? 1000 : 0, 0, 0, 0);
        click(4, upright ? right : in.x + place, upright ? in.y + place : low);
        begin();
        ok &= pump(300) == 24 && n_heard == 1 && last[4] == codes[i];
        over();
    }
    press(4, right, in.y + 5);              /* held: again and again */
    step(50, 'b', 0, 0, 0);
    begin();
    ok &= pump(500) == 24 && n_heard > 4 && n_heard < 24;
    over();

    set(p->handle, 9, 0, 0, 0, 0);          /* sliders: to the end, and to the middle */
    press(4, right, in.y + 20);
    step(4, 'm', 2, right, in.y + 26);
    step(4, 'm', 2, right, in.y + in.h + 30);
    step(4, 'b', 0, 0, 0);
    begin();
    ok &= pump(300) == 26 && last[4] == 1000 && n_heard >= 2 && get(p->handle, 9, &s) && s.x == 1000;
    over();
    set(p->handle, 8, 0, 0, 0, 0);
    press(4, in.x + 25, low);
    step(4, 'm', 2, in.x + 45, low);
    step(4, 'b', 0, 0, 0);
    begin();
    ok &= pump(300) == 25 && last[4] > 200 && last[4] < 400;
    over();
    press(4, in.x + 45, low);               /* back again */
    step(4, 'm', 2, 0, low);
    step(4, 'b', 0, 0, 0);
    begin();
    ok &= pump(300) == 25 && last[4] == 0;
    over();

    press(4, r.x + 60, r.y + 5);            /* move it, in steps */
    for (short i = 1; i <= 10; i++)
        step(3, 'm', 2, r.x + 60 + 5 * i, r.y + 5 + 2 * i);
    step(2, 'b', 0, 0, 0);
    begin();
    ok &= pump(300) == 28 && n_heard >= 8;
    over();
    want = (struct rect){ r.x + 50, r.y + 20, r.w, r.h };
    ok &= get(p->handle, 5, &s) && equal(&s, &want) && as_model();
    press(4, p->now.x + 60, p->now.y + 5);  /* a slow program is not flooded */
    for (short i = 1; i <= 8; i++)
        step(1, 'm', 2, p->now.x + 60 + 5 * i, p->now.y + 5);
    step(1, 'b', 0, 0, 0);
    step(1, 'm', 0, p->now.x + 130, p->now.y + 30);     /* where it was let go counts */
    begin();
    aes_from[0] = last;
    aes(23);
    ok &= last[0] == 28;
    aes_in[0] = 300;
    aes_in[1] = 0;
    aes(24);
    over();
    pump(20);
    ok &= n_heard >= 1 && n_heard <= 2 && p->now.x == want.x + 40;
    put(p, &want);
    pump(0);
    press(4, r.x + 110, r.y + 25);          /* not over the menu bar */
    step(3, 'm', 2, 0, 0);
    step(3, 'b', 0, 0, 0);
    begin();
    ok &= pump(300) == 28 && get(p->handle, 5, &s) && s.x == 0 && s.y == line + 3 && as_model();
    over();
    r = p->now;
    press(4, r.x + r.w - 5, r.y + r.h - 5); /* its size, and not too small */
    step(4, 'm', 2, r.x + r.w + 34, r.y + r.h + 15);
    step(4, 'b', 0, 0, 0);
    begin();
    ok &= pump(300) == 27 && get(p->handle, 5, &s) && s.w == r.w + 39 && s.h == r.h + 20 && s.x == r.x && s.y == r.y && as_model();
    over();
    r = p->now;
    press(4, r.x + r.w - 5, r.y + r.h - 5);
    step(4, 'm', 2, r.x, r.y);
    step(4, 'b', 0, 0, 0);
    begin();
    ok &= pump(300) == 27 && get(p->handle, 5, &s) && s.w == 7 * (line + 3) && s.h == 7 * (line + 3) && as_model() && as_new();
    over();

    /* two windows: a click brings one up, and nothing else */
    r = (struct rect){ 40, line + 40, 150, 100 };
    q = open_one(0x2F, &r);
    pump(0);
    ok &= order[0] == q;
    click(4, p->now.x + 8, p->now.y + 6);
    begin();
    ok &= pump(300) == 21 && n_heard == 1 && order[0] == p && as_model();
    over();
    press(4, q->now.x + q->now.w - 40, q->now.y + 5);       /* by the title: up, and away */
    step(4, 'm', 2, q->now.x + q->now.w - 10, q->now.y + 25);
    step(4, 'b', 0, 0, 0);
    begin();
    ok &= pump(300) == 28 && n_heard >= 2 && order[0] == q && q->now.x == 70 && q->now.y == line + 60 && as_model() && as_new();
    over();

    /* clicks inside, and on the desktop, are the program's; others in between are not */
    get(q->handle, 4, &in);
    click(4, in.x + 9, in.y + 9);
    begin();
    aes_set(0, 1, 1, 1, 0, 0);
    ok &= aes(21) == 1 && aes_out[1] == in.x + 9 && aes_out[2] == in.y + 9;
    over();
    set(p->handle, 5, 0, line + 3, p->now.w, p->now.h);
    p->now.x = 0;
    p->now.y = line + 3;
    pump(0);
    click(4, p->now.x + 50, p->now.y + 40);
    click(12, wide - 3, tall - 3);
    begin();
    aes_set(0, 1, 1, 1, 0, 0);
    ok &= aes(21) == 1 && aes_out[1] == wide - 3 && aes_out[2] == tall - 3;
    over();
    ok &= pump(50) == 21 && order[0] == p;
    set(q->handle, 24, 1, 0, 0, 0);         /* this one gets its clicks wherever it is */
    click(4, in.x + in.w - 9, in.y + in.h - 9);
    begin();
    aes_set(0, 1, 1, 1, 0, 0);
    ok &= aes(21) == 1 && aes_out[1] == in.x + in.w - 9;
    over();
    ok &= pump(50) == 0 && order[0] == p;
    /* with the mouse for itself, a program also gets the clicks on frames */
    update(3);
    click(4, p->now.x + 8, p->now.y + 6);
    begin();
    aes_set(0, 1, 1, 1, 0, 0);
    ok &= aes(21) == 1 && aes_out[1] == p->now.x + 8;
    over();
    update(2);
    return ok && pump(50) == 0;
}

static u32 sum(void)
{
    const u32 *p = (const u32 *)Logbase();
    u32 a = 0;

    graf_mouse(256);
    for (u16 i = 0; i < 8000; i++)
        a = (a << 1 | a >> 31) + p[i];
    graf_mouse(257);
    return a;
}

static int outlines(void)
{
    u32 was;
    int ok = 1;

    close_all();
    was = sum();
    press(1, 60, 60);
    step(3, 'm', 2, 100, 90);
    step(3, 'm', 2, 160, 95);
    step(2, 'b', 0, 0, 0);
    begin();
    aes_set(0, 1, 1, 1, 0, 0);
    aes(21);
    aes_set(0, 60, 60, 20, 10, 0);
    ok &= aes(70) == 1 && aes_out[1] == 101 && aes_out[2] == 36;
    over();
    press(1, 60, 60);
    step(3, 'm', 2, 100, 90);
    step(3, 'm', 2, 190, 195);
    step(2, 'b', 0, 0, 0);
    begin();
    aes_set(0, 1, 1, 1, 0, 0);
    aes(21);
    aes_set(0, 40, 20, 50, 50, 10);
    aes_in[5] = 20;
    aes_in[6] = 170;
    aes_in[7] = 90;
    ok &= aes(71) == 1 && aes_out[1] == 140 && aes_out[2] == 90;
    over();
    return ok && was == sum() && aes(72) == 1;
}

/* A program that ends takes its windows with it, and gives back the screen. */
static int ended(void)
{
    struct rect s;
    short top;
    int ok = 1;

    for (u16 i = 0; i < 2; i++) {
        struct rect r = random_rect();

        open_one(0xFEF, &r);
    }
    pump(0);
    top = order[0]->handle;
    ok &= run_child('y', 0, CHILD) == 14;
    aes(10);
    pump(0);
    ok &= get(0, 10, &s) && s.x == top && as_model();
    close_all();
    return ok && get(0, 10, &s) && s.x == 0 && as_model();
}

#ifndef PROGRAM     /* a program cannot start another inside itself */
/* ---------------------------------------------------------- two programs --- */

/* Runs beside this one, with a window of its own; it draws only a frame. */
static short guest_control[5], guest_global[15], guest_in[16], guest_out[8], guest_message[8];
static void *guest_from[4];
static volatile short guest_handle, guest_keys, guest_redraws, guest_go, guest_done, guest_clicks;

static void guest_call(short call)
{
    static void *const block[6] = { guest_control, guest_global, guest_in, guest_out, guest_from, guest_from };
    register long d0 __asm__("d0") = 200;
    register const void *d1 __asm__("d1") = block;

    guest_control[0] = call;
    __asm__ volatile("trap #2" : "+d"(d0) : "d"(d1) : "a0", "a1", "d2", "a2", "cc", "memory");
}

static void guest(void)
{
    guest_call(10);
    guest_in[0] = 0x2B;
    guest_call(100);
    guest_handle = guest_in[0] = guest_out[0];
    guest_in[1] = 20;
    guest_in[2] = 60;
    guest_in[3] = 150;
    guest_in[4] = 90;
    guest_call(101);
    for (;;) {
        guest_from[0] = guest_message;
        guest_in[0] = MU_MESAG | MU_TIMER | MU_KEYBD | MU_BUTTON;
        guest_in[1] = guest_in[2] = guest_in[3] = 1;
        guest_in[14] = 10;
        guest_in[15] = 0;
        guest_call(25);
        guest_keys += guest_out[0] & MU_KEYBD ? 1 : 0;
        guest_clicks += guest_out[0] & MU_BUTTON ? 1 : 0;
        if (guest_out[0] & MU_MESAG) {
            guest_in[0] = guest_handle;
            if (guest_message[0] == 20)
                guest_redraws++;
            if (guest_message[0] == 21) {
                guest_in[1] = 10;
                guest_call(105);
            }
        }
        if (guest_go) {
            guest_go = 0;
            guest_in[0] = guest_handle;
            guest_in[1] = 5;
            guest_in[2] = 30;
            guest_in[3] = 70;
            guest_in[4] = 150;
            guest_in[5] = 90;
            guest_call(105);
            guest_done = 1;
        }
    }
}

static struct page second;
static u32 *second_stack;

static long start_second(void)
{
    u8 *p = (u8 *)&second;

    for (u16 i = 0; i < sizeof second; i++)
        p[i] = 0;
    second.low = (char *)&second;
    second.high = (char *)(second_stack + AES_ROOM / 4 + 256);
    second.text = (char *)guest;
    aes_start(&second, (u8 *)second_stack);
    return 0;
}
static long end_second(void)
{
    aes_end(&second);
    return 0;
}

static int two_programs(void)
{
    struct rect r = { 60, line + 30, 200, 100 }, s;
    static const struct act typed[] = { { 3, 'k', 0x1E }, { 3, 'k', 0x1E }, { 0, 0 } };
    struct pane *p = open_one(0x2F, &r);
    int ok;

    guest_handle = guest_keys = guest_redraws = guest_go = guest_done = guest_clicks = 0;
    /* one that ends while it has the screen for itself: the next in its place has not */
    ok = run_child('y', 0, CHILD) == 14;
    aes(10);
    second_stack = (u32 *)Malloc(AES_ROOM + 1024L);
    Supexec(start_second);
    pump(60);
    ok &= guest_handle > 0 && get(0, 10, &s) && s.x == guest_handle && s.y != aes_global[2] && guest_redraws == 1;
    play(typed);                            /* its window is on top: so are its keys */
    pump(200);
    ok &= guest_keys == 2;
    n_steps = 0;
    click(4, 60, 100);                      /* and a click in it */
    begin();
    pump(200);
    over();
    ok &= guest_clicks >= 1;                /* more if it is asked again while it is held */
    guest_clicks = 0;
    click(4, r.x + r.w - 40, r.y + r.h - 20);       /* now ours */
    begin();
    pump(200);
    over();
    ok &= get(0, 10, &s) && s.x == p->handle && guest_clicks == 0;
    play(typed);
    aes_in[0] = MU_KEYBD | MU_TIMER;
    aes_in[14] = 1000;
    aes_in[15] = 0;
    ok &= aes(25) == MU_KEYBD && aes(25) == MU_KEYBD && guest_keys == 2;
    finish_script();
    /* while we draw, it cannot move its window */
    update(1);
    update(1);                              /* twice, and only half of it is over */
    update(0);
    guest_go = 1;
    aes_in[0] = 100;
    aes_in[1] = 0;
    aes(24);
    ok &= !guest_done && !guest_go && get(guest_handle, 5, &s) && s.x == 20;
    update(0);
    pump(60);
    ok &= guest_done && get(guest_handle, 5, &s) && s.x == 30 && s.y == 70;
    aes_in[0] = 0x101;                      /* nobody has it: no waiting */
    ok &= aes(107) == 1;
    update(0);
    Supexec(end_second);
    pump(0);
    Mfree(second_stack);
    ok &= n_order == 1 && as_model() && as_new();
    close_all();
    return ok;
}
#endif

/* Results are shown at the end: the screen is what is tested. */
static struct { const char *name; int ok; } results[12];
static u16 n_results;

static void keep(const char *what, int ok)
{
    results[n_results].name = what;
    results[n_results++].ok = ok;
}

/* void test_frames(void): called in user mode. */
void test_frames(void)
{
    before = (u32 *)Malloc(32000L);
    rez_now = Getrez();
    line = rez_now == 2 ? 16 : 8;
    wide = rez_now ? 640 : 320;
    tall = rez_now == 2 ? 400 : 200;
    n_steps = n_results = n_order = 0;
    for (u16 i = 0; i < MOST; i++)
        panes[i].handle = panes[i].open = 0;
    Supexec(hook);
    aes(10);
    aes(77);
    contrl[6] = aes_out[0];
    station = open_vdi(100);
    vdi1(23, 1);
    vdi1(104, 0);
    mouse_to(100, 60);
    keep("wind_calc _get", measures());
    keep("wind_create _open _delete", handles());
    keep("windows, at random", random_windows(rez_now ? 120 : 160));
    keep("windows, what is redrawn", uncovered());
    keep("windows, with the mouse", by_mouse());
    keep("graf_dragbox _rubberbox", outlines());
    keep("windows of a program", ended());
#ifndef PROGRAM
    keep("windows of two programs", two_programs());
#endif
    contrl[6] = station;
    vdi(101, 0, 0);
    aes(19);
    Supexec(unhook);
    Mfree(before);
    for (u16 i = 0; i < n_results; i++)
        check(results[i].name, results[i].ok);
}
