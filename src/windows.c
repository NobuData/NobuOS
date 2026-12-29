/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS - AES: windows.
 *
 * Windows move and change size with their contents.  While the button is held the program
 * gets one message after another, the next one when it has worked off the last.  What was
 * on the screen before is moved by the Blitter; only what has come into view is drawn.
 *
 * What a program still has to draw belongs to the window, not to the queue of messages.  So
 * it cannot get lost, moves when the window moves, and is put together while it waits.
 *
 * Written from the published AES documentation.
 */
#include "boot.h"
#include "../test/trap.h"
#include "../programs/objects.h"
#include "aes.h"

enum { NAME = 1, CLOSER = 2, FULLER = 4, MOVER = 8, INFO = 0x10, SIZER = 0x20, UPARROW = 0x40, DNARROW = 0x80,
       VSLIDE = 0x100, LFARROW = 0x200, RTARROW = 0x400, HSLIDE = 0x800 };
enum { TITLE = NAME | CLOSER | FULLER | MOVER, UPRIGHT = UPARROW | DNARROW | VSLIDE, LEVEL = LFARROW | RTARROW | HSLIDE };
enum { WM_REDRAW = 20, WM_TOPPED, WM_CLOSED, WM_FULLED, WM_ARROWED, WM_HSLID, WM_VSLID, WM_SIZED, WM_MOVED };
enum { WINDOWS = 16, PIECES = 64, DIRTY = 4 };

struct rect { short x, y, w, h; };

struct window {
    struct process *owner;                  /* 0: free */
    u16 kind, is_open, own_clicks;
    struct rect now, before, full;          /* with the frame */
    const char *name, *info;
    short place[2], size[2];                /* of the sliders: level, upright */
    short next;                             /* for WF_NEXTXYWH */
    u16 n_dirty;
    struct rect dirty[DIRTY];               /* on the screen; the program has to draw it */
};

static struct window windows[WINDOWS];      /* handle 1 is the first */
static struct window *stack[WINDOWS];       /* the open ones, from the top */
static u16 n_open;
static struct rect pieces[PIECES], moved[PIECES];
static u16 n_pieces;
static struct { struct process *owner; u16 depth; } locks[2];   /* the screen, the mouse */
static struct { struct object *tree; short first; struct process *owner; u16 seen; } desk;

/* What the button is doing to a window */
enum { NOTHING, MOVING, SIZING, SLIDING, ARROW };
static struct {
    u16 doing;
    struct window *window;
    short x, y;                             /* the mouse, from what it holds */
    short along, last;                      /* 1 for upright sliders; what was said last */
    short last_y, part;
    u32 next;                               /* when an arrow does it again */
    u32 frame;                              /* the picture in which the last step was done */
} drag;

struct process nobody;                      /* clicks that are for the AES itself */

static short handle_of(const struct window *w)
{
    return divide((u16)((const u8 *)w - (const u8 *)windows), sizeof *w) + 1;
}

/* ------------------------------------------------------------- rectangles --- */

static short width(void)  { return REG8(0x44C) ? 640 : 320; }
static short height(void) { return REG8(0x44C) == 2 ? 400 : 200; }
static short least(short a, short b) { return a < b ? a : b; }
static short most(short a, short b) { return a > b ? a : b; }

/* All of the screen but the menu bar */
static struct rect room(void)
{
    short bar = line_height() + 3;

    return (struct rect){ 0, bar, width(), height() - bar };
}

/* -> is there anything that both have? */
static int common(struct rect *to, const struct rect *a, const struct rect *b)
{
    short x = most(a->x, b->x), y = most(a->y, b->y);
    short w = least(a->x + a->w, b->x + b->w) - x, h = least(a->y + a->h, b->y + b->h) - y;

    to->x = x;
    to->y = y;
    to->w = w;
    to->h = h;
    return w > 0 && h > 0;
}

static int same(const struct rect *a, const struct rect *b)
{
    return a->x == b->x && a->y == b->y && a->w == b->w && a->h == b->h;
}

static int holds(const struct rect *r, short x, short y)
{
    return x >= r->x && y >= r->y && x < r->x + r->w && y < r->y + r->h;
}

static void piece(short x, short y, short w, short h)
{
    if (w > 0 && h > 0 && n_pieces < PIECES)
        pieces[n_pieces++] = (struct rect){ x, y, w, h };
}

/* The pieces, without this rectangle */
static void without(const struct rect *hole)
{
    for (u16 i = 0; i < n_pieces;) {
        struct rect a = pieces[i], c;

        if (!common(&c, &a, hole)) {
            i++;
            continue;
        }
        pieces[i] = pieces[--n_pieces];
        piece(a.x, a.y, a.w, c.y - a.y);
        piece(a.x, c.y + c.h, a.w, a.y + a.h - c.y - c.h);
        piece(a.x, c.y, c.x - a.x, c.h);
        piece(c.x + c.w, c.y, a.x + a.w - c.x - c.w, c.h);
    }
}

/* The pieces are what can be seen of a rectangle that belongs to a window; 0: the desktop */
static void seen_of(const struct rect *r, const struct window *w)
{
    struct rect all = room(), c;

    n_pieces = 0;
    if (!common(&c, r, &all))
        return;
    piece(c.x, c.y, c.w, c.h);
    for (u16 i = 0; i < n_open && stack[i] != w; i++)
        without(&stack[i]->now);
}

/* ----------------------------------------------------------- what is where --- */

static short title_height(void) { return line_height() + 4; }           /* with both lines */
static short info_height(void)  { return line_height() + 3; }           /* with the lower one */
static short bar_width(void)    { return REG8(0x44C) ? 17 : 13; }       /* with both lines */
static short bar_height(void)   { return REG8(0x44C) == 2 ? 17 : 13; }

/* What the frame takes on each side */
static void frame_of(u16 kind, short *left, short *top, short *right, short *bottom)
{
    *left = 1;
    *top = kind & TITLE ? title_height() : 1;
    if (kind & INFO)
        *top += info_height();
    *right = kind & (UPRIGHT | SIZER) ? bar_width() : 1;
    if (!(kind & UPRIGHT) && kind & LEVEL)
        *right = 1;                         /* there is room for the corner below */
    *bottom = kind & LEVEL ? bar_height() : 1;
}

static struct rect inside(const struct window *w)
{
    short left, top, right, bottom;

    frame_of(w->kind, &left, &top, &right, &bottom);
    return (struct rect){ w->now.x + left, w->now.y + top, w->now.w - left - right, w->now.h - top - bottom };
}

/* The parts of the frame, in the order of a bar: arrow, way, slider, way, arrow */
enum { WORK, BORDER, CLOSE, FULL, MOVE, CORNER, BEFORE, ABOVE, SLIDER, BELOW, AFTER };

/* A scroll bar without its lines.  -> 0 if the window has none */
static int bar_of(const struct window *w, short upright, struct rect *r)
{
    struct rect in = inside(w);
    int corner = w->kind & SIZER;

    if (!(w->kind & (upright ? UPRIGHT : LEVEL)))
        return 0;
    if (upright) {
        r->x = in.x + in.w + 1;
        r->y = in.y;
        r->w = bar_width() - 2;
        r->h = in.h;
        if (corner && !(w->kind & LEVEL))
            r->h -= bar_height() - 1;
    } else {
        r->x = in.x;
        r->y = in.y + in.h + 1;
        r->w = in.w;
        r->h = bar_height() - 2;
        if (corner && !(w->kind & UPRIGHT))
            r->w -= bar_width() - 1;
    }
    return r->w > 0 && r->h > 0;
}

/* Along a bar: where the way between the arrows begins, how long it is, and the slider */
static void way_of(const struct window *w, short upright, const struct rect *bar, short *from, short *way, short *at, short *long_is)
{
    short arrow = upright ? bar->w + 1 : bar->h + 1;
    short first = w->kind & (upright ? UPARROW : LFARROW) ? arrow : 0, last = w->kind & (upright ? DNARROW : RTARROW) ? arrow : 0;
    short all = upright ? bar->h : bar->w, size = w->size[upright], n;

    if (first + last > all)
        first = last = 0;                   /* no room for arrows */
    *from = first;
    *way = n = all - first - last;
    *at = 0;
    *long_is = 0;
    if (!(w->kind & (upright ? VSLIDE : HSLIDE)) || size >= 1000 || n < 12)
        return;                             /* everything can be seen */
    n = size < 0 ? 0 : divide((u32)(u16)n * (u16)size, 1000);
    *long_is = n = most(n, 9);
    *at = divide((u32)(u16)(*way - n) * (u16)w->place[upright] + 500, 1000);
}

/* What is at a place of a window; *upright says which bar it is */
static short part_at(const struct window *w, short x, short y, short *upright)
{
    struct rect in = inside(w), bar;
    short at_x = x - w->now.x, at_y = y - w->now.y, box = REG8(0x44C) ? 24 : 13;

    if (holds(&in, x, y))
        return WORK;
    if (w->kind & TITLE && at_y < title_height()) {
        if (w->kind & CLOSER && at_x < box)
            return CLOSE;
        if (w->kind & FULLER && at_x >= w->now.w - box)
            return FULL;
        return w->kind & MOVER ? MOVE : BORDER;
    }
    if (w->kind & SIZER && at_x > w->now.w - bar_width() && at_y > w->now.h - bar_height())
        return CORNER;
    for (*upright = 0; *upright < 2; ++*upright) {
        short from, way, place, size, at;

        if (!bar_of(w, *upright, &bar) || !holds(&bar, x, y))
            continue;
        way_of(w, *upright, &bar, &from, &way, &place, &size);
        at = (*upright ? y - bar.y : x - bar.x) - from;
        if (at < 0)
            return BEFORE;
        if (at >= way)
            return AFTER;
        return !size ? BORDER : at < place ? ABOVE : at < place + size ? SLIDER : BELOW;
    }
    return BORDER;
}

/* ----------------------------------------------------------------- drawing --- */

static const u16 up_picture[4] = { 0x1000, 0x3800, 0x7C00, 0xFE00 };
static const u16 down_picture[4] = { 0xFE00, 0x7C00, 0x3800, 0x1000 };
static const u16 left_picture[7] = { 0x1000, 0x3000, 0x7000, 0xF000, 0x7000, 0x3000, 0x1000 };
static const u16 right_picture[7] = { 0x8000, 0xC000, 0xE000, 0xF000, 0xE000, 0xC000, 0x8000 };

/* Light gray where there is one, otherwise a few dots */
static void light(short x, short y, short w, short h)
{
    if (REG8(0x44C) == 2)
        aes_rect(x, y, w, h, 1, 2, REPLACE);
    else
        aes_rect(x, y, w, h, REG8(0x44C) ? 3 : 8, SOLID, REPLACE);
}

static void edges(short x, short y, short w, short h, u16 pen)
{
    aes_rect(x, y, w, 1, pen, SOLID, REPLACE);
    aes_rect(x, y + h - 1, w, 1, pen, SOLID, REPLACE);
    aes_rect(x, y, 1, h, pen, SOLID, REPLACE);
    aes_rect(x + w - 1, y, 1, h, pen, SOLID, REPLACE);
}

/* The two buttons in the title: number 0 closes, 1 is for full size */
static void draw_button(const struct window *w, short number, int pressed)
{
    short high = line_height() == 16 ? 10 : 6, wide = REG8(0x44C) == 1 ? 12 : high, gap = REG8(0x44C) == 1 ? 8 : 4;
    short x = number ? w->now.x + w->now.w - gap - wide : w->now.x + gap, y = w->now.y + ((title_height() - high) >> 1);

    if (pressed) {
        aes_rect(x, y, wide, high, 0, SOLID, REPLACE);
        return;
    }
    aes_rect(x, y, wide, high, accent_pen(), SOLID, REPLACE);
    edges(x, y, wide, high, 0);
    if (number)
        aes_rect(x, y + 1, wide, high >> 2, 0, SOLID, REPLACE);
}

static void draw_title(const struct window *w)
{
    short h = title_height(), line = line_height(), n, x, from, to;
    int active = w == stack[0];

    aes_rect(w->now.x + 1, w->now.y + 1, w->now.w - 2, h - 2, active ? accent_pen() : 0, SOLID, REPLACE);
    aes_rect(w->now.x, w->now.y + h - 1, w->now.w, 1, 1, SOLID, REPLACE);
    if (active && w->kind & CLOSER)
        draw_button(w, 0, 0);
    if (active && w->kind & FULLER)
        draw_button(w, 1, 0);
    if (!(w->kind & NAME) || !w->name)
        return;
    n = text_length(w->name);
    from = w->now.x + (w->kind & CLOSER ? REG8(0x44C) ? 24 : 13 : 3);
    to = w->now.x + w->now.w - (w->kind & FULLER ? REG8(0x44C) ? 24 : 13 : 3);
    n = least(n, (to - from) >> 3);
    x = w->now.x + ((w->now.w - n * 8) >> 1);
    x = most(least(x, to - n * 8), from);
    if (n > 0)
        draw_letters(x, w->now.y + ((h - line) >> 1), w->name, n, active ? 0 : REG8(0x44C) ? 1 : 9, OVER);
}

static void draw_info(const struct window *w)
{
    short y = w->now.y + (w->kind & TITLE ? title_height() : 1), h = info_height(), n;

    if (REG8(0x44C) == 2)
        aes_rect(w->now.x + 1, y, w->now.w - 2, h - 1, 0, SOLID, REPLACE);
    else
        light(w->now.x + 1, y, w->now.w - 2, h - 1);
    aes_rect(w->now.x, y + h - 1, w->now.w, 1, 1, SOLID, REPLACE);
    if (!w->info)
        return;
    n = least(text_length(w->info), (w->now.w - 8) >> 3);
    if (n > 0)
        draw_letters(w->now.x + 5, y + 1, w->info, n, 1, OVER);
}

/* `all`: with the arrows, which do not change when the slider moves */
static void draw_bar(const struct window *w, short upright, int all)
{
    struct rect r;
    short from, way, at, size, empty, side;

    if (!bar_of(w, upright, &r))
        return;
    way_of(w, upright, &r, &from, &way, &at, &size);
    empty = !size;
    if (upright) {
        side = (r.w - 7) >> 1;
        if (all)
            aes_rect(r.x - 1, r.y, 1, r.h, 1, SOLID, REPLACE);
        if (all && from) {
            aes_rect(r.x, r.y, r.w, from - 1, 0, SOLID, REPLACE);
            one_color(r.x + side, r.y + ((from - 4) >> 1), 7, 4, up_picture, 1, 0, 0, empty && !REG8(0x44C) ? 9 : 1);
            aes_rect(r.x, r.y + from - 1, r.w, 1, 1, SOLID, REPLACE);
        }
        if (all && from + way < r.h) {
            short y = r.y + from + way;

            aes_rect(r.x, y, r.w, 1, 1, SOLID, REPLACE);
            aes_rect(r.x, y + 1, r.w, r.w, 0, SOLID, REPLACE);
            one_color(r.x + side, y + 1 + ((r.w - 3) >> 1), 7, 4, down_picture, 1, 0, 0, empty && !REG8(0x44C) ? 9 : 1);
        }
        if (empty) {
            aes_rect(r.x, r.y + from, r.w, way, 0, SOLID, REPLACE);
            return;
        }
        light(r.x, r.y + from, r.w, at);
        aes_rect(r.x, r.y + from + at, r.w, size, 0, SOLID, REPLACE);
        light(r.x, r.y + from + at + size, r.w, way - at - size);
        aes_rect(r.x, r.y + from + at, r.w, 1, at ? 1 : 0, SOLID, REPLACE);
        aes_rect(r.x, r.y + from + at + size - 1, r.w, 1, at + size < way ? 1 : 0, SOLID, REPLACE);
    } else {
        side = (r.h - 7) >> 1;
        if (all)
            aes_rect(r.x, r.y - 1, r.w, 1, 1, SOLID, REPLACE);
        if (all && from) {
            aes_rect(r.x, r.y, from - 1, r.h, 0, SOLID, REPLACE);
            one_color(r.x + ((from - 4) >> 1), r.y + side, 4, 7, left_picture, 1, 0, 0, empty && !REG8(0x44C) ? 9 : 1);
            aes_rect(r.x + from - 1, r.y, 1, r.h, 1, SOLID, REPLACE);
        }
        if (all && from + way < r.w) {
            short x = r.x + from + way;

            aes_rect(x, r.y, 1, r.h, 1, SOLID, REPLACE);
            aes_rect(x + 1, r.y, r.h, r.h, 0, SOLID, REPLACE);
            one_color(x + 1 + ((r.h - 3) >> 1), r.y + side, 4, 7, right_picture, 1, 0, 0, empty && !REG8(0x44C) ? 9 : 1);
        }
        if (empty) {
            aes_rect(r.x + from, r.y, way, r.h, 0, SOLID, REPLACE);
            return;
        }
        light(r.x + from, r.y, at, r.h);
        aes_rect(r.x + from + at, r.y, size, r.h, 0, SOLID, REPLACE);
        light(r.x + from + at + size, r.y, way - at - size, r.h);
        aes_rect(r.x + from + at, r.y, 1, r.h, at ? 1 : 0, SOLID, REPLACE);
        aes_rect(r.x + from + at + size - 1, r.y, 1, r.h, at + size < way ? 1 : 0, SOLID, REPLACE);
    }
}

/* Where the bars meet; the angles are for changing the size. */
static void draw_corner(const struct window *w)
{
    short x = w->now.x + w->now.w - bar_width(), y = w->now.y + w->now.h - bar_height(), k = bar_height() - 6;

    aes_rect(x, y, bar_width(), 1, 1, SOLID, REPLACE);
    aes_rect(x, y, 1, bar_height(), 1, SOLID, REPLACE);
    aes_rect(x + 1, y + 1, bar_width() - 2, bar_height() - 2, 0, SOLID, REPLACE);
    if (!(w->kind & SIZER))
        return;
    x += bar_width() - 4;
    y += bar_height() - 4;
    aes_rect(x - k + 1, y, k, 1, 1, SOLID, REPLACE);        /* two angles, open to the inside */
    aes_rect(x, y - k + 1, 1, k, 1, SOLID, REPLACE);
    k -= 4;
    aes_rect(x - k - 1, y - 2, k, 1, 1, SOLID, REPLACE);
    aes_rect(x - 2, y - k - 1, 1, k, 1, SOLID, REPLACE);
}

/* Which parts of a frame to draw; bits */
enum { P_TITLE = 1, P_INFO = 2, P_LEVEL = 4, P_UPRIGHT = 8, P_REST = 16, P_ALL = 31, P_LEVEL_WAY = 32, P_UPRIGHT_WAY = 64 };

/* The frame, cut to the clip */
static void draw_frame(const struct window *w, u16 parts)
{
    if (parts & P_REST)
        edges(w->now.x, w->now.y, w->now.w, w->now.h, 1);
    if (parts & P_TITLE && w->kind & TITLE)
        draw_title(w);
    if (parts & P_INFO && w->kind & INFO)
        draw_info(w);
    if (parts & (P_LEVEL | P_LEVEL_WAY))
        draw_bar(w, 0, parts & P_LEVEL);
    if (parts & (P_UPRIGHT | P_UPRIGHT_WAY))
        draw_bar(w, 1, parts & P_UPRIGHT);
    if (parts & P_REST && (w->kind & SIZER || (w->kind & UPRIGHT && w->kind & LEVEL))) {
        draw_corner(w);
        if (!(w->kind & (UPRIGHT | LEVEL))) {           /* a strip with nothing but the corner */
            struct rect in = inside(w);

            aes_rect(in.x + in.w, in.y, 1, in.h, 1, SOLID, REPLACE);
            aes_rect(in.x + in.w + 1, in.y, bar_width() - 2, in.h - bar_height() + 1, 0, SOLID, REPLACE);
        }
    }
}

/* Parts of the frame, where they can be seen.  Uses the pieces. */
static void draw_parts(const struct window *w, u16 parts)
{
    if (!w->is_open)
        return;
    seen_of(&w->now, w);
    for (u16 i = 0; i < n_pieces; i++) {
        set_clip(pieces[i].x, pieces[i].y, pieces[i].w, pieces[i].h);
        draw_frame(w, parts);
    }
}

/* The background, or what a program has put there */
static void draw_desk(const struct rect *r)
{
    set_clip(r->x, r->y, r->w, r->h);
    if (desk.tree)
        objc_draw(desk.tree, desk.first, 8);
    else if (REG8(0x44C) == 2)
        aes_rect(r->x, r->y, r->w, r->h, 1, HALF, REPLACE);
    else
        aes_rect(r->x, r->y, r->w, r->h, REG8(0x44C) ? 3 : 8, SOLID, REPLACE);
}

/* void wind_blank(...): between two programs: the background, and a bar with a name in it */
void wind_blank(const char *name)
{
    struct rect all = room();
    short n = text_length(name);

    aes_hide();
    desk.tree = 0;
    draw_desk(&all);
    set_clip(0, 0, width(), all.y);
    aes_rect(0, 0, width(), all.y - 1, 0, SOLID, REPLACE);
    aes_rect(0, all.y - 1, width(), 1, 1, SOLID, REPLACE);
    draw_letters((width() - n * 8) >> 1, 1, name, n, 1, OVER);
    aes_show(1);
}

/* ------------------------------------------------- what programs must draw --- */

/* How many pixels a rectangle has */
static u32 area(const struct rect *r) { return (u32)(u16)r->w * (u16)r->h; }

static struct rect both(const struct rect *a, const struct rect *b)
{
    short x = least(a->x, b->x), y = least(a->y, b->y);

    return (struct rect){ x, y, most(a->x + a->w, b->x + b->w) - x, most(a->y + a->h, b->y + b->h) - y };
}

/* Part of the screen has to be drawn by the program.  Rectangles are put together where
   that adds nothing, or as little as possible when there is no more room. */
static void soil(struct window *w, const struct rect *r)
{
    struct rect in = inside(w), c, sum;
    u32 best = ~0UL;
    u16 to = 0;

    if (!common(&c, r, &in))
        return;
    for (u16 i = 0; i < w->n_dirty; i++) {
        u32 more;

        sum = both(&w->dirty[i], &c);
        more = area(&sum) - area(&w->dirty[i]);
        if (more <= area(&c)) {             /* side by side, or one in the other */
            w->dirty[i] = sum;
            return;
        }
        more -= area(&c);
        if (more < best) {
            best = more;
            to = i;
        }
    }
    if (w->n_dirty < DIRTY)
        w->dirty[w->n_dirty++] = c;
    else
        w->dirty[to] = both(&w->dirty[to], &c);
}

/* int wind_message(...): the next WM_REDRAW for a program.  -> 0 if nothing is to be drawn */
int wind_message(struct process *p, short message[8])
{
    for (short i = n_open - 1; i >= 0; i--) {
        struct window *w = stack[i];

        while (w->owner == p && w->n_dirty) {
            struct rect r = w->dirty[0], in = inside(w), c;

            for (u16 k = 1; k < w->n_dirty; k++)
                w->dirty[k - 1] = w->dirty[k];
            w->n_dirty--;
            if (!common(&c, &r, &in))
                continue;
            seen_of(&c, w);
            if (!n_pieces)
                continue;                   /* it has been covered since */
            c = pieces[0];                  /* no more than what can be seen of it */
            for (u16 k = 1; k < n_pieces; k++)
                c = both(&c, &pieces[k]);
            message[0] = WM_REDRAW;
            message[1] = number_of(p);
            message[2] = 0;
            message[3] = handle_of(w);
            message[4] = c.x;
            message[5] = c.y;
            message[6] = c.w;
            message[7] = c.h;
            return 1;
        }
    }
    return 0;
}

/* Draw a part of the screen again: windows from a place in the stack on, and the desktop.
   `but` is drawn by somebody else. */
static void refresh(const struct rect *r, const struct window *but)
{
    struct rect all = room(), c;

    if (!common(&c, r, &all))
        return;
    n_pieces = 0;
    piece(c.x, c.y, c.w, c.h);
    for (u16 i = 0; i < n_open && n_pieces; i++) {
        struct window *w = stack[i];

        if (w != but)
            for (u16 k = 0; k < n_pieces; k++)
                if (common(&c, &pieces[k], &w->now)) {
                    set_clip(c.x, c.y, c.w, c.h);
                    draw_frame(w, P_ALL);
                    soil(w, &c);
                }
        without(&w->now);
    }
    for (u16 i = 0; i < n_pieces; i++) {
        struct rect one = pieces[i];

        draw_desk(&one);
    }
}

/* The same for the pieces: they are what a window has left. */
static void refresh_pieces(const struct window *but)
{
    static struct rect left[PIECES];
    u16 n = n_pieces;

    for (u16 i = 0; i < n; i++)
        left[i] = pieces[i];
    for (u16 i = 0; i < n; i++)
        refresh(&left[i], but);
}

/* The pieces have come into view in a window: its frame is drawn, the program does the rest. */
static void appear(struct window *w)
{
    for (u16 i = 0; i < n_pieces; i++) {
        set_clip(pieces[i].x, pieces[i].y, pieces[i].w, pieces[i].h);
        draw_frame(w, P_ALL);
        soil(w, &pieces[i]);
    }
}

/* ----------------------------------------------------- where windows stand --- */

/* Copy a rectangle of the screen; the Blitter routine finds the direction. */
static void carry(const struct rect *to, short dx, short dy)
{
    screen_move(to->x - dx, to->y - dy, to->w, to->h, to->x, to->y);
}

/* The window goes somewhere else, with everything in it. */
static void move(struct window *w, const struct rect *to)
{
    struct rect old = w->now, all = room();
    short dx = to->x - old.x, dy = to->y - old.y;
    u16 n = 0, left, kept;

    /* what can be seen, where it will be, as far as that can be seen there */
    seen_of(&old, w);
    for (u16 i = 0; i < n_pieces; i++) {
        struct rect r = pieces[i], c;

        r.x += dx;
        r.y += dy;
        if (common(&c, &r, &all))
            pieces[n++] = c;
    }
    n_pieces = n;
    for (u16 i = 0; i < n_open && stack[i] != w; i++)
        without(&stack[i]->now);
    n = n_pieces;
    for (u16 i = 0; i < n; i++)
        moved[i] = pieces[i];

    /* no piece may go where another one still has to come from */
    for (left = kept = n; left;) {
        u16 pick = left, i = 0;

        while (pick == left && i < left) {
            u16 k = 0;
            struct rect from, c;

            for (; k < left; k++) {
                from = moved[k];
                from.x -= dx;
                from.y -= dy;
                if (k != i && common(&c, &moved[i], &from))
                    break;
            }
            if (k == left)
                pick = i;
            i++;
        }
        if (pick == left)                   /* cannot happen with rectangles; do not hang */
            pick = 0;
        carry(&moved[pick], dx, dy);
        {
            struct rect done = moved[pick];

            moved[pick] = moved[--left];
            moved[left] = done;
        }
    }

    for (u16 i = 0; i < w->n_dirty; i++) {
        w->dirty[i].x += dx;
        w->dirty[i].y += dy;
    }
    w->now = *to;
    seen_of(&w->now, w);
    for (u16 i = 0; i < kept; i++)
        without(&moved[i]);
    appear(w);
    seen_of(&old, w);                       /* what is above has not changed */
    without(to);
    refresh_pieces(w);
    if (REG8(0x44C) == 2 && (dx | dy) & 3)       /* the dots of the bars stand elsewhere now */
        draw_parts(w, P_LEVEL_WAY | P_UPRIGHT_WAY);
}

/* Another size.  What is inside stays if the upper left corner does. */
static void resize(struct window *w, const struct rect *to)
{
    struct rect old = w->now, was = inside(w), in, stays;
    int stay = old.x == to->x && old.y == to->y;
    u16 n = 0;

    w->now = *to;
    in = inside(w);
    if (!common(&stays, &was, &in))
        stay = 0;
    if (!stay)
        w->n_dirty = 0;
    for (u16 i = 0; i < w->n_dirty; i++) {
        struct rect c;

        if (common(&c, &w->dirty[i], &in))
            w->dirty[n++] = c;
    }
    w->n_dirty = n;
    draw_parts(w, stay && old.w == to->w ? P_ALL & ~(P_TITLE | P_INFO) : P_ALL);
    seen_of(&in, w);
    if (stay)
        without(&stays);
    for (u16 i = 0; i < n_pieces; i++)
        soil(w, &pieces[i]);
    seen_of(&old, w);                       /* what is above has not changed */
    without(to);
    refresh_pieces(w);
}

static u16 place_in_stack(const struct window *w)
{
    u16 n = 0;

    while (stack[n] != w)
        n++;
    return n;
}

static void put_at(struct window *w, u16 to)
{
    u16 from = place_in_stack(w);

    for (; from > to; from--)
        stack[from] = stack[from - 1];
    for (; from < to; from++)
        stack[from] = stack[from + 1];
    stack[to] = w;
}

static void to_top(struct window *w)
{
    struct window *was = stack[0];
    u16 n;

    if (was == w)
        return;
    seen_of(&w->now, w);
    n = n_pieces;
    for (u16 i = 0; i < n; i++)
        moved[i] = pieces[i];
    put_at(w, 0);
    seen_of(&w->now, w);
    for (u16 i = 0; i < n; i++)
        without(&moved[i]);
    for (u16 i = 0; i < n_pieces; i++)
        soil(w, &pieces[i]);
    draw_parts(w, P_ALL);
    draw_parts(was, P_TITLE);
}

static void to_bottom(struct window *w)
{
    struct window *was = stack[0];
    struct rect r = w->now;

    if (stack[n_open - 1] == w)
        return;
    seen_of(&r, w);
    put_at(w, n_open - 1);
    /* of what it showed, the others get all that is theirs */
    refresh_pieces(w);
    if (was == w) {
        draw_parts(w, P_TITLE);
        draw_parts(stack[0], P_TITLE);
    }
}

static void open_window(struct window *w, const struct rect *at)
{
    w->now = w->before = *at;
    w->is_open = 1;
    w->n_dirty = 0;
    for (u16 i = n_open++; i; i--)
        stack[i] = stack[i - 1];
    stack[0] = w;
    seen_of(at, w);
    appear(w);
    if (n_open > 1)
        draw_parts(stack[1], P_TITLE);
}

static void close_window(struct window *w)
{
    int top = stack[0] == w;

    seen_of(&w->now, w);
    put_at(w, n_open - 1);
    n_open--;
    w->is_open = 0;
    w->n_dirty = 0;
    if (drag.window == w)
        drag.doing = NOTHING;
    refresh_pieces(w);
    if (top && n_open)
        draw_parts(stack[0], P_TITLE);
}

/* ------------------------------------------------------------------- locks --- */

/* struct process *wind_holder(void): who has the screen or the mouse for itself, or 0.  A
   program that waits for one it has started holds nothing. */
struct process *wind_holder(void)
{
    for (short i = 1; i >= 0; i--)
        if (locks[i].owner && may_run(locks[i].owner))
            return locks[i].owner;
    return 0;
}

/* short wind_update(...): 1 and 0 for the screen, 3 and 2 for the mouse.  With 0x100 it does
   not wait.  -> 0 if somebody else has it then */
short wind_update(struct process *p, u16 what)
{
    u16 i = what >> 1 & 1;

    if ((what & ~0x100) > 3)
        return 0;
    if (!(what & 1)) {
        if (locks[i].owner == p && !--locks[i].depth)
            locks[i].owner = 0;
        return 1;
    }
    while (locks[i].owner && locks[i].owner != p && may_run(locks[i].owner)) {
        if (what & 0x100)
            return 0;
        aes_yield();
    }
    if (locks[i].owner != p)
        locks[i].depth = 0;
    locks[i].owner = p;
    locks[i].depth++;
    return 1;
}

/* Nothing may change on the screen while another program draws. */
static void wait_for_screen(struct process *p)
{
    while (locks[0].owner && locks[0].owner != p && may_run(locks[0].owner))
        aes_yield();
    aes_hide();
}

/* ------------------------------------------------------------------- mouse --- */

static struct window *window_at(short x, short y)
{
    for (u16 i = 0; i < n_open; i++)
        if (holds(&stack[i]->now, x, y))
            return stack[i];
    return 0;
}

/* struct process *wind_clicked(...): whose click is it?  0 for the desktop, `nobody` if it is
   for the frame, or brings a window to the top. */
struct process *wind_clicked(short x, short y)
{
    struct window *w = window_at(x, y);
    short upright;

    if (!w)
        return 0;
    if ((w == stack[0] || w->own_clicks) && part_at(w, x, y, &upright) == WORK)
        return may_run(w->owner) ? w->owner : 0;
    return &nobody;
}

/* struct process *wind_front(void): the program of the window at the top, or 0 */
struct process *wind_front(void)
{
    return n_open && may_run(stack[0]->owner) ? stack[0]->owner : 0;
}

static int tell(const struct window *w, short what, short a, short b, short c, short d)
{
    short message[8] = { what, number_of(w->owner), 0, handle_of(w), a, b, c, d };

    return post(w->owner, message);
}

/* A button in the title, until it is let go */
static void press_button(struct window *w, short number)
{
    short x = mouse_x[0], y = mouse_x[1], upright, on = -1, now = 1, part = number ? FULL : CLOSE;

    do {
        if (now != on) {
            aes_hide();
            set_clip(0, 0, 640, 400);
            draw_button(w, number, on = now);
            aes_show(1);
        }
        if (!mouse_held(&x, &y))
            break;
        now = holds(&w->now, x, y) && part_at(w, x, y, &upright) == part;
    } while (1);
    now = holds(&w->now, x, y) && part_at(w, x, y, &upright) == part;
    aes_hide();
    set_clip(0, 0, 640, 400);
    draw_button(w, number, 0);
    aes_show(1);
    if (now)
        tell(w, number ? WM_FULLED : WM_CLOSED, 0, 0, 0, 0);
}

/* The number that WM_ARROWED says */
static short arrow_code(short part, short upright)
{
    static const u8 codes[2][5] = { { 6, 4, 0, 5, 7 }, { 2, 0, 0, 1, 3 } };

    return codes[upright][part - BEFORE];
}

/* void wind_click(...): the button went down on a frame, or on a window that is not at the
   top. */
void wind_click(short x, short y)
{
    struct window *w = window_at(x, y);
    short part, upright = 0;
    struct rect bar;

    if (!w)
        return;
    part = part_at(w, x, y, &upright);
    drag.doing = NOTHING;
    drag.window = w;
    drag.frame = 0;
    if (w != stack[0]) {
        tell(w, WM_TOPPED, 0, 0, 0, 0);
        if (part != MOVE)                   /* one move is enough to bring it up and away */
            return;
    }
    switch (part) {
    case CLOSE:
    case FULL:
        press_button(w, part == FULL);
        break;
    case MOVE:
        drag.doing = MOVING;
        drag.x = x - w->now.x;
        drag.y = y - w->now.y;
        drag.last = w->now.x;
        drag.last_y = w->now.y;
        break;
    case CORNER:
        drag.doing = SIZING;
        drag.x = w->now.w - x;
        drag.y = w->now.h - y;
        drag.last = w->now.w;
        drag.last_y = w->now.h;
        break;
    case SLIDER: {
        short from, way, at, size;

        bar_of(w, upright, &bar);
        way_of(w, upright, &bar, &from, &way, &at, &size);
        drag.doing = SLIDING;
        drag.along = upright;
        drag.x = (upright ? y - bar.y : x - bar.x) - from - at;
        drag.last = w->place[upright];
        break;
    }
    case BEFORE:
    case ABOVE:
    case BELOW:
    case AFTER:
        drag.doing = ARROW;
        drag.along = upright;
        drag.part = part;
        drag.next = REG32(0x4BA) + 60;      /* held: again, after a moment */
        tell(w, WM_ARROWED, arrow_code(part, upright), 0, 0, 0);
    }
}

/* Where the mouse has taken what it holds: tell the program if that is news. */
static void follow(short x, short y)
{
    struct window *w = drag.window;
    struct rect all = room();
    short a, b, least_w = 7 * (line_height() + 3), upright;

    switch (drag.doing) {
    case MOVING:
        a = most(least(x - drag.x, all.w - 16), 0);
        b = most(least(y - drag.y, all.y + all.h - title_height()), all.y);
        if (a != drag.last || b != drag.last_y)
            tell(w, WM_MOVED, a, b, w->now.w, w->now.h);
        break;
    case SIZING:
        a = most(x + drag.x, least_w);
        b = most(y + drag.y, least_w);
        if (a != drag.last || b != drag.last_y)
            tell(w, WM_SIZED, w->now.x, w->now.y, a, b);
        break;
    case SLIDING: {
        struct rect bar;
        short from, way, at, size;

        if (!bar_of(w, drag.along, &bar))
            return;
        way_of(w, drag.along, &bar, &from, &way, &at, &size);
        if (!size || way <= size)
            return;
        a = (drag.along ? y - bar.y : x - bar.x) - from - drag.x;
        a = most(least(a, way - size), 0);
        a = divide((u32)(u16)a * 1000, way - size);
        b = 0;
        if (a != drag.last)
            tell(w, drag.along ? WM_VSLID : WM_HSLID, a, 0, 0, 0);
        break;
    }
    default:
        if ((long)(REG32(0x4BA) - drag.next) >= 0 && holds(&w->now, x, y) && part_at(w, x, y, &upright) == drag.part &&
            upright == drag.along) {
            drag.next = REG32(0x4BA) + 8;
            tell(w, WM_ARROWED, arrow_code(drag.part, upright), 0, 0, 0);
        }
        return;
    }
    drag.last = a;
    drag.last_y = b;
}

static int owes_nothing(const struct process *p)
{
    if (p->waiting)
        return 0;
    for (u16 i = 0; i < n_open; i++)
        if (stack[i]->owner == p && stack[i]->n_dirty)
            return 0;
    return 1;
}

/* Has the screen been shown down to this line?  What is changed right after that has almost
   a whole picture's time to be finished, and nobody sees half a window. */
static int beam_below(short line)
{
    volatile u8 *at = (volatile u8 *)0xFFFF8205UL;
    u32 now, again = 0;

    do {
        now = again;
        again = (u32)at[0] << 16 | (u16)(at[2] << 8) | at[4];
    } while ((now ^ again) & ~0xFFUL);      /* it may have counted on in between */
    line = least(line, height());
    return (long)(again - REG32(0x44E)) >= (long)((u32)(u16)line * (u16)(REG8(0x44C) == 2 ? 80 : 160));
}

/* void wind_watch(...): a program waits.  If the mouse holds one of its windows, it is told
   the next step, once it has worked off the last one. */
void wind_watch(struct process *p)
{
    if (drag.doing && drag.window->owner != p)
        return;
    while (seen && clicker == &nobody && buttons_out != buttons_in) {
        const volatile struct button_event *e = EVENT_AT(buttons_out);

        if (drag.doing && !(e->state & 1)) {
            if (!owes_nothing(p))
                return;
            if (drag.doing != ARROW)
                follow(e->x, e->y);         /* where it was let go */
            drag.doing = NOTHING;
        }
        seen = e->state;
        buttons_out = NEXT(buttons_out);
    }
    if (!drag.doing || !owes_nothing(p))
        return;
    if (drag.frame == REG32(0x462) || !beam_below(drag.window->now.y + drag.window->now.h)) {
        aes_busy();                         /* it is a matter of a few milliseconds */
        return;
    }
    drag.frame = REG32(0x462);
    follow(mouse_x[0], mouse_x[1]);
}

/* ------------------------------------------------------------------- calls --- */

static struct window *window_of(short handle)
{
    return handle > 0 && handle <= WINDOWS && windows[handle - 1].owner ? &windows[handle - 1] : 0;
}

/* The desktop is drawn when the first window comes. */
static void show_desk(struct process *p)
{
    struct rect all = room();

    if (desk.seen)
        return;
    desk.seen = 1;
    if (!desk.owner)
        desk.owner = p;
    refresh(&all, 0);
}

/* void wind_init(void): no windows */
void wind_init(void)
{
    for (u16 i = 0; i < WINDOWS; i++)
        windows[i].owner = 0;
    n_open = 0;
    locks[0].owner = locks[1].owner = 0;
    drag.doing = NOTHING;
    desk.tree = 0;
    desk.seen = 0;
    desk.owner = 0;
}

/* short wind_create(...): -> the handle, or -1 if there are no more */
short wind_create(struct process *p, u16 kind, const short full[4])
{
    for (u16 i = 0; i < WINDOWS; i++) {
        struct window *w = &windows[i];

        if (w->owner)
            continue;
        w->owner = p;
        w->kind = kind;
        w->is_open = w->own_clicks = 0;
        w->full = (struct rect){ full[0], full[1], full[2], full[3] };
        w->now = w->before = (struct rect){ 0, 0, 0, 0 };
        w->name = w->info = 0;
        w->place[0] = w->place[1] = 0;
        w->size[0] = w->size[1] = -1;       /* as small as it can be */
        w->next = 0;
        w->n_dirty = 0;
        return i + 1;
    }
    return -1;
}

/* short wind_open(...) */
short wind_open(struct process *p, short handle, const short at[4])
{
    struct window *w = window_of(handle);

    if (!w || w->is_open)
        return 0;
    wait_for_screen(p);
    show_desk(p);
    open_window(w, (const struct rect *)at);
    aes_show(1);
    return 1;
}

/* short wind_close(...) */
short wind_close(struct process *p, short handle)
{
    struct window *w = window_of(handle);

    if (!w || !w->is_open)
        return 0;
    wait_for_screen(p);
    close_window(w);
    aes_show(1);
    return 1;
}

/* short wind_delete(...): closes it, too, if need be */
short wind_delete(struct process *p, short handle)
{
    struct window *w = window_of(handle);

    if (!w)
        return 0;
    wind_close(p, handle);
    w->owner = 0;
    return 1;
}

/* void wind_new(...): all windows go, and all locks. */
void wind_new(struct process *p)
{
    locks[0].owner = locks[1].owner = 0;
    for (short i = 1; i <= WINDOWS; i++)
        wind_delete(p, i);
}

/* void wind_forget(...): a program ends, with its windows.  `all`: it had the screen for
   itself, and another program is behind it. */
void wind_forget(struct process *p, int all)
{
    aes_hide();
    for (u16 i = 0; i < 2; i++)
        if (locks[i].owner == p)
            locks[i].owner = 0;
    if (desk.owner == p) {
        desk.tree = 0;
        desk.owner = 0;
    }
    for (u16 i = 0; i < WINDOWS; i++) {
        if (windows[i].owner != p)
            continue;
        if (windows[i].is_open)
            close_window(&windows[i]);
        windows[i].owner = 0;
    }
    if (!n_open)
        desk.seen = 0;
    else if (all)
        wind_refresh(0, 0, 640, 400);
    aes_show(1);
}

/* int wind_refresh(...): draw a part of the screen again, if there are windows or if the
   program has given a desktop.  -> 0 if there are neither */
int wind_refresh(short x, short y, short w, short h)
{
    struct rect r = { x, y, w, h };

    if (!desk.seen) {
        struct rect all = room();

        if (!desk.tree)
            return 0;
        desk.seen = x <= 0 && y <= all.y && x + w >= all.w && y + h >= all.y + all.h;
    }
    aes_hide();
    refresh(&r, 0);
    aes_show(1);
    return 1;
}

static void tell_rect(short out[4], const struct rect *r)
{
    out[0] = r->x;
    out[1] = r->y;
    out[2] = r->w;
    out[3] = r->h;
}

static void tell_long(short out[2], u32 value)
{
    out[0] = value >> 16;
    out[1] = value;
}

/* short wind_get(...): `out` gets up to four words */
short wind_get(short handle, short field, short out[4])
{
    struct window *w = window_of(handle);
    struct rect all = room(), r;
    static short next_of_desk;

    out[0] = out[1] = out[2] = out[3] = 0;
    switch (field) {                        /* these ask nothing about a window */
    case 10:                                /* WF_TOP */
        if (n_open) {
            out[0] = handle_of(stack[0]);
            out[1] = number_of(stack[0]->owner);
            out[2] = n_open > 1 ? handle_of(stack[1]) : 0;
        }
        return 1;
    case 17:                                /* WF_SCREEN: room to keep a part of the screen in */
        tell_long(out, (u32)screen_room);
        tell_long(out + 2, SCREEN_ROOM);
        return 1;
    case 25:                                /* WF_BOTTOM */
        out[0] = n_open ? handle_of(stack[n_open - 1]) : 0;
        return 1;
    }
    if (!w && handle)
        return 0;
    switch (field) {
    case 1:                                 /* WF_KIND */
        out[0] = w ? w->kind : 0;
        break;
    case 2:                                 /* WF_NAME, WF_INFO */
    case 3:
        tell_long(out, w ? (u32)(field == 2 ? w->name : w->info) : 0);
        break;
    case 4:                                 /* WF_WORKXYWH */
        r = w ? inside(w) : all;
        tell_rect(out, &r);
        break;
    case 5:                                 /* WF_CURRXYWH */
        r = (struct rect){ 0, 0, width(), height() };
        tell_rect(out, w ? &w->now : &r);
        break;
    case 6:                                 /* WF_PREVXYWH */
        tell_rect(out, w ? &w->before : &all);
        break;
    case 7:                                 /* WF_FULLXYWH */
        tell_rect(out, w ? &w->full : &all);
        break;
    case 8:                                 /* WF_HSLIDE, WF_VSLIDE */
    case 9:
        out[0] = w ? w->place[field - 8] : 0;
        break;
    case 15:                                /* WF_HSLSIZE, WF_VSLSIZE */
    case 16:
        out[0] = w ? w->size[field - 15] : 0;
        break;
    case 11:                                /* WF_FIRSTXYWH, WF_NEXTXYWH */
    case 12: {
        short *next = w ? &w->next : &next_of_desk;

        if (field == 11)
            *next = 0;
        if (w && !w->is_open)
            break;
        r = w ? inside(w) : all;
        seen_of(&r, w);
        if (*next < (short)n_pieces)
            tell_rect(out, &pieces[(*next)++]);
        break;
    }
    case 14:                                /* WF_NEWDESK */
        tell_long(out, (u32)desk.tree);
        break;
    case 20:                                /* WF_OWNER */
        if (w) {
            u16 at;

            out[0] = number_of(w->owner);
            out[1] = w->is_open;
            if (w->is_open) {
                at = place_in_stack(w);
                out[2] = at ? handle_of(stack[at - 1]) : 0;
                out[3] = at + 1 < n_open ? handle_of(stack[at + 1]) : 0;
            }
        }
        break;
    case 24:                                /* WF_BEVENT */
        out[0] = w ? w->own_clicks : 0;
        break;
    default:
        return 0;
    }
    return 1;
}

static short per_mille(short n) { return most(least(n, 1000), 0); }

/* short wind_set(...): with up to four words */
short wind_set(struct process *p, short handle, short field, const short in[4])
{
    struct window *w = window_of(handle);
    u32 address = (u32)(u16)in[0] << 16 | (u16)in[1];

    if (field == 14) {                      /* WF_NEWDESK; 0 for the usual background */
        desk.tree = (struct object *)address;
        desk.first = in[2];
        desk.owner = p;
        return 1;
    }
    if (!w)
        return 0;
    if (field == 24) {
        w->own_clicks = in[0] & 1;
        return 1;
    }
    wait_for_screen(p);
    if (window_of(handle) != w)
        field = 0;                          /* gone meanwhile */
    switch (field) {
    case 1:                                 /* WF_KIND, before it is open */
        if (!w->is_open)
            w->kind = in[0];
        break;
    case 2:
        w->name = (const char *)address;
        draw_parts(w, P_TITLE);
        break;
    case 3:
        w->info = (const char *)address;
        draw_parts(w, P_INFO);
        break;
    case 5: {
        const struct rect *to = (const struct rect *)in;

        if (!w->is_open || same(to, &w->now))
            break;
        w->before = w->now;
        if (to->w == w->now.w && to->h == w->now.h)
            move(w, to);
        else
            resize(w, to);
        break;
    }
    case 7:
        w->full = *(const struct rect *)in;
        break;
    case 8:
    case 9:
    case 15:
    case 16: {
        u16 upright = field == 9 || field == 16;
        short *what = field < 10 ? &w->place[upright] : &w->size[upright];
        short to = field >= 15 && in[0] < 0 ? -1 : per_mille(in[0]);

        int was = w->size[upright] >= 1000;

        if (*what == to)
            break;
        *what = to;
        if (was != (w->size[upright] >= 1000))      /* the arrows turn gray, or black again */
            draw_parts(w, upright ? P_UPRIGHT : P_LEVEL);
        else
            draw_parts(w, upright ? P_UPRIGHT_WAY : P_LEVEL_WAY);
        break;
    }
    case 10:
        if (w->is_open)
            to_top(w);
        break;
    case 25:
        if (w->is_open)
            to_bottom(w);
        break;
    default:
        aes_show(1);
        return 0;
    }
    aes_show(1);
    return 1;
}

/* short wind_find(...): the window at a place; 0 is the desktop */
short wind_find(short x, short y)
{
    struct window *w = window_at(x, y);

    return w ? handle_of(w) : 0;
}

/* short wind_calc(...): 0 the outside for an inside, 1 the inside for an outside */
short wind_calc(short what, u16 kind, const short in[4], short out[4])
{
    short left, top, right, bottom;

    frame_of(kind, &left, &top, &right, &bottom);
    if (!what) {
        left = -left;
        top = -top;
        right = -right;
        bottom = -bottom;
    }
    out[0] = in[0] + left;
    out[1] = in[1] + top;
    out[2] = in[2] - left - right;
    out[3] = in[3] - top - bottom;
    return 1;
}
