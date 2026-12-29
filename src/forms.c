/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS - AES: dialogs and alerts.
 *
 * While the AES itself asks something, only the program it asks for gets keys and clicks,
 * and no menu opens.
 *
 * GEM waits after every click to see whether it becomes a double click.  Here a button
 * reacts at once; only an object that makes a difference (TOUCHEXIT) waits.
 *
 * Written from the published AES documentation.
 */
#include "boot.h"
#include "../test/trap.h"
#include "../programs/objects.h"
#include "../programs/page.h"
#include "aes.h"

enum { UNDO = 0x6100, TAB = 0x0F09, UP = 0x4800, DOWN = 0x5000 };

extern const u32 alert_pictures[5][2][32];

static short width(void)  { return REG8(0x44C) ? 640 : 320; }
static short height(void) { return REG8(0x44C) == 2 ? 400 : 200; }

static const char *text_of(const struct object *o)
{
    return (const char *)(o->flags & INDIRECT ? *(long *)o->spec : o->spec);
}

/* ------------------------------------------------------------------- mouse --- */

/* int mouse_held(...): the next thing the mouse did, or where it is now.  Waits for an
   interrupt if nothing has changed.  -> is the left button down? */
int mouse_held(short *x, short *y)
{
    if (buttons_out == buttons_in && mouse_x[0] == *x && mouse_x[1] == *y)
        aes_rest();
    if (buttons_out != buttons_in) {
        const volatile struct button_event *e = EVENT_AT(buttons_out);

        seen = e->state;
        *x = e->x;
        *y = e->y;
        buttons_out = NEXT(buttons_out);
    } else {
        *x = mouse_x[0];
        *y = mouse_x[1];
    }
    return seen & 1;
}

/* void mouse_up(void): wait until the left button is up. */
void mouse_up(void)
{
    short x = 0, y = 0;

    while (seen & 1)
        mouse_held(&x, &y);
}

/* int second_click(void): does another click follow the one that has just come? */
int second_click(void)
{
    u32 end = REG32(0x4BA) + click_time();
    u16 was = seen & 1;
    short x = 0, y = 0;

    while ((long)(REG32(0x4BA) - end) < 0) {
        u16 at = buttons_out, down;

        down = mouse_held(&x, &y);
        if (at != buttons_out && down && !was)
            return 1;
        was = down;
    }
    return 0;
}

static int over(const struct object *tree, short number, short at_x, short at_y)
{
    short x, y;

    objc_offset(tree, number, &x, &y);
    return at_x >= x && at_y >= y && at_x < x + tree[number].w && at_y < y + tree[number].h;
}

/* A program may have seen the button without evnt_button: then the click is still noted. */
static void catch_up(void)
{
    if (!(seen & 1) && buttons & 1) {
        buttons_out = buttons_in;
        seen = buttons;
        clicker = 0;
    }
}

/* short graf_watchbox(...): one state while the mouse is over an object, another while it
   is not, until the button is up.  -> was it over it then? */
short graf_watchbox(struct object *tree, short number, u16 in, u16 out)
{
    short x = mouse_x[0], y = mouse_x[1], inside = 1;

    catch_up();
    objc_change(tree, number, in, 1);
    while (seen & 1) {
        mouse_held(&x, &y);
        inside = over(tree, number, x, y);
        objc_change(tree, number, inside ? in : out, 1);
    }
    return inside;
}

static void outline(short x, short y, short w, short h)
{
    aes_hide();
    set_clip(0, 0, 640, 400);
    aes_rect(x, y, w, 1, 1, SOLID, INVERT);
    aes_rect(x, y + h - 1, w, 1, 1, SOLID, INVERT);
    aes_rect(x, y + 1, 1, h - 2, 1, SOLID, INVERT);
    aes_rect(x + w - 1, y + 1, 1, h - 2, 1, SOLID, INVERT);
    aes_show(1);
}

/* void graf_rubberbox(...): an outline from x, y to the mouse, until the button is up */
void graf_rubberbox(short x, short y, short least_w, short least_h, short *w, short *h)
{
    short at_x = mouse_x[0], at_y = mouse_x[1], down;

    catch_up();
    *w = *h = 0;
    do {
        short to_w, to_h;

        down = mouse_held(&at_x, &at_y);
        to_w = at_x - x + 1 < least_w ? least_w : at_x - x + 1;
        to_h = at_y - y + 1 < least_h ? least_h : at_y - y + 1;
        if (to_w == *w && to_h == *h)
            continue;
        if (*w)
            outline(x, y, *w, *h);
        outline(x, y, *w = to_w, *h = to_h);
    } while (down);
    outline(x, y, *w, *h);
}

/* void graf_dragbox(...): an outline follows the mouse inside `bound`, until the button is up */
void graf_dragbox(short w, short h, short *x, short *y, const short bound[4])
{
    short at_x = mouse_x[0], at_y = mouse_x[1], from_x = at_x - *x, from_y = at_y - *y, down;

    catch_up();
    outline(*x, *y, w, h);
    do {
        short to_x, to_y;

        down = mouse_held(&at_x, &at_y);
        to_x = at_x - from_x;
        to_y = at_y - from_y;
        if (to_x > bound[0] + bound[2] - w)
            to_x = bound[0] + bound[2] - w;
        if (to_y > bound[1] + bound[3] - h)
            to_y = bound[1] + bound[3] - h;
        if (to_x < bound[0])
            to_x = bound[0];
        if (to_y < bound[1])
            to_y = bound[1];
        if (to_x == *x && to_y == *y)
            continue;
        outline(*x, *y, w, h);
        outline(*x = to_x, *y = to_y, w, h);
    } while (down);
    outline(*x, *y, w, h);
}

/* short graf_slidebox(...): the outline of an object follows the mouse inside its parent,
   sideways or (vertical) up and down.  -> where it is, from 0 to 1000 */
short graf_slidebox(const struct object *tree, short parent, short number, short vertical)
{
    const struct object *o = &tree[number];
    short px, py, x = mouse_x[0], y = mouse_x[1], from = vertical ? y : x;
    short begin = vertical ? o->y : o->x, now = begin, most, down;

    objc_offset(tree, parent, &px, &py);
    most = vertical ? tree[parent].h - o->h : tree[parent].w - o->w;
    if (most <= 0)
        return 0;
    catch_up();
    outline(px + (vertical ? o->x : now), py + (vertical ? now : o->y), o->w, o->h);
    do {
        short to;

        down = mouse_held(&x, &y);
        to = begin + (vertical ? y : x) - from;
        to = to < 0 ? 0 : to > most ? most : to;
        if (to != now || !down)
            outline(px + (vertical ? o->x : now), py + (vertical ? now : o->y), o->w, o->h);
        if (to != now && down)
            outline(px + (vertical ? o->x : to), py + (vertical ? to : o->y), o->w, o->h);
        now = to;
    } while (down);
    return divide((u32)(u16)now * 1000, most);
}

/* ------------------------------------------------------------------- parts --- */

static short type_of(const struct object *o) { return o->type & 0xFF; }

static int can_choose(const struct object *o)
{
    return o->flags & (SELECTABLE | TOUCHEXIT) && !(o->state & DISABLED);
}

/* Is it seen, with everything it is in? */
static int is_shown(const struct object *tree, short number)
{
    short last;

    while (number >= 0) {
        if (tree[number].flags & HIDETREE)
            return 0;
        if (!number)
            return 1;
        do {
            last = number;
            number = tree[number].next;
        } while (number >= 0 && tree[number].tail != last);
    }
    return 1;
}

static int can_edit(const struct object *tree, short n)
{
    return tree[n].flags & EDITABLE && !(tree[n].state & DISABLED) && is_shown(tree, n);
}

/* The next field in a direction, around the end; `from` if there is no other one */
static short next_field(const struct object *tree, short from, short step)
{
    short last = 0, n = from;

    while (!(tree[last].flags & LASTOB))
        last++;
    do {
        n += step;
        n = n < 0 ? last : n > last ? 0 : n;
    } while (n != from && !can_edit(tree, n));
    return n;
}

/* Set a radio button, and take the state from its neighbors. */
static void radio(struct object *tree, short number)
{
    short parent = number, last;

    do {
        last = parent;
        parent = tree[parent].next;
    } while (parent >= 0 && tree[parent].tail != last);
    objc_change(tree, number, tree[number].state | SELECTED, 1);
    if (parent < 0)
        return;
    for (short n = tree[parent].head; n != parent; n = tree[n].next)
        if (n != number && tree[n].flags & RBUTTON)
            objc_change(tree, n, tree[n].state & ~SELECTED, 1);
}

/* An object is chosen with a key: as if it had been clicked.  -> 0 if that ends it */
static short choose(struct object *tree, short number)
{
    struct object *o = &tree[number];

    if (o->flags & RBUTTON)
        radio(tree, number);
    else if (o->flags & SELECTABLE)
        objc_change(tree, number, o->state ^ SELECTED, 1);
    return !(o->flags & TOUCHEXIT || (o->flags & EXIT && o->state & SELECTED));
}

/* Same words, whatever the case, and without the spaces around them? */
static int says(const char *s, const char *word)
{
    while (*s == ' ')
        s++;
    for (; *word; s++, word++)
        if ((*s | 0x20) != (*word | 0x20))
            return 0;
    while (*s == ' ')
        s++;
    return !*s;
}

/* The button that means "leave everything as it is", or -1.  Dialogs do not mark it. */
static short cancel_of(const struct object *tree)
{
    static const char *const words[] = { "Cancel", "Abort", "No" };
    short only = -1, others = 0;

    for (short n = 0;; n++) {
        const struct object *o = &tree[n];

        if (o->flags & EXIT && can_choose(o) && is_shown(tree, n)) {
            if (type_of(o) == G_BUTTON)
                for (u16 i = 0; i < 3; i++)
                    if (says(text_of(o), words[i]))
                        return n;
            if (!(o->flags & DEFAULT)) {
                only = n;
                others++;
            }
        }
        if (o->flags & LASTOB)
            return others == 1 ? only : -1;
    }
}

/* The next button behind `from` that begins with a letter, or -1 */
static short button_for(const struct object *tree, short from, char letter)
{
    short n = from, last = 0;

    while (!(tree[last].flags & LASTOB))
        last++;
    for (short i = 0; i <= last; i++) {
        const char *s;

        n = n >= last ? 0 : n + 1;
        if (type_of(&tree[n]) != G_BUTTON || !can_choose(&tree[n]) || !is_shown(tree, n))
            continue;
        for (s = text_of(&tree[n]); *s == ' '; s++)
            ;
        if ((*s | 0x20) == letter)
            return n;
    }
    return -1;
}

/*
 * short form_keybd(...): what a key means in a dialog.  *next becomes the object to go on
 * with, *letter what is left for the field.  -> 0 if the dialog is over
 *
 * Return is the default button and Undo the one that cancels.  Tab and the arrows go
 * through the fields.  Alternate and a letter press the button that begins with it.
 */
short form_keybd(struct object *tree, short field, u16 key, short *next, u16 *letter)
{
    static const struct object *last_tree;
    static short last;
    short n = -1;
    char c = key;

    *letter = 0;
    *next = field;
    if (tree != last_tree) {
        last_tree = tree;
        last = 0;
    }
    if (c == 13) {
        for (n = 0; !(tree[n].flags & DEFAULT) || !can_choose(&tree[n]) || !is_shown(tree, n); n++)
            if (tree[n].flags & LASTOB)
                return 1;
        *next = n;
        objc_change(tree, n, tree[n].state | SELECTED, 1);
        return 0;
    }
    if (key == UNDO || (c == 27 && !field)) {
        n = cancel_of(tree);
    } else if (key == TAB || key == UP || key == DOWN) {
        if (field)
            *next = next_field(tree, field, key == UP || (key == TAB && shift_keys() & 3) ? -1 : 1);
        return 1;
    } else if ((!c || !field) && key >> 8 < 128) {
        char wanted = c ? c | 0x20 : keys_plain[key >> 8];

        if (wanted >= 'a' && wanted <= 'z')
            n = button_for(tree, last, wanted);
    }
    if (n >= 0) {
        last = n;
        if (choose(tree, n))
            return 1;
        *next = n;
        return 0;
    }
    if (key != UNDO)
        *letter = key;
    return 1;
}

/* short form_button(...): an object was clicked.  *next is the object that ends the dialog,
   a field to go to, or 0.  -> 0 if the dialog is over */
short form_button(struct object *tree, short number, short clicks, short *next)
{
    struct object *o = &tree[number];
    short more;

    *next = 0;
    if (!can_choose(o)) {
        if (can_edit(tree, number))
            *next = number;
        return 1;
    }
    if (o->flags & TOUCHEXIT) {             /* at once, with the button still down */
        choose(tree, number);
        *next = number | (clicks == 2 ? 0x8000 : 0);
        return 0;
    }
    if (o->flags & RBUTTON) {
        radio(tree, number);
        mouse_up();
        more = !(o->flags & EXIT);
    } else {
        u16 was = o->state;

        more = !graf_watchbox(tree, number, was ^ SELECTED, was) || !(o->flags & EXIT) || !(o->state & SELECTED);
    }
    if (!more || can_edit(tree, number))
        *next = number;
    return more;
}

/* short form_do(...): let the user work with a dialog.  -> the object that ended it, plus
   0x8000 after a double click */
short form_do(struct object *tree, short field)
{
    short next, at = 0, more = 1;

    if (field <= 0 || !can_edit(tree, field))
        field = can_edit(tree, 0) ? 0 : next_field(tree, 0, 1);
    next = field;
    field = 0;
    ask_begin();
    set_clip(0, 0, 640, 400);
    while (more) {
        struct wait w;
        u16 what;

        if (next && next != field) {
            field = next;
            objc_edit(tree, field, 0, &at, 1);
        }
        w.what = KEY | BUTTON;
        w.clicks = w.mask = w.state = 1;
        next = field;
        what = wait_for(&w);
        set_clip(0, 0, 640, 400);
        if (what & KEY) {
            u16 letter;

            more = form_keybd(tree, field, w.key, &next, &letter);
            if (letter && field)
                objc_edit(tree, field, letter, &at, 2);
        } else {
            short n = objc_find(tree, 0, 8, w.x, w.y), go = 0;

            if (n < 0)
                Cconout(7);
            else
                more = form_button(tree, n, tree[n].flags & TOUCHEXIT && !(tree[n].state & DISABLED) &&
                                   second_click() ? 2 : 1, &go);
            if (more)
                mouse_up();
            if (go || !more)
                next = go;
        }
        if (field && (!more || next != field))
            objc_edit(tree, field, 0, &at, 3);
    }
    ask_end();
    return next;
}

/* void form_center(...): put a dialog in the middle, below the menu bar.  `to` becomes the
   place it takes, with its outline and shadow. */
void form_center(struct object *tree, short to[4])
{
    short bar = line_height() + 3, more = 0, shadow = 0, thick = 0;

    if (type_of(tree) == G_BOX || type_of(tree) == G_IBOX)
        thick = (signed char)((tree->flags & INDIRECT ? *(long *)tree->spec : tree->spec) >> 16);
    tree->x = ((width() - tree->w) >> 1) & -8;
    tree->y = bar + ((height() - bar - tree->h) >> 1);
    if (tree->y < 0)
        tree->y = 0;
    if (thick < 0)
        more = -thick;
    if (tree->state & SHADOWED)
        shadow = 2 * (thick < 0 ? -thick : thick) + more;
    if (tree->state & OUTLINED && more < 3)
        more = 3;
    if (shadow < more)
        shadow = more;
    to[0] = tree->x - more;
    to[1] = tree->y - more;
    to[2] = tree->w + more + shadow;
    to[3] = tree->h + more + shadow;
}

/* ------------------------------------------------------------ what is below --- */

/* Bytes that a part of the screen takes; w is a multiple of 16 */
static u32 bytes_of(short w, short h)
{
    return (u32)(u16)(w >> (REG8(0x44C) == 2 ? 3 : REG8(0x44C) ? 2 : 1)) * (u16)h;
}

/* int below_save(...): keep what a dialog will cover, in `room` if it is large enough,
   otherwise in memory of the program if it may be asked for.  -> did it work? */
int below_save(struct below *b, const short area[4], u16 *room, u32 size, int ask)
{
    short x2 = area[0] + area[2], y2 = area[1] + area[3];
    u32 needs;

    b->x = area[0] < 0 ? 0 : area[0] & -16;
    b->y = area[1] < 0 ? 0 : area[1];
    x2 = x2 > width() ? width() : (x2 + 15) & -16;
    y2 = y2 > height() ? height() : y2;
    b->w = x2 - b->x;
    b->h = y2 - b->y;
    b->saved = 0;
    b->given = 0;
    if (b->w <= 0 || b->h <= 0)
        return 0;
    needs = bytes_of(b->w, b->h);
    if (needs <= size) {
        b->saved = room;
    } else if (ask) {
        b->saved = (u16 *)Malloc((long)needs);
        b->given = 1;
    }
    if (!b->saved)
        return 0;
    aes_hide();
    screen_copy(b->saved, b->x, b->y, b->w, b->h, 0);
    aes_show(1);
    return 1;
}

/* void below_back(...): put it back, once. */
void below_back(struct below *b)
{
    if (!b->saved)
        return;
    aes_hide();
    screen_copy(b->saved, b->x, b->y, b->w, b->h, 1);
    aes_show(1);
    if (b->given)
        Mfree(b->saved);
    b->saved = 0;
}

/* For programs, with form_dial */
static struct { const struct page *page; short area[4]; struct below below; } kept[4];

static int same_area(const short *a, const short *b)
{
    return a[0] == b[0] && a[1] == b[1] && a[2] == b[2] && a[3] == b[3];
}

/* void form_dial(...): a dialog is about to come (0), or is over (3).  What is below it is
   kept in between if there is memory for it.  1 and 2 are for boxes that grow and shrink,
   which only take time. */
void form_dial(short what, const short area[4], const struct page *page)
{
    if (what != 0 && what != 3)
        return;
    for (u16 i = 0; i < 4; i++)
        if (kept[i].page == page && same_area(kept[i].area, area)) {
            if (what == 3) {
                below_back(&kept[i].below);
                kept[i].page = 0;
            }
            return;                         /* begun twice: the first is what was below */
        }
    if (what) {                             /* nothing was kept: draw it again */
        wind_refresh(area[0], area[1], area[2], area[3]);
        return;
    }
    for (u16 i = 0; i < 4; i++)
        if (!kept[i].page) {
            if (below_save(&kept[i].below, area, 0, 0, 1)) {
                kept[i].page = page;
                for (u16 k = 0; k < 4; k++)
                    kept[i].area[k] = area[k];
            }
            return;
        }
}

/* void forms_forget(...): a program ends; 0 for all.  Its memory goes with it. */
void forms_forget(const struct page *page)
{
    for (u16 i = 0; i < 4; i++)
        if (!page || kept[i].page == page)
            kept[i].page = 0;
}

/* ------------------------------------------------------------------ alerts --- */

enum { LINES = 5, ACROSS = 40, ANSWERS = 3, LONGEST = 20 };

/* Text up to `end`, in parts divided by |.  A doubled ] is one that is meant.
   -> the number of parts */
static short parts(const char **from, char *to, short room, short most)
{
    const char *s = *from;
    short n = 0, k = 0;

    for (;; s++) {
        char c = *s;

        if (c == ']' && s[1] == ']') {
            s++;
        } else if (!c || c == ']' || c == '|') {
            if (n < most)
                to[n * room + k] = 0;
            n++;
            k = 0;
            if (c == '|')
                continue;
            break;
        }
        if (n < most && k < room - 1)
            to[n * room + k++] = c;
    }
    *from = *s ? s + 1 : s;
    return n > most ? most : n;
}

static void put(struct object *o, u16 type, long spec, short x, short y, short w, short h)
{
    o->head = o->tail = -1;
    o->type = type;
    o->flags = o->state = 0;
    o->spec = spec;
    o->x = x;
    o->y = y;
    o->w = w;
    o->h = h;
}

/* Ask, and take an answer.  `memory`: may memory be asked for? */
static short ask(short standard, const char *text, int memory)
{
    static struct object tree[2 + LINES + ANSWERS];
    static char lines[LINES][ACROSS + 1], answers[ANSWERS][LONGEST + 1];
    static struct bit_block shape, sign;
    short picture = 0, n_lines, n_answers, wide = 0, button = 0, line = line_height(), row = line + (line == 8 ? 2 : 0);
    short w, h, x, y, n = 0, area[4], cancel = standard >> 8 & 0xFF, left, result, gap = 12;
    struct below below;
    u16 room[43];

    standard &= 0xFF;
    while (*text && *text != '[')
        text++;
    if (*text)
        text++;
    if (*text >= '0' && *text <= '9')
        picture = *text - '0';
    while (*text && *text != '[')
        text++;
    if (*text)
        text++;
    n_lines = parts(&text, lines[0], ACROSS + 1, LINES);
    while (*text && *text != '[')
        text++;
    if (*text)
        text++;
    n_answers = parts(&text, answers[0], LONGEST + 1, ANSWERS);
    if (picture > 5)
        picture = 0;

    for (short i = 0; i < n_lines; i++)
        if (text_length(lines[i]) * 8 > wide)
            wide = text_length(lines[i]) * 8;
    for (short i = 0; i < n_answers; i++)
        if (text_length(answers[i]) * 8 > button)
            button = text_length(answers[i]) * 8;
    button += 16;
    left = picture ? 56 : 12;
    w = left + wide + 12;
    x = n_answers * button + (n_answers - 1) * gap + 24;
    if (x > width() - 8) {                  /* three long ones in low resolution */
        gap = 6;
        button -= 8;
        x = n_answers * button + (n_answers - 1) * gap + 24;
    }
    if (w < x)
        w = x;
    w = (w + 7) & -8;
    if (w > width() - 8)
        w = width() - 8;
    y = n_lines * row;
    if (picture && y < 32)
        y = 32;
    h = 8 + y + 10 + line + 4 + 10;

    put(&tree[n++], G_BOX, BOX_SPEC(0, 1, COLORS(1, 1, 0, 7, 0)), 0, 0, w, h);
    tree[0].state = OUTLINED;
    if (picture) {
        shape.data = (u16 *)alert_pictures[picture - 1][0];
        sign.data = (u16 *)alert_pictures[picture - 1][1];
        shape.bytes = sign.bytes = 4;
        shape.h = sign.h = 32;
        shape.x = shape.y = sign.x = sign.y = 0;
        shape.color = accent_pen();
        sign.color = 0;
        put(&tree[n++], G_IMAGE, (long)&shape, 12, 8, 32, 32);
    }
    x = 8 + ((y - n_lines * row) >> 1);     /* a single line beside the middle of the picture */
    for (short i = 0; i < n_lines; i++)
        put(&tree[n++], G_STRING, (long)lines[i], left, x + i * row, wide, row);
    for (short i = 0; i < n_answers; i++) {
        put(&tree[n], G_BUTTON, (long)answers[i], w - 12 - (n_answers - i) * (button + gap) + gap, h - line - 14, button, line + 4);
        tree[n].flags = SELECTABLE | EXIT | (i + 1 == standard ? DEFAULT : 0);
        n++;
    }
    tree[n - 1].flags |= LASTOB;
    tree[0].next = -1;
    tree[0].head = 1;
    tree[0].tail = n - 1;
    for (short i = 1; i < n; i++)
        tree[i].next = i == n - 1 ? 0 : i + 1;

    form_center(tree, area);
    ask_begin();
    pointer_borrow(room);
    buttons_out = buttons_in;               /* earlier clicks are no answer */
    seen = buttons;
    clicker = 0;
    mouse_up();
    below_save(&below, area, screen_room, SCREEN_ROOM, memory);
    aes_hide();
    set_clip(0, 0, 640, 400);
    objc_draw(tree, 0, 1);
    if (picture) {
        short px, py;

        objc_offset(tree, 1, &px, &py);
        one_color(px, py, 32, 32, sign.data, 2, 0, 0, 0);
    }
    aes_show(1);
    for (;;) {
        struct wait w;

        w.what = KEY | BUTTON;
        w.clicks = w.mask = w.state = 1;
        result = 0;
        if (wait_for(&w) & KEY) {
            char c = w.key;

            if (w.key >> 8 >= 0x3B && w.key >> 8 < 0x3B + n_answers && !c)
                result = (w.key >> 8) - 0x3A;       /* F1 to F3 */
            else if (cancel && cancel <= n_answers && (w.key == UNDO || c == 27))
                result = cancel;
            if (result) {
                objc_change(tree, n - n_answers + result - 1, SELECTED, 1);
                break;
            } else {
                short next;
                u16 letter;

                if (!form_keybd(tree, 0, w.key, &next, &letter)) {
                    result = next - (n - n_answers) + 1;
                    break;
                }
            }
        } else {
            short number = objc_find(tree, 0, 1, w.x, w.y), next;

            if (number < 0)
                Cconout(7);
            else if (!form_button(tree, number, 1, &next)) {
                result = next - (n - n_answers) + 1;
                break;
            }
            mouse_up();
        }
    }
    below_back(&below);
    pointer_return(room);
    ask_end();
    return result;
}

/* short form_alert(...): "[picture][line|line][answer|answer]".  -> the number of the
   answer.  `standard` is the one for Return, and in its high byte the one for Undo. */
short form_alert(short standard, const char *text)
{
    return ask(standard, text, 1);
}

/* Append to a string; n = where it ends */
static short append(char *to, short n, const char *s)
{
    while (*s)
        to[n++] = *s++;
    to[n] = 0;
    return n;
}

static short append_number(char *to, short n, u16 value)
{
    char digits[6];
    short k = 5;

    digits[5] = 0;
    do {
        u16 rest = value / 10;

        digits[--k] = '0' + value - rest * 10;
        value = rest;
    } while (value);
    return append(to, n, digits + k);
}

/* short form_error(...): say what an error means.  Positive numbers are those of MS-DOS, as
   documented, negative ones those of GEMDOS.  -> the answer, which is always 1 */
short form_error(short error)
{
    const char *what;
    char text[80];
    short n;

    if (error <= -32)
        error = ~error - 30;
    switch (error) {
    case 2: case 3: case 18: what = "[1][This file or folder does|not exist.][ OK ]"; break;
    case 4: what = "[1][Too many files are open.][ OK ]"; break;
    case 5: what = "[1][A file with this name exists,|or it is protected.][ OK ]"; break;
    case 8: case 10: case 11: what = "[1][There is not enough memory|for this program.][ OK ]"; break;
    case 15: what = "[1][This drive does not exist.][ OK ]"; break;
    default:
        n = append(text, 0, "[3][Error ");
        if (error < 0)
            n = append(text, n, "-");
        n = append_number(text, n, error < 0 ? -error : error);
        append(text, n, ".][ OK ]");
        what = text;
    }
    return ask(1, what, 1);
}

/*
 * long aes_critical(...): a disk has a problem, in the middle of a call of GEMDOS.  Nobody
 * else may run now, and neither files nor memory can be asked for.
 * -> 0x10000 to try again, or the error
 */
long aes_critical(short error, short drive)
{
    char text[100];
    const char *what;                       /* at most 24 letters in a line: see SCREEN_ROOM */
    short n, answer;

    if (!ask_alone(1))
        return error;                       /* no program with windows: it has to say so itself */
    switch (error) {
    case -13: what = " is protected.|Allow writing, try again."; break;
    case -14: what = " has another disk.|Put the first one back."; break;
    case -2: case -4: case -6: case -7: case -8: case -11: case -16: what = " empty|or read error."; break;
    default: what = " has a problem.|The disk may be damaged.";
    }
    if (error == -17) {                     /* A and B are one drive, and the other disk is in it */
        n = append(text, 0, "[5][Please put disk ");
        text[n++] = 'A' + drive;
        append(text, n, "|into the drive.][Cancel|OK]");
    } else {
        n = append(text, 0, "[5][Drive ");
        text[n++] = 'A' + drive;
        n = append(text, n, what);
        append(text, n, "][Cancel|Retry]");
    }
    answer = ask(0x0102, text, 0);
    ask_alone(0);
    return answer == 2 ? 0x10000 : error;
}
