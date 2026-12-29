/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS - AES: objects.
 *
 * Rectangles, and text that is all visible, go straight to the Blitter routines, which are
 * under the VDI.  The rest is drawn by the VDI's own routines, called without a trap.
 *
 * Written from the published AES documentation.  The look is NobuOS's own where that
 * leaves room: buttons and lines of text that are selected get one solid color.
 */
#include "boot.h"
#include "../programs/vdi.h"
#include "../programs/objects.h"
#include "aes.h"

extern void vdi_direct(void *const *block);
extern long call_user(long (*code)(struct draw_block *), struct draw_block *block);
extern const u8 pen_colors[3][16];
extern const u8 font6x6[];                  /* characters 32 to 127, six bytes each */

extern short aes_clip[4];                   /* corners */
#define CLIP_X  aes_clip[0]
#define CLIP_Y  aes_clip[1]
#define CLIP_X2 aes_clip[2]
#define CLIP_Y2 aes_clip[3]
static u16 text_pen, mode_now;              /* what the workstation is set to */

/* The calls of vdi.h, on the shorter way */
static void draw(short opcode, short points, short words)
{
    static void *const block[5] = { contrl, intin, ptsin, intout, ptsout };

    contrl[0] = opcode;
    contrl[1] = points;
    contrl[3] = words;
    vdi_direct(block);
}

static void set(short opcode, short value)
{
    intin[0] = value;
    draw(opcode, 0, 1);
}

/* short open_station(void): the AES's own workstation.  -> its handle */
short open_station(void)
{
    short handle = open_vdi(100);

    intin[0] = 0;
    intin[1] = 5;                           /* text begins at its upper left corner */
    draw(39, 0, 2);
    set(22, 1);
    set(32, 1);
    text_pen = 1;
    mode_now = REPLACE;
    return handle;
}

/* The height of a letter */
u16 line_height(void)
{
    return REG8(0x44C) == 2 ? 16 : 8;
}

/* The pen for what is active or selected */
u16 accent_pen(void)
{
    return REG8(0x44C) == 2 ? 1 : REG8(0x44C) ? 2 : 4;
}

/* The hardware color of a pen */
static u16 color(u16 pen)
{
    return pen_colors[REG8(0x44C)][pen & 15];
}

/* ---------------------------------------------------------------- drawing --- */

static void mode(u16 m)
{
    if (m != mode_now)
        set(32, mode_now = m);
}

/* Draw only inside this rectangle from now on. */
void set_clip(short x, short y, short w, short h)
{
    static const short last[3][2] = { { 319, 199 }, { 639, 199 }, { 639, 399 } };
    const short *s = last[REG8(0x44C)];

    CLIP_X = x < 0 ? 0 : x;
    CLIP_Y = y < 0 ? 0 : y;
    CLIP_X2 = x + w - 1 > s[0] ? s[0] : x + w - 1;
    CLIP_Y2 = y + h - 1 > s[1] ? s[1] : y + h - 1;
    if (CLIP_X2 < CLIP_X || CLIP_Y2 < CLIP_Y)
        return;
    corners(CLIP_X, CLIP_Y, CLIP_X2, CLIP_Y2);
    intin[0] = 1;
    draw(129, 2, 1);
}

static int visible(short x, short y, short w, short h)
{
    return w > 0 && h > 0 && x <= CLIP_X2 && y <= CLIP_Y2 && x + w > CLIP_X && y + h > CLIP_Y;
}

/* A frame of some thickness inside a rectangle */
static void frame(short x, short y, short w, short h, short thick, u16 pen)
{
    if (2 * thick >= w || 2 * thick >= h) {
        aes_rect(x, y, w, h, pen, SOLID, REPLACE);
        return;
    }
    aes_rect(x, y, w, thick, pen, SOLID, REPLACE);
    aes_rect(x, y + h - thick, w, thick, pen, SOLID, REPLACE);
    aes_rect(x, y + thick, thick, h - 2 * thick, pen, SOLID, REPLACE);
    aes_rect(x + w - thick, y + thick, thick, h - 2 * thick, pen, SOLID, REPLACE);
}

/* A picture with one plane, in one color, from pixel sx, sy of it on */
void one_color(short x, short y, short w, short h, const u16 *data, short words, short sx, short sy, u16 pen)
{
    static struct raster from, screen;

    if (!visible(x, y, w, h))
        return;
    from.address = (void *)data;
    from.words = words;
    from.planes = 1;
    set_raster(7, &from);
    set_raster(9, &screen);
    corners(sx, sy, sx + w - 1, sy + h - 1);
    ptsin[4] = x;
    ptsin[5] = y;
    ptsin[6] = x + w - 1;
    ptsin[7] = y + h - 1;
    intin[0] = OVER;
    intin[1] = pen;
    intin[2] = 0;
    draw(121, 4, 3);
}

/* void screen_copy(...): save a part of the screen, or put it back.  x and w are multiples
   of 16. */
void screen_copy(u16 *room, short x, short y, short w, short h, int back)
{
    static struct raster screen, memory;

    memory.address = room;
    memory.words = w >> 4;
    memory.planes = 4 >> REG8(0x44C);
    set_clip(0, 0, 640, 400);
    set_raster(7, back ? &memory : &screen);
    set_raster(9, back ? &screen : &memory);
    corners(back ? 0 : x, back ? 0 : y, (back ? 0 : x) + w - 1, (back ? 0 : y) + h - 1);
    ptsin[4] = back ? x : 0;
    ptsin[5] = back ? y : 0;
    ptsin[6] = ptsin[4] + w - 1;
    ptsin[7] = ptsin[5] + h - 1;
    intin[0] = 3;
    draw(109, 4, 1);
}

/* void screen_move(...): a part of the screen goes to another place on it. */
void screen_move(short x, short y, short w, short h, short to_x, short to_y)
{
    static struct raster screen;

    set_clip(0, 0, 640, 400);
    set_raster(7, &screen);
    set_raster(9, &screen);
    corners(x, y, x + w - 1, y + h - 1);
    ptsin[4] = to_x;
    ptsin[5] = to_y;
    ptsin[6] = to_x + w - 1;
    ptsin[7] = to_y + h - 1;
    intin[0] = 3;
    draw(109, 4, 1);
}

/* short text_length(...) */
short text_length(const char *s)
{
    short n = 0;

    while (s[n])
        n++;
    return n;
}

/* Letters of the system font; an opaque text gets a white background. */
void draw_letters(short x, short y, const char *s, short n, u16 pen, u16 how)
{
    if (n > 128)
        n = 128;
    if (!visible(x, y, n * 8, line_height()))
        return;
    if (n <= 80 && x >= CLIP_X && y >= CLIP_Y && x + n * 8 - 1 <= CLIP_X2 && y + (short)line_height() - 1 <= CLIP_Y2) {
        struct text t = { x, y, color(pen), how, s, n, 0 };

        blit_text(&t);
        return;
    }
    for (short i = 0; i < n; i++)
        intin[i] = (u8)s[i];
    if (pen != text_pen) {
        short first = intin[0];

        set(22, text_pen = pen);
        intin[0] = first;
    }
    if (how != mode_now) {
        short first = intin[0];

        mode(how);
        intin[0] = first;
    }
    ptsin[0] = x;
    ptsin[1] = y;
    draw(8, 1, n);
}

/* The size of the small letters: 6 x 6, or 8 x 8 in high resolution */
static u16 small_size(void)
{
    return REG8(0x44C) == 2 ? 8 : 6;
}

/* Put n small letters side by side: `size` lines of 32 words */
extern void small_build(u16 *room, const char *s, short n, const u8 *font, u16 size);

/* Small letters: put together in memory, then copied at once */
static void small_letters(short x, short y, const char *s, short n, u16 pen, u16 how)
{
    static u16 room[8 * 32];
    u16 size = small_size();
    const u8 *font = size == 8 ? font8x8 : font6x6;

    if (n > 62)
        n = 62;
    if (!visible(x, y, n * size, size))
        return;
    small_build(room, s, n, font, size);
    if (how == REPLACE)
        aes_rect(x, y, n * size, size, 0, SOLID, REPLACE);
    one_color(x, y, n * size, size, room, 32, 0, 0, pen);
}

/* ----------------------------------------------------------------- objects --- */

/* What a template and the text for it make together: every _ takes one letter. */
static short merge(const struct text_info *t, char *to, short room)
{
    const char *text = t->text, *form = t->template;
    short n = 0;

    if (*text == '@')
        text = "";
    for (; form[n] && n < room; n++)
        to[n] = form[n] == '_' && *text ? *text++ : form[n];
    return n;
}

static void text_object(const struct text_info *t, short x, short y, short w, short h, u16 formatted, short thick)
{
    static char merged[128];
    const char *s = t->text;
    short n, wide, size = t->font == 5 ? small_size() : 8, high = t->font == 5 ? small_size() : line_height();
    u16 pen = t->colors >> 8 & 15, how = t->colors & 0x80 ? REPLACE : OVER;

    if (formatted) {
        n = merge(t, merged, sizeof merged);
        s = merged;
    } else {
        n = text_length(s);
    }
    wide = n * size;
    if (thick < 0)
        thick = 0;
    if (t->justify == 0)
        x += thick;
    else if (t->justify == 1)
        x += w - wide - thick;
    else
        x += (w - wide) >> 1;
    y += (h - high) >> 1;
    if (t->font == 5)
        small_letters(x, y, s, n, pen, how);
    else
        draw_letters(x, y, s, n, pen, how);
}

static void icon_text(const struct icon_block *i, short x, short y, u16 ink, u16 paper)
{
    short n = i->text ? text_length(i->text) : 0;
    char letter = i->letter;

    if (n && i->text_w) {
        aes_rect(x + i->text_x, y + i->text_y, i->text_w, i->text_h, paper, SOLID, REPLACE);
        small_letters(x + i->text_x + ((i->text_w - n * small_size()) >> 1),
                      y + i->text_y + ((i->text_h - (short)small_size()) >> 1), i->text, n, ink, OVER);
    }
    if (letter)
        small_letters(x + i->x + i->letter_x, y + i->y + i->letter_y, &letter, 1, ink, OVER);
}

static void icon(const struct icon_block *i, short x, short y, u16 state)
{
    u16 ink = i->letter >> 12, paper = i->letter >> 8 & 15;

    if (state & SELECTED) {
        u16 other = ink;

        ink = paper;
        paper = other;
    }
    one_color(x + i->x, y + i->y, i->w, i->h, i->mask, i->w >> 4, 0, 0, paper);
    one_color(x + i->x, y + i->y, i->w, i->h, i->data, i->w >> 4, 0, 0, ink);
    icon_text(i, x, y, ink, paper);
}

static void color_icon(const struct color_icon_block *b, short x, short y, u16 state)
{
    static const u8 planes[] = { 4, 2, 1 };
    static struct raster from, screen;
    const struct icon_block *i = &b->mono;
    const struct color_icon *c = b->colors;
    const u16 *data, *mask;
    short left = x + i->x, top = y + i->y, words = i->w >> 4;

    while (c && c->planes != planes[REG8(0x44C)])
        c = c->next;
    if (!c) {
        icon(i, x, y, state);
        return;
    }
    data = c->data;
    mask = c->mask;
    if (state & SELECTED && c->selected_data) {
        data = c->selected_data;
        mask = c->selected_mask;
    }
    if (visible(left, top, i->w, i->h)) {
        one_color(left, top, i->w, i->h, mask, words, 0, 0, 0);
        from.address = (void *)data;
        from.words = words;
        from.planes = c->planes;
        set_raster(7, &from);
        set_raster(9, &screen);
        corners(0, 0, i->w - 1, i->h - 1);
        ptsin[4] = left;
        ptsin[5] = top;
        ptsin[6] = left + i->w - 1;
        ptsin[7] = top + i->h - 1;
        intin[0] = 7;                       /* the mask has made room: or */
        draw(109, 4, 1);
        if (state & SELECTED && !c->selected_data) {
            /* darker: every second pixel of the shape, a line at a time */
            static u16 half[16];

            for (short row = 0; row < i->h; row++) {
                const u16 *m = mask + row * words;

                for (short k = 0; k < words && k < 16; k++)
                    half[k] = m[k] & ((top + row + left) & 1 ? 0x5555 : 0xAAAA);
                one_color(left, top + row, i->w, 1, half, words, 0, 0, 1);
            }
        }
    }
    icon_text(i, x, y, state & SELECTED ? 0 : 1, state & SELECTED ? accent_pen() : 0);
}

/* One object at x, y */
static void object(struct object *tree, short number, short x, short y)
{
    static const u16 tick[8] = { 0x0100, 0x0300, 0x0600, 0x8C00, 0xD800, 0x7000, 0x2000, 0 };
    struct object *o = &tree[number];
    long spec = o->flags & INDIRECT ? *(long *)o->spec : o->spec;
    const struct text_info *t = (const struct text_info *)spec;
    u16 type = o->type & 0xFF, state = o->state, colors = spec, ink = 1, lit = 0;
    short w = o->w, h = o->h, thick = 0, out, high = line_height();
    char letter;

    if (type == G_BOX || type == G_IBOX || type == G_BOXCHAR) {
        thick = (signed char)(spec >> 16);
    } else if (type == G_BOXTEXT || type == G_FBOXTEXT) {
        thick = (signed char)t->thickness;
        colors = t->colors;
    } else if (type == G_BUTTON) {
        thick = -1 - ((o->flags & EXIT) != 0) - ((o->flags & DEFAULT) != 0);
        colors = COLORS(1, 1, 0, 0, 0);
    }
    out = thick < 0 ? -thick : 0;
    if (type == G_BOX || type == G_IBOX) {  /* all others may reach outside their box */
        short edge = 3 + out, more = thick < 0 ? out : thick;

        if (!visible(x - edge, y - edge, w + 2 * edge + 2 * more, h + 2 * edge + 2 * more))
            return;
    }

    if (state & OUTLINED) {
        frame(x - 3, y - 3, w + 6, h + 6, 1, 1);
        frame(x - 2, y - 2, w + 4, h + 4, 2, 0);
    }
    if (state & SELECTED && (type == G_BUTTON || type == G_STRING || type == G_TITLE)) {
        lit = 1;
        ink = 0;
    }

    switch (type) {
    case G_BOX:
    case G_BOXCHAR:
    case G_BOXTEXT:
    case G_FBOXTEXT:
    case G_BUTTON:
        if (lit)
            aes_rect(x, y, w, h, accent_pen(), SOLID, REPLACE);
        else
            aes_rect(x, y, w, h, colors & 15, colors >> 4 & 7, REPLACE);
        /* fall through */
    case G_IBOX:
        if (thick > 0)
            frame(x, y, w, h, thick, colors >> 12);
        else if (thick < 0)
            frame(x - out, y - out, w + 2 * out, h + 2 * out, out, colors >> 12);
        if (state & SHADOWED && thick) {
            short s = 2 * (thick < 0 ? out : thick);

            aes_rect(x + w + out, y - out + s, s, h + 2 * out, colors >> 12, SOLID, REPLACE);
            aes_rect(x - out + s, y + h + out, w + 2 * out - s, s, colors >> 12, SOLID, REPLACE);
        }
        break;
    case G_STRING:
    case G_TITLE:
        if (lit)
            aes_rect(x, y, w, h, accent_pen(), SOLID, REPLACE);
        break;
    }

    switch (type) {
    case G_TEXT:
    case G_BOXTEXT:
        text_object(t, x, y, w, h, 0, thick);
        break;
    case G_FTEXT:
    case G_FBOXTEXT:
        text_object(t, x, y, w, h, 1, thick);
        break;
    case G_BOXCHAR:
        letter = spec >> 24;
        if (letter)
            draw_letters(x + ((w - 8) >> 1), y + ((h - high) >> 1), &letter, 1, colors >> 8 & 15, OVER);
        break;
    case G_BUTTON: {
        short n = text_length((const char *)spec);

        draw_letters(x + ((w - n * 8) >> 1), y + ((h - high) >> 1), (const char *)spec, n, ink, OVER);
        break;
    }
    case G_STRING:
    case G_TITLE:
        draw_letters(x, y + ((h - high) >> 1), (const char *)spec, text_length((const char *)spec), ink, OVER);
        break;
    case G_IMAGE: {
        const struct bit_block *b = (const struct bit_block *)spec;

        one_color(x, y, b->bytes * 8, b->h, b->data, b->bytes >> 1, b->x, b->y, b->color);
        break;
    }
    case G_ICON:
        icon((const struct icon_block *)spec, x, y, state);
        state &= ~SELECTED;
        break;
    case G_CICON:
        color_icon((const struct color_icon_block *)spec, x, y, state);
        state &= ~SELECTED;
        break;
    case G_USERDEF: {
        const struct user_block *u = (const struct user_block *)spec;
        struct draw_block b;

        b.tree = tree;
        b.object = number;
        b.before = b.now = state;
        b.x = x;
        b.y = y;
        b.w = w;
        b.h = h;
        b.clip_x = CLIP_X;
        b.clip_y = CLIP_Y;
        b.clip_w = CLIP_X2 - CLIP_X + 1;
        b.clip_h = CLIP_Y2 - CLIP_Y + 1;
        b.parameter = u->parameter;
        state = call_user(u->draw, &b);
        break;
    }
    }

    if (state & CHECKED)
        one_color(x + 2, y + ((h - 8) >> 1), 12, 8, tick, 1, 0, 0, ink);
    if (state & CROSSED) {
        mode(OVER);
        corners(x, y, x + w - 1, y + h - 1);
        draw(6, 2, 0);
        corners(x, y + h - 1, x + w - 1, y);
        draw(6, 2, 0);
    }
    if (state & DISABLED)
        aes_rect(x, y, w, h, 0, HALF, OVER);
    if (state & SELECTED && !lit) {
        short in = thick > 0 ? thick : 0;

        aes_rect(x + in, y + in, w - 2 * in, h - 2 * in, 1, SOLID, INVERT);
    }
}

/* The parent of an object, -1 for the root.  Children form a ring through it. */
static short parent_of(const struct object *tree, short number)
{
    short next = number;

    if (!number)
        return -1;
    do {
        number = next;
        next = tree[number].next;
        if (next < 0)
            return -1;
    } while (tree[next].tail != number);
    return next;
}

/* void objc_offset(...): where an object is on the screen */
void objc_offset(const struct object *tree, short number, short *x, short *y)
{
    *x = *y = 0;
    while (number >= 0) {
        *x += tree[number].x;
        *y += tree[number].y;
        number = parent_of(tree, number);
    }
}

/* void objc_draw(...): an object and its children, `depth` levels down, inside the
   rectangle that set_clip was given */
void objc_draw(struct object *tree, short start, short depth)
{
    short number = start, level = 0, x, y;

    if (CLIP_X2 < CLIP_X || CLIP_Y2 < CLIP_Y)
        return;
    objc_offset(tree, start, &x, &y);
    aes_hide();
    for (;;) {
        const struct object *o = &tree[number];

        if (!(o->flags & HIDETREE)) {
            object(tree, number, x, y);
            if (o->head >= 0 && level < depth) {
                number = o->head;
                level++;
                x += tree[number].x;
                y += tree[number].y;
                continue;
            }
        }
        for (;;) {
            short next = tree[number].next;

            if (number == start || next < 0) {
                aes_show(1);
                return;
            }
            x -= tree[number].x;
            y -= tree[number].y;
            if (tree[next].tail == number) {        /* back to the parent */
                number = next;
                level--;
                continue;
            }
            number = next;
            x += tree[number].x;
            y += tree[number].y;
            break;
        }
    }
}

/* short objc_find(...): the uppermost object at a place, `depth` levels down; -1 if there
   is none */
short objc_find(const struct object *tree, short start, short depth, short at_x, short at_y)
{
    short x, y, found = start;

    objc_offset(tree, start, &x, &y);
#define HIT(n) (!(tree[n].flags & HIDETREE) && at_x >= x && at_x < x + tree[n].w && at_y >= y && at_y < y + tree[n].h)
    if (!HIT(start))
        return -1;
    for (; depth > 0 && tree[found].head >= 0; depth--) {
        short hit = -1, last = tree[found].tail;

        for (short n = tree[found].head; n >= 0; n = tree[n].next) {
            x += tree[n].x;
            y += tree[n].y;
            if (HIT(n))
                hit = n;                    /* later ones lie above */
            x -= tree[n].x;
            y -= tree[n].y;
            if (n == last)
                break;
        }
        if (hit < 0)
            break;
        found = hit;
        x += tree[hit].x;
        y += tree[hit].y;
    }
    return found;
}

/* ---------------------------------------------------------------- changing --- */

/* short objc_add(...): make an object the last child of another. */
short objc_add(struct object *tree, short parent, short child)
{
    if (parent < 0 || child < 0)
        return 0;
    tree[child].next = parent;
    if (tree[parent].tail < 0)
        tree[parent].head = child;
    else
        tree[tree[parent].tail].next = child;
    tree[parent].tail = child;
    return 1;
}

/* short objc_delete(...): take an object out of its tree. */
short objc_delete(struct object *tree, short number)
{
    short parent = parent_of(tree, number), before;

    if (parent < 0)
        return 0;
    if (tree[parent].head == number) {
        if (tree[parent].tail == number)
            tree[parent].head = tree[parent].tail = -1;
        else
            tree[parent].head = tree[number].next;
        return 1;
    }
    for (before = tree[parent].head; tree[before].next != number; before = tree[before].next)
        ;
    tree[before].next = tree[number].next;
    if (tree[parent].tail == number)
        tree[parent].tail = before;
    return 1;
}

/* short objc_order(...): give it another place among its siblings: 0 is the lowest, -1 the
   uppermost. */
short objc_order(struct object *tree, short number, short place)
{
    short parent = parent_of(tree, number), before;

    if (parent < 0)
        return 0;
    objc_delete(tree, number);
    if (tree[parent].head < 0 || place < 0)
        return objc_add(tree, parent, number);
    if (!place) {
        tree[number].next = tree[parent].head;
        tree[parent].head = number;
        return 1;
    }
    for (before = tree[parent].head; --place && before != tree[parent].tail; before = tree[before].next)
        ;
    if (before == tree[parent].tail)
        return objc_add(tree, parent, number);
    tree[number].next = tree[before].next;
    tree[before].next = number;
    return 1;
}

/* void objc_change(...): another state, drawn if wanted */
void objc_change(struct object *tree, short number, u16 state, short redraw)
{
    if (tree[number].state == state)
        return;
    tree[number].state = state;
    if (redraw)
        objc_draw(tree, number, 0);
}

/* ----------------------------------------------------------------- editing --- */

/* May this letter stand where `kind` says?  Changes it to a capital where it has to be. */
static int allowed(char kind, char *letter)
{
    char c = *letter, big = c >= 'a' && c <= 'z' ? c - 32 : c;
    int digit = c >= '0' && c <= '9', alpha = big >= 'A' && big <= 'Z', file;

    file = digit || alpha || (c && (c == '_' || c == '!' || c == '#' || c == '$' || c == '%' || c == '&' || c == '\'' ||
                                    c == '(' || c == ')' || c == '-' || c == '@' || c == '^' || c == '{' || c == '}' || c == '~'));
    switch (kind) {
    case '9':
        return digit;
    case 'a':
        return alpha || c == ' ';
    case 'n':
        return alpha || digit || c == ' ';
    case 'X':
        return 1;
    }
    *letter = big;
    switch (kind) {
    case 'A':
        return alpha || c == ' ';
    case 'N':
        return alpha || digit || c == ' ';
    case 'x':
        return 1;
    case 'f':
        return file;
    case 'F':
        return file || c == '?' || c == '*' || c == ':';
    case 'p':
        return file || c == '.' || c == '\\' || c == ':';
    case 'P':
        return file || c == '.' || c == '\\' || c == ':' || c == '?' || c == '*';
    }
    return 0;
}

/* Where letter `at` of the text stands in the template */
static short place_of(const struct text_info *t, short at)
{
    short n = 0, last = 0;

    for (; t->template[n]; n++)
        if (t->template[n] == '_') {
            if (!at--)
                return n;
            last = n + 1;
        }
    return last;
}

static void cursor(const struct object *tree, short number, short at)
{
    const struct object *o = &tree[number];
    const struct text_info *t = (const struct text_info *)(o->flags & INDIRECT ? *(long *)o->spec : o->spec);
    short x, y, size = t->font == 5 ? small_size() : 8, high = t->font == 5 ? small_size() : line_height();
    short n = text_length(t->template), thick = (o->type & 0xFF) == G_FBOXTEXT && (signed char)t->thickness > 0 ? t->thickness : 0;

    objc_offset(tree, number, &x, &y);
    if (t->justify == 0)
        x += thick;
    else if (t->justify == 1)
        x += o->w - n * size - thick;
    else
        x += (o->w - n * size) >> 1;
    x += place_of(t, at) * size;
    y += (o->h - high) >> 1;
    aes_hide();
    aes_rect(x, y - 2, 1, high + 4, 1, SOLID, INVERT);
    aes_show(1);
}

/*
 * short objc_edit(...): a key for a text that can be changed.  `at` is the letter before
 * which the cursor stands, and is moved.  kind 1 shows the cursor at the end, 2 takes a key,
 * 3 takes the cursor away.
 */
short objc_edit(struct object *tree, short number, u16 key, short *at, short kind)
{
    struct object *o = &tree[number];
    const struct text_info *t = (const struct text_info *)(o->flags & INDIRECT ? *(long *)o->spec : o->spec);
    char *s = t->text, letter = key;
    short n, room = 0, was = *at;

    if (*s == '@')
        *s = 0;
    for (n = 0; t->template[n]; n++)
        room += t->template[n] == '_';
    if (room > t->text_length - 1)
        room = t->text_length - 1;
    n = text_length(s);
    if (kind == 1) {
        *at = n;
        cursor(tree, number, n);
        return 1;
    }
    if (kind == 3) {
        cursor(tree, number, was);
        return 1;
    }
    if (kind != 2)
        return 1;

    cursor(tree, number, was);
    if (letter == 8 && was > 0) {
        for (short i = --*at; i < n; i++)
            s[i] = s[i + 1];
    } else if (letter == 127) {
        for (short i = was; i < n; i++)
            s[i] = s[i + 1];
    } else if (letter == 27) {
        *s = 0;
        *at = 0;
    } else if (key == 0x4B00) {
        if (was > 0)
            --*at;
    } else if (key == 0x4D00) {
        if (was < n)
            ++*at;
    } else if ((u8)letter >= 32) {
        short kinds = text_length(t->valid);
        char what = t->valid[was < kinds ? was : kinds - 1];

        if (was < room && allowed(what, &letter)) {
            if (n < room)
                n++;
            for (short i = n - 1; i > was; i--)
                s[i] = s[i - 1];
            s[was] = letter;
            s[n] = 0;
            ++*at;
        } else {
            /* a letter of the template, such as the dot of a file name: go on behind it */
            short p = place_of(t, was), rest = 0;

            while (t->template[p] && t->template[p] != letter)
                rest += t->template[p++] == '_';
            if (t->template[p] && was + rest <= room && was == n) {
                while (rest--)
                    s[(*at)++] = ' ';
                s[*at] = 0;
            }
        }
    }
    objc_draw(tree, number, 0);
    cursor(tree, number, *at);
    return 1;
}
