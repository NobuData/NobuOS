/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - objects and resource files.
 *
 * Random trees with every type, state and flag, drawn through random clipping rectangles
 * in all three screen formats, are compared pixel by pixel with a slow model that knows
 * only what the documentation and docs/CALLS.md say.
 */
#include "../src/boot.h"
#include "draw.h"
#include "trap.h"
#include "../programs/aes.h"
#include "../programs/objects.h"

enum { MOST = 14 };
/* The trees are large, and nobody has this memory while they are drawn: it is behind what
   test/draw.h uses. */
#ifndef PROGRAM
#define FREE 0x38000UL
#else
static u8 free_room[32768] __attribute__((aligned(4)));
#define FREE free_room
#endif
#define PLACE(type, name, at) static __typeof__(type) *const name = (__typeof__(type) *)(FREE + (at))

PLACE(struct object, tree, 0);

struct a_text { struct text_info t; char text[14], form[14]; };
PLACE(struct a_text, texts, 0x400);
PLACE(struct bit_block, bits, 0x800);
struct an_icon { struct icon_block i; char text[8]; };
PLACE(struct an_icon, icons, 0xA00);
struct a_color_icon { struct color_icon_block b; struct color_icon c[2]; };
PLACE(struct a_color_icon, colored, 0xE00);
static struct user_block user;
static char strings[MOST][12];
PLACE(u16, noise_bits, 0x1400);
PLACE(u16[24 * 3 * 4], icon_bits, 0x1800);        /* for color icons: empty where noise_bits + 50 or + 90 are */
static long pointers[MOST];

/* ------------------------------------------------------------------- model --- */

static void m_box(short x, short y, short w, short h, u16 pen, u16 style, u16 mode)
{
    extern const u16 patterns[24][16];
    u16 color = color_of(pen);

    if (!style)
        color = 0;
    for (short b = y; b < y + h; b++)
        for (short a = x; a < x + w; a++)
            pixel(a, b, !style || style == 7 || patterns[style - 1][b & 15] >> (15 - (a & 15)) & 1, mode, color, 0);
}

/* A border `from` pixels out and `to` pixels out; negative is inside */
static void m_ring(short x, short y, short w, short h, short from, short to, u16 pen)
{
    for (short b = y - to; b < y + h + to; b++)
        for (short a = x - to; a < x + w + to; a++)
            if (a < x - from || b < y - from || a >= x + w + from || b >= y + h + from)
                pixel(a, b, 1, 1, color_of(pen), 0);
}

static void m_bits(short x, short y, short w, short h, const u16 *data, u16 words, short sx, short sy, u16 pen)
{
    for (short b = 0; b < h; b++)
        for (short a = 0; a < w; a++) {
            u16 c = a + sx, r = b + sy;

            pixel(x + a, y + b, data[r * words + (c >> 4)] >> (15 - (c & 15)) & 1, 2, color_of(pen), 0);
        }
}

static short high(void) { return rez == 2 ? 16 : 8; }
static short small(void) { return rez == 2 ? 8 : 6; }

static short count(const char *s)
{
    short n = 0;

    while (s[n])
        n++;
    return n;
}

static void m_text(short x, short y, const char *s, u16 pen, u16 mode, int tiny)
{
    extern const u8 font6x6[];
    short wide = tiny ? small() : 8, tall = tiny ? small() : high();
    const u8 *font = tall == 6 ? font6x6 : tall == 8 ? font8x8 : font8x16;

    for (; *s; s++, x += wide)
        for (short b = 0; b < tall; b++)
            for (short a = 0; a < wide; a++) {
                u16 letter = (u8)*s - 32;

                pixel(x + a, y + b, letter < 96 && font[letter * tall + b] >> (7 - a) & 1, mode, color_of(pen), 0);
            }
}

/* Half the difference, rounded down like the AES does */
static short middle(short a, short b) { return (a - b) >> 1; }

static void m_info(const struct text_info *t, short x, short y, short w, short h, int formatted, short thick)
{
    char s[20];
    const char *from = t->text;
    short n, at, tiny = t->font == 5, wide = tiny ? small() : 8;

    if (formatted) {
        if (*from == '@')
            from = "";
        for (n = 0; t->template[n]; n++)
            s[n] = t->template[n] != '_' ? t->template[n] : *from ? *from++ : '_';
    } else {
        for (n = 0; from[n]; n++)
            s[n] = from[n];
    }
    s[n] = 0;
    if (thick < 0)
        thick = 0;
    at = t->justify == 0 ? thick : t->justify == 1 ? w - n * wide - thick : middle(w, n * wide);
    m_text(x + at, y + middle(h, tiny ? small() : high()), s, t->colors >> 8 & 15, t->colors & 0x80 ? 1 : 2, tiny);
}

static void m_labels(const struct icon_block *i, short x, short y, u16 ink, u16 paper)
{
    char s[2] = { i->letter, 0 };

    if (*i->text && i->text_w) {
        m_box(x + i->text_x, y + i->text_y, i->text_w, i->text_h, paper, 7, 1);
        m_text(x + i->text_x + middle(i->text_w, count(i->text) * small()), y + i->text_y + middle(i->text_h, small()),
               i->text, ink, 2, 1);
    }
    m_text(x + i->x + i->letter_x, y + i->y + i->letter_y, s, ink, 2, 1);
}

static void m_object(const struct object *o, short x, short y)
{
    static const u8 tick[8] = { 0x01, 0x03, 0x06, 0x8C, 0xD8, 0x70, 0x20, 0 };
    long spec = o->flags & INDIRECT ? *(long *)o->spec : o->spec;
    const struct text_info *t = (const struct text_info *)spec;
    u16 state = o->state, colors = spec, blue = rez == 2 ? 1 : rez ? 2 : 4;
    short thick = 0, w = o->w, h = o->h, type = o->type;
    int lit = state & SELECTED && (type == G_BUTTON || type == G_STRING || type == G_TITLE), box = 1;
    char letter[2] = { spec >> 24, 0 };

    switch (type) {
    case G_BOX: case G_IBOX: case G_BOXCHAR: thick = (signed char)(spec >> 16); break;
    case G_BOXTEXT: case G_FBOXTEXT: thick = t->thickness; colors = t->colors; break;
    case G_BUTTON: thick = o->flags & EXIT ? o->flags & DEFAULT ? -3 : -2 : o->flags & DEFAULT ? -2 : -1; colors = 0x1100; break;
    default: box = 0;
    }
    if (state & OUTLINED) {
        m_ring(x, y, w, h, 2, 3, 1);
        m_ring(x, y, w, h, 0, 2, 0);
    }
    if (lit)
        m_box(x, y, w, h, blue, 7, 1);
    else if (box && type != G_IBOX)
        m_box(x, y, w, h, colors & 15, colors >> 4 & 7, 1);
    if (box && thick > 0)
        m_ring(x, y, w, h, -thick, 0, colors >> 12);
    if (box && thick < 0)
        m_ring(x, y, w, h, 0, -thick, colors >> 12);
    if (box && thick && state & SHADOWED) {
        short out = thick < 0 ? -thick : 0, s = 2 * (thick < 0 ? -thick : thick);

        for (short b = y - out; b < y + h + out; b++)
            for (short a = x - out; a < x + w + out; a++)
                if (a + s >= x + w + out || b + s >= y + h + out)
                    pixel(a + s, b + s, 1, 1, color_of(colors >> 12), 0);
    }
    switch (type) {
    case G_TEXT: case G_BOXTEXT: m_info(t, x, y, w, h, 0, thick); break;
    case G_FTEXT: case G_FBOXTEXT: m_info(t, x, y, w, h, 1, thick); break;
    case G_BOXCHAR: m_text(x + middle(w, 8), y + middle(h, high()), letter, colors >> 8 & 15, 2, 0); break;
    case G_BUTTON:
        m_text(x + middle(w, count((char *)spec) * 8), y + middle(h, high()), (char *)spec, !lit, 2, 0);
        break;
    case G_STRING: case G_TITLE: m_text(x, y + middle(h, high()), (char *)spec, !lit, 2, 0); break;
    case G_IMAGE: {
        const struct bit_block *b = (const struct bit_block *)spec;

        m_bits(x, y, b->bytes * 8, b->h, b->data, b->bytes / 2, b->x, b->y, b->color);
        break;
    }
    case G_ICON: {
        const struct icon_block *i = (const struct icon_block *)spec;
        u16 ink = i->letter >> 12, paper = i->letter >> 8 & 15;

        if (state & SELECTED) {
            ink = paper;
            paper = i->letter >> 12;
        }
        m_bits(x + i->x, y + i->y, i->w, i->h, i->mask, i->w >> 4, 0, 0, paper);
        m_bits(x + i->x, y + i->y, i->w, i->h, i->data, i->w >> 4, 0, 0, ink);
        m_labels(i, x, y, ink, paper);
        state &= ~SELECTED;
        break;
    }
    case G_CICON: {
        const struct color_icon_block *b = (const struct color_icon_block *)spec;
        const struct icon_block *i = &b->mono;
        const struct color_icon *c = b->colors;
        const u16 *data = c->data, *mask = c->mask;

        if (state & SELECTED && c->selected_data) {
            data = c->selected_data;
            mask = c->selected_mask;
        }
        for (short r = 0; r < i->h; r++)
            for (short a = 0; a < i->w; a++) {
                u16 at = r * (i->w >> 4) + (a >> 4), bit = 15 - (a & 15), color = 0;

                for (u16 p = 0; p < planes; p++)
                    color |= (data[at * planes + p] >> bit & 1) << p;
                if (mask[at] >> bit & 1) {
                    if (state & SELECTED && !c->selected_data && !((x + i->x + a + y + i->y + r) & 1))
                        color = color_of(1);
                    pixel(x + i->x + a, y + i->y + r, 1, 1, color, 0);
                }
            }
        m_labels(i, x, y, !(state & SELECTED), state & SELECTED ? blue : 0);
        state &= ~SELECTED;
        break;
    }
    case G_USERDEF:
        m_box(x + 1, y + 1, w - 2, h - 2, 5, 7, 1);
        state &= ~DISABLED;
        break;
    }
    if (state & CHECKED)
        for (short r = 0; r < 8; r++)
            for (short a = 0; a < 8; a++)
                if (tick[r] >> (7 - a) & 1)
                    pixel(x + 2 + a, y + middle(h, 8) + r, 1, 2, color_of(!lit), 0);
    if (state & CROSSED) {
        const short one[] = { x, y, x + w - 1, y + h - 1 }, two[] = { x, y + h - 1, x + w - 1, y };

        slow_line(one, 0xFFFF, 0, 2, color_of(1), 0);
        slow_line(two, 0xFFFF, 0, 2, color_of(1), 0);
    }
    if (state & DISABLED)
        m_box(x, y, w, h, 0, 4, 2);
    if (state & SELECTED && !lit) {
        short in = thick > 0 ? thick : 0;

        m_box(x + in, y + in, w - 2 * in, h - 2 * in, 1, 7, 3);
    }
}

static void m_tree(short number, short depth, short x, short y)
{
    const struct object *o = &tree[number];

    if (o->flags & HIDETREE)
        return;
    m_object(o, x, y);
    if (depth > 0 && o->head >= 0)
        for (short n = o->head; n != number; n = tree[n].next)
            m_tree(n, depth - 1, x + tree[n].x, y + tree[n].y);
}

/* The slow way to find: the last one in drawing order whose parents were all hit, on the
   way of the last ones */
static short m_find(short number, short depth, short x, short y, short at_x, short at_y)
{
    const struct object *o = &tree[number];
    short found = -1;

    if (o->flags & HIDETREE || at_x < x || at_y < y || at_x >= x + o->w || at_y >= y + o->h)
        return -1;
    if (depth > 0 && o->head >= 0)
        for (short n = o->head; n != number; n = tree[n].next) {
            short f = m_find(n, depth - 1, x + tree[n].x, y + tree[n].y, at_x, at_y);

            if (f >= 0)
                found = f;
        }
    return found >= 0 ? found : number;
}

/* ------------------------------------------------------------------- trees --- */

static u16 only;                            /* a type, or 0 for any */

static short control2[12], in2[16], out2[128], points2[8], points_out2[24];

/* An object of the program: draws a box inside, with a workstation of its own. */
static long draw_user(struct draw_block *b)
{
    static void *const block[5] = { control2, in2, points2, out2, points_out2 };
    register long d0 __asm__("d0");
    register const void *d1 __asm__("d1");

    if (b->parameter != 0x12345678 || b->tree != tree || b->clip_w < 1)
        return SELECTED;
#define CALL(op, points, words) (control2[0] = op, control2[1] = points, control2[3] = words, d0 = 115, d1 = block, \
    ({ __asm__ volatile("trap #2" : "+d"(d0) : "d"(d1) : "a0", "a1", "d2", "a2", "cc", "memory"); }))
    points2[0] = b->clip_x;
    points2[1] = b->clip_y;
    points2[2] = b->clip_x + b->clip_w - 1;
    points2[3] = b->clip_y + b->clip_h - 1;
    in2[0] = 1;
    CALL(129, 2, 1);
    in2[0] = 1;
    CALL(23, 0, 1);
    in2[0] = 5;
    CALL(25, 0, 1);
    points2[0] = b->x + 1;
    points2[1] = b->y + 1;
    points2[2] = b->x + b->w - 2;
    points2[3] = b->y + b->h - 2;
    CALL(114, 2, 0);
    return b->now & ~DISABLED;
}

static u16 any_pen(void) { return below(16); }

static void word_of(char *to, u16 most)
{
    u16 n = below(most + 1);

    for (u16 i = 0; i < n; i++)
        to[i] = 33 + below(94);
    to[n] = 0;
}

static void random_object(short n)
{
    struct object *o = &tree[n];
    u16 type = only ? only : G_BOX + below(14);
    short thick = (short)below(9) - 4;

    o->next = o->head = o->tail = -1;
    o->type = type;
    o->flags = below(5) ? rnd() & (EXIT | DEFAULT) : HIDETREE;
    o->state = below(2) ? 0 : rnd() & rnd() & 0x3F;
    o->x = (short)below(100) - 20;
    o->y = (short)below(60) - 10;
    o->w = 12 + below(80);
    o->h = 10 + below(40);
    switch (type) {
    case G_BOX: case G_IBOX: case G_BOXCHAR:
        o->spec = BOX_SPEC(33 + below(90), thick, rnd());
        break;
    case G_TEXT: case G_BOXTEXT: case G_FTEXT: case G_FBOXTEXT: {
        struct text_info *t = &texts[n].t;

        word_of(texts[n].text, 10);
        word_of(texts[n].form, 13);
        for (u16 i = 0; texts[n].form[i]; i++)
            if (rnd() & 1)
                texts[n].form[i] = '_';
        t->text = texts[n].text;
        t->template = texts[n].form;
        t->font = below(3) ? 3 : 5;
        t->justify = below(3);
        t->colors = rnd();
        t->thickness = thick;
        o->spec = (long)t;
        break;
    }
    case G_IMAGE: {
        struct bit_block *b = &bits[n];

        b->data = noise_bits + below(50);
        b->bytes = 2 + 2 * below(5);
        b->h = 1 + below(20);
        b->x = 0;
        b->y = below(10);
        b->color = any_pen();
        o->spec = (long)b;
        break;
    }
    case G_CICON: case G_ICON: {
        struct icon_block *i = type == G_ICON ? &icons[n].i : &colored[n].b.mono;
        struct color_icon *c = colored[n].c;

        i->mask = noise_bits + below(50);
        i->data = noise_bits + below(50);
        word_of(icons[n].text, 7);
        i->text = icons[n].text;
        i->letter = (rnd() & 0xFF00) | (below(2) ? 33 + below(90) : 32);
        i->letter_x = below(20);
        i->letter_y = below(20);
        i->x = below(12);
        i->y = below(5);
        i->w = 16 + 16 * below(3);
        i->h = 1 + below(24);
        i->text_x = below(8);
        i->text_y = 20 + below(8);
        i->text_w = below(4) ? 60 : 0;
        i->text_h = 10;
        o->spec = (long)i;
        if (type == G_CICON) {
            colored[n].b.colors = c;
            c[0].planes = planes;
            c[0].data = icon_bits[0];
            c[0].mask = noise_bits + 50;
            c[0].selected_data = below(2) ? 0 : icon_bits[1];
            c[0].selected_mask = noise_bits + 90;
            c[0].next = 0;
            if (below(2)) {                 /* one for another screen, too */
                c[1] = c[0];
                c[0].next = &c[1];
                c[1].planes = 8;
            }
        }
        break;
    }
    case G_USERDEF:
        o->spec = (long)&user;
        break;
    default:
        word_of(strings[n], 11);
        o->spec = (long)strings[n];
    }
    if (below(4) == 0) {
        pointers[n] = o->spec;
        o->spec = (long)&pointers[n];
        o->flags |= INDIRECT;
    }
}

static short random_tree(void)
{
    short n = 1 + below(MOST - 1);

    random_object(0);
    tree[0].type = rnd() & 1 ? G_BOX : G_IBOX;
    tree[0].flags = 0;
    tree[0].spec = BOX_SPEC(0, 1, rnd());
    tree[0].x = (short)below(screen_w[rez]) - 40;
    tree[0].y = (short)below(screen_h[rez]) - 30;
    tree[0].w = 150;
    tree[0].h = 100;
    for (short i = 1; i < n; i++) {
        random_object(i);
        aes_in[0] = rnd() & 1 ? 0 : below(i);
        aes_in[1] = i;
        aes_from[0] = tree;
        if (aes(40) != 1)
            return 0;
    }
    return n;
}

static void place(short number, short *x, short *y)
{
    aes_in[0] = number;
    aes_from[0] = tree;
    aes(44);
    *x = aes_out[1];
    *y = aes_out[2];
}

/* Draw tree[start], `depth` levels down, through a rectangle: like the model? */
static int through(short start, short depth, short *x, short *y, short cx, short cy, short cw, short ch)
{
    start_from_noise();
    place(start, x, y);
    clip[0] = cx < 0 ? 0 : cx;
    clip[1] = cy < 0 ? 0 : cy;
    clip[2] = cx + cw > (short)screen_w[rez] ? screen_w[rez] - 1 : cx + cw - 1;
    clip[3] = cy + ch > (short)screen_h[rez] ? screen_h[rez] - 1 : cy + ch - 1;
    aes_in[0] = start;
    aes_in[1] = depth;
    aes_in[2] = cx;
    aes_in[3] = cy;
    aes_in[4] = cw;
    aes_in[5] = ch;
    aes_from[0] = tree;
    if (aes(42) != 1)
        return 0;
    m_tree(start, depth, *x, *y);
    return same();
}

static int alike(short start, short depth, short *x, short *y)
{
    short cx = (short)below(screen_w[rez] + 60) - 60, cy = (short)below(screen_h[rez] + 60) - 60;
    short cw = below(4) ? 1 + below(screen_w[rez]) : 700, ch = below(4) ? 1 + below(screen_h[rez]) : 500;

    return through(start, depth, x, y, cx, cy, cw, ch);
}

/* Only the outermost line of something can be seen, on each side; or not even that. */
static int edges(void)
{
    static const u16 types[] = { G_BOX, G_IMAGE, G_STRING };
    int ok = 1;

    for (u16 i = 0; i < 3; i++) {
        short x, y, w = i == 1 ? 32 : 40, h = i == 1 ? 20 : high();

        only = types[i];
        random_object(0);
        only = 0;
        tree[0].flags = tree[0].state = 0;
        tree[0].x = 101;
        tree[0].y = 60;
        tree[0].w = w;
        tree[0].h = h;
        if (i == 0) {
            tree[0].spec = BOX_SPEC(0, 0, 0x1171);
        } else if (i == 1) {
            bits[0].bytes = 4;
            bits[0].h = h;
            bits[0].data = noise_bits;
            bits[0].color = 1;
            tree[0].spec = (long)&bits[0];
        } else {
            tree[0].spec = (long)"HHHHH";
        }
        for (short more = 0; more < 2; more++) {
            ok &= through(0, 0, &x, &y, 101 + w - more, 0, 100, 199);
            ok &= through(0, 0, &x, &y, 0, 0, 101 + more, 199);
            ok &= through(0, 0, &x, &y, 0, 60 + h - more, 300, 50);
            ok &= through(0, 0, &x, &y, 0, 0, 300, 60 + more);
        }
    }
    return ok;
}

/* One object of a type, in many places and states */
static int alone(u16 type, u16 cases)
{
    int ok = 1;

    only = type;
    while (ok && cases--) {
        short x, y;

        random_object(0);
        tree[0].flags &= ~HIDETREE;
        tree[0].x = (short)below(screen_w[rez]) - 40;
        tree[0].y = (short)below(screen_h[rez]) - 30;
        ok = alike(0, 0, &x, &y);
    }
    only = 0;
    return ok;
}

static int drawing(u16 cases)
{
    for (u16 k = 0; k < cases; k++) {
        short n = random_tree(), start = below(3) ? 0 : below(n), depth = below(4), x, y;

        if (!n || !alike(start, depth, &x, &y))
            return 0;
        /* and what lies where? */
        for (u16 i = 0; i < 20; i++) {
            short ax = x + (short)below(200) - 30, ay = y + (short)below(130) - 20;

            aes_in[0] = start;
            aes_in[1] = depth;
            aes_in[2] = ax;
            aes_in[3] = ay;
            aes_from[0] = tree;
            if (aes(43) != m_find(start, depth, x, y, ax, ay))
                return 0;
        }
    }
    return 1;
}

/* Take objects out, put them back and move them, against a plain list. */
static int family(void)
{
    short list[MOST], n = 0;

    for (short i = 0; i < MOST; i++)
        tree[i].next = tree[i].head = tree[i].tail = -1;
    for (u16 k = 0; k < 600; k++) {
        short what = below(3), who = 1 + below(MOST - 1), at = -1, to;

        for (short i = 0; i < n; i++)
            if (list[i] == who)
                at = i;
        aes_from[0] = tree;
        if (at < 0) {
            aes_in[0] = 0;
            aes_in[1] = who;
            if (aes(40) != 1)
                return 0;
            list[n++] = who;
        } else if (what == 0) {
            aes_in[0] = who;
            if (aes(41) != 1)
                return 0;
            for (n--; at < n; at++)
                list[at] = list[at + 1];
        } else {
            to = (short)below(n + 1) - 1;
            aes_in[0] = who;
            aes_in[1] = to;
            if (aes(45) != 1)
                return 0;
            if (to < 0)
                to = n - 1;
            for (; at < n - 1; at++)
                list[at] = list[at + 1];
            for (at = n - 1; at > to; at--)
                list[at] = list[at - 1];
            list[to] = who;
        }
        if (tree[0].head != (n ? list[0] : -1) || tree[0].tail != (n ? list[n - 1] : -1))
            return 0;
        for (short i = 0; i < n; i++)
            if (tree[list[i]].next != (i < n - 1 ? list[i + 1] : 0))
                return 0;
    }
    aes_in[0] = 0;
    aes_from[0] = tree;
    return aes(41) == 0;                    /* the root stays */
}

static short edit(short key, short at, short kind)
{
    aes_in[0] = 1;
    aes_in[1] = key;
    aes_in[2] = at;
    aes_in[3] = kind;
    aes_from[0] = tree;
    aes(46);
    return aes_out[1];
}

static int is(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

static u16 field;                           /* the type to test */

/* Type into a field, and look whether what is seen fits what is stored. */
static int typing(char *text, const char *form, char *valid, short length, const char *keys, const char *result, short end)
{
    struct text_info *t = &texts[1].t;
    short at;

    random_object(0);
    random_object(1);
    tree[0].type = G_BOX;
    tree[0].flags = 0;
    tree[0].x = 20;
    tree[0].y = 20;
    tree[0].w = 250;
    tree[0].h = 60;
    tree[0].spec = BOX_SPEC(0, 1, 0x1100);
    tree[0].head = tree[0].tail = 1;
    tree[0].state = tree[1].state = 0;
    tree[1].next = 0;
    tree[1].type = field;
    tree[1].flags = EDITABLE;
    tree[1].x = tree[1].y = 10;
    tree[1].w = 200;
    tree[1].h = 24;
    tree[1].spec = (long)t;
    t->text = text;
    t->template = (char *)form;
    t->valid = valid;
    t->text_length = length;
    t->font = 3;
    t->justify = 0;
    t->colors = 0x1180;
    t->thickness = 1;
    start_from_noise();
    clip[0] = clip[1] = 0;
    clip[2] = screen_w[rez] - 1;
    clip[3] = screen_h[rez] - 1;
    m_tree(0, 1, 20, 20);
    aes_in[0] = 0;
    aes_in[1] = 1;
    aes_in[2] = aes_in[3] = 0;
    aes_in[4] = 640;
    aes_in[5] = 400;
    aes_from[0] = tree;
    aes(42);
    if (!same())
        return 0;
    at = edit(0, 0, 1);
    if (same())                             /* a cursor can be seen */
        return 0;
    for (; *keys; keys++)
        at = edit(*keys == '<' ? 0x4B00 : *keys == '>' ? 0x4D00 : *keys == '#' ? 0x537F : 0x3400 | *keys, at, 2);     /* with a scan code, like real keys */
    if (!is(text, result) || at != end)
        return 0;
    /* the cursor stands before letter `at` */
    {
        short left = 20 + 10 + (field == G_FBOXTEXT), x = left, i = 0;
        const char *f = form;

        for (short n = 0; f[n]; n++)
            if (f[n] == '_' && i++ <= at)
                x = left + (n + (i <= at)) * 8;
        m_tree(1, 0, 30, 30);
        m_box(x, 30 + middle(24, high()) - 2, 1, high() + 4, 1, 7, 3);
        if (!same())
            return 0;
        m_box(x, 30 + middle(24, high()) - 2, 1, high() + 4, 1, 7, 3);
    }
    return edit(0, at, 3) == at && same();
}

static int editing(void)
{
    static char a[13], b[8], c[7];
    int ok;

    a[0] = b[0] = c[0] = 0;
    ok = typing(a, "File: ________.___", "FFFFFFFFFFF", 12, "readme.txt", "README  TXT", 11);
    ok &= typing(a, "File: ________.___", "FFFFFFFFFFF", 12, "x\b\b\b1", "README  1", 9);
    ok &= typing(b, "__/__/__", "999999", 7, "12a3456", "123456", 6);
    ok &= typing(b, "__/__/__", "999999", 7, "7<<#<<<<<<<<9", "912346", 1);
    b[0] = '@';
    ok &= typing(b, "__/__/__", "999999", 7, "1>>2<\b", "2", 0);
    ok &= typing(c, "<______>", "AaNnXX", 7, "a1B-c1d?z", "ABC1d?", 6);
    ok &= typing(c, "<______>", "X", 7, "\033o k", "o k", 3);
    return ok;
}

static int states(void)
{
    random_tree();
    tree[0].state = 0;
    tree[0].type = G_BOX;
    tree[0].x = tree[0].y = 20;
    tree[0].head = tree[0].tail = -1;
    start_from_noise();
    clip[0] = clip[1] = 10;
    clip[2] = clip[3] = 99;
    aes_set(0, 0, 0, 10, 10, 90);
    aes_set(5, 90, SELECTED, 0, 0, 0);
    aes_from[0] = tree;
    if (aes(47) != 1 || tree[0].state != SELECTED || !same())
        return 0;
    aes_set(0, 0, 0, 10, 10, 90);
    aes_set(5, 90, CROSSED, 1, 0, 0);
    if (aes(47) != 1 || tree[0].state != CROSSED)
        return 0;
    m_tree(0, 0, 20, 20);
    return same();
}

/* The menu bar with titles in any state.  The first one is replaced by the logo. */
static int bar(void)
{
    extern const u16 logo_small[2][9], logo_tall[2][16];
    static const char *const words[] = { " Desk ", " File ", " View it " };
    const u16 *logo = rez == 2 ? logo_tall[0] : logo_small[0];
    short lines = rez == 2 ? 16 : 9, w = screen_w[rez], h = high();
    int ok = 1;

    for (u16 k = 0; k < 12; k++) {
        short x = 16;

        for (short i = 0; i < 7; i++) {
            tree[i].next = tree[i].head = tree[i].tail = -1;
            tree[i].type = i < 3 ? G_IBOX : G_TITLE;
            tree[i].flags = tree[i].state = 0;
            tree[i].spec = i < 3 ? 0 : (long)words[i - 3];
            tree[i].x = i == 2 ? 16 : 0;
            tree[i].y = 0;
            tree[i].w = w;
            tree[i].h = h + 3;
        }
        for (short i = 3; i < 6; i++) {
            tree[i].x = x - 16;
            tree[i].w = count(words[i - 3]) * 8;
            tree[i].state = rnd() & (i == 3 ? SELECTED : SELECTED | DISABLED);
            x += tree[i].w;
        }
        aes_from[0] = tree;
        for (short i = 1; i < 7; i++) {     /* 0: bar 1, screen 6; 1: titles 2 */
            aes_in[0] = i == 1 || i == 6 ? 0 : i == 2 ? 1 : 2;
            aes_in[1] = i;
            aes(40);
        }
        start_from_noise();
        clip[0] = clip[1] = 0;
        clip[2] = w - 1;
        clip[3] = h + 2;
        m_box(0, 0, w, h + 2, 0, 7, 1);
        m_box(0, h + 2, w, 1, 1, 7, 1);
        clip[3] = h + 1;
        x = 16 + 24 - 8;
        if (tree[3].state)
            m_box(16, 0, 48, h + 2, rez == 2 ? 1 : rez ? 2 : 4, 7, 1);
        else
            m_bits(x, 1, 16, lines, logo, 1, 0, 0, rez == 2 ? 1 : rez ? 2 : 4);
        m_bits(x, 1, 16, lines, logo + lines, 1, 0, 0, 0);
        m_object(&tree[4], 16 + tree[4].x, 0);
        m_object(&tree[5], 16 + tree[5].x, 0);
        aes_in[0] = 1;
        aes_from[0] = tree;
        ok &= aes(30) == 1 && same();
    }
    aes_in[0] = 0;
    aes(30);
    return ok;
}

static void prepare(void)
{
    for (u16 i = 0; i < 400; i++)
        noise_bits[i] = rnd();
    for (u16 at = 0, to = 0; at < 24 * 3; at++)
        for (u16 p = 0; p < planes; p++, to++) {
            icon_bits[0][to] = rnd() & noise_bits[50 + at];
            icon_bits[1][to] = rnd() & noise_bits[90 + at];
        }
    user.draw = draw_user;
    user.parameter = 0x12345678;
    for (u16 i = 0; i < 10; i++)
        in2[i] = 1;
    in2[10] = 2;
    {
        static void *const block[5] = { control2, in2, points2, out2, points_out2 };
        register long d0 __asm__("d0");
        register const void *d1 __asm__("d1");

        CALL(100, 0, 11);
        in2[0] = 0;
        CALL(104, 0, 1);
    }
}

/* Called in supervisor mode, with nothing else on the screen. */
void test_objects(void)
{
    u32 screen = REG32(0x44E);
    u8 shift = REG8(0x44C);
    u16 passed[6] = { 0 };
    static u16 drawn[14];
    static const char *const names[14] = {
        "G_BOX", "G_TEXT", "G_BOXTEXT", "G_IMAGE", "G_USERDEF", "G_IBOX", "G_BUTTON", "G_BOXCHAR",
        "G_STRING", "G_FTEXT", "G_FBOXTEXT", "G_ICON", "G_TITLE", "G_CICON"
    };

#ifndef PROGRAM
#define ALL 3
    for (rez = 0; rez < 3; rez++) {
        planes = 4 >> rez;
        REG32(0x44E) = DRAWN;
        REG8(0x44C) = rez;
#else               /* on the screen, in the resolution the program was started in */
#define ALL 1
    (void)screen;
    {
        rez = shift;
        planes = 4 >> rez;
#endif
        aes(10);
        graf_mouse(256);
        prepare();
        for (u16 i = 0; i < 14; i++)
            drawn[i] += alone(G_BOX + i, 20);
        passed[0] += drawing(80);
        passed[4] += edges();
        passed[5] += bar();
        passed[1] += family();
        field = G_FTEXT;                    /* nothing but the cursor itself removes it */
        passed[2] += editing();
        field = G_FBOXTEXT;
        passed[2] += editing();
        passed[3] += states();
        {
            static void *const block[5] = { control2, in2, points2, out2, points_out2 };
            register long d0 __asm__("d0");
            register const void *d1 __asm__("d1");

            CALL(101, 0, 0);
        }
        aes(19);
#ifndef PROGRAM
        aes_end(0);
        aes_init();                         /* its workstation knows only one format */
        {
            extern void vdi_init(void);

            vdi_init();
        }
        REG32(0x44E) = screen;
        REG8(0x44C) = shift;
#else
        graf_mouse(257);
#endif
    }
    for (u16 i = 0; i < 14; i++)
        check(names[i], drawn[i] == ALL);
    check("objc_draw objc_find", passed[0] == ALL);
    check("outermost lines", passed[4] == ALL);
    check("menu_bar, all pixels", passed[5] == ALL);
    check("objc_add _delete _order", passed[1] == ALL);
    check("objc_edit", passed[2] == 2 * ALL);
    check("objc_change", passed[ALL] == ALL);
}

/* ---------------------------------------------------------- resource files --- */

static void *address(short type, short number)
{
    aes_in[0] = type;
    aes_in[1] = number;
    aes_to[0] = 0;
    return aes(112) == 1 ? aes_to[0] : 0;
}

static short load(const char *name)
{
    aes_from[0] = (void *)name;
    return aes(110);
}

static int placed(const struct object *o, short x, short y, short w, short h)
{
    return o->x == x && o->y == y && o->w == w && o->h == h;
}

/* Bit x, y of a picture that is 32 wide */
static u16 bit(const u16 *data, u16 x, u16 y)
{
    return data[(y << 1) + (x >> 4)] >> (15 - (x & 15)) & 1;
}

/* The color icon of tools/testdisk.py: pixel x, y is x + y, or its opposite when selected */
static int colors_right(const struct color_icon *c, u16 now, int selected)
{
    const u16 *data = selected ? c->selected_data : c->data;

    for (u16 y = 0; y < 16; y++)
        for (u16 x = 0; x < 32; x++) {
            u16 color = 0, at = (y << 1) + (x >> 4), want = selected ? 15 - ((x + y) & 15) : (x + y) & 15;

            for (u16 p = 0; p < 4; p++)
                color |= (data[now ? at * 4 + p : at + p * 32] >> (15 - (x & 15)) & 1) << p;
            if (color != want || !bit(selected ? c->selected_mask : c->mask, x, y))
                return 0;
        }
    return 1;
}

/* Called from user mode; the file comes from tools/testdisk.py. */
void test_resources(void)
{
#ifndef PROGRAM
    static const char name[] = "A:\\FOLDER\\TEST.RSC";
    static const char *const others[] = { "A:\\FOLDER\\NOTHERE.RSC", "A:\\CHILD.PRG", "A:\\NOPRG.PRG", "A:\\SMALL.TXT" };
#else               /* beside the program */
    static const char name[] = "TEST.RSC";
    static const char *const others[] = { "NOTHERE.RSC", "CHILD.PRG", "NOPRG.PRG", "README.TXT" };
#endif
    static struct object other[2];
    long before = Malloc(-1L);
    u16 now = Getrez(), high = now == 2 ? 16 : 8;
    struct object *o, *t;
    int ok;

    aes(10);
    ok = load(others[0]) == 0 && load(others[1]) == 0 && load(others[2]) == 0 && load(others[3]) == 0 &&
         address(0, 0) == 0;
    check("rsrc_load of something else", ok && Malloc(-1L) == before && aes(111) == 0);
    check("rsrc_load", load(name) == 1);
    t = address(0, 0);
    o = address(1, 0);
    check("rsrc_gaddr trees", t && t == o && address(0, 1) == o + 5 && (struct object *)address(1, 5) == o + 5);
    check("letters to pixels", placed(o, 16, high, 640 >> !now, 10 * high) && placed(o + 1, 8 + 3, 2 * high - 4, 80, high + 1) &&
          placed(o + 2, 0, 0, 7, high));
    {
        const struct text_info *i = (const struct text_info *)o[1].spec;

        check("rsrc_gaddr texts", i == address(2, 0) && is(i->text, "12") && is(i->template, "No. ____") && is(i->valid, "9") &&
              i->text_length == 5 && i->template_length == 9 && *(char **)address(8, 0) == i->text &&
              *(char **)address(9, 0) == i->template && *(char **)address(10, 0) == i->valid &&
              is((char *)o[2].spec, "A button") && address(7, 2) == &o[2].spec);
    }
    {
        const struct icon_block *i = (const struct icon_block *)o[3].spec;
        const struct bit_block *b = (const struct bit_block *)o[4].spec;

        ok = i == address(3, 0) && i->w == 32 && i->h == 16 && is(i->text, "OLD") && *(void **)address(11, 0) == i->mask &&
             *(void **)address(12, 0) == i->data && *(char **)address(13, 0) == i->text && b == address(4, 0) &&
             b->bytes == 4 && b->h == 16 && *(void **)address(14, 0) == b->data && address(6, 0) == b &&
             *(void **)address(16, 0) == b;
        for (u16 y = 0; y < 16; y++)
            for (u16 x = 0; x < 32; x++)
                ok &= bit(i->mask, x, y) == (x >= y) && bit(i->data, x, y) == (x == y) && bit(b->data, x, y) == (x + y == 20);
        check("rsrc_gaddr icons, images", ok);
    }
    {
        const struct color_icon_block *b = (const struct color_icon_block *)o[5].spec;
        const struct color_icon *c = b->colors;

        check("color icons", o[5].type == G_CICON && b->mono.w == 32 && b->mono.h == 16 && is(b->mono.text, "TEST") &&
              b->mono.text_y == 16 && c && c->planes == 4 && !c->next && colors_right(c, now == 0, 0) &&
              colors_right(c, now == 0, 1));
    }
    {
        char *other = (char *)"Another";

        ok = is(address(5, 0), "A free string") && is(address(5, 1), "The second");
        aes_in[0] = 5;
        aes_in[1] = 1;
        aes_from[0] = other;
        ok &= aes(113) == 1 && address(5, 1) == other && *(char **)address(15, 1) == other;
        check("rsrc_saddr, free strings", ok && address(17, 0) == 0);
    }
    other[1].x = 0xFE03;
    other[1].y = 0x0102;
    other[1].w = 80;
    other[1].h = 25;
    aes_in[0] = 1;
    aes_from[0] = other;
    check("rsrc_obfix", aes(114) == 1 && placed(other + 1, 22, 2 * high + 1, 640 >> !now, 25 * high));
    ok = aes(111) == 1 && Malloc(-1L) == before && address(0, 0) == 0 && aes(111) == 0;
    check("rsrc_free", ok);
    aes(19);
}
