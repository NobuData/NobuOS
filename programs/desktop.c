/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * The desktop: a menu bar, a dock with a folder and a trash can, and windows that show the
 * drives and what is on them.
 *
 * It is in the ROM, but a program like any other: it runs in memory, in user mode, and uses
 * only calls that every program can use.  When something is started it writes down which
 * windows are open and ends, so the program has all of the memory; then it comes back.
 */
#include "../test/trap.h"
#include "page.h"
#include "vdi.h"
#include "aes.h"
#include "objects.h"
#include "copy.h"

typedef unsigned short u16;
typedef unsigned long u32;

/* As tools/mkrsc.py numbers them when it makes desktop.rsc */
enum { ABOUT = 6, OPEN = 9, CLOSE, UP, ALL, DRIVES = 14, BY_NAME = 22, HOVER = 28 };
enum { MENU, ICONS, ASK, PROGRESS, QUESTION };          /* trees */
enum { FOLDER = 1, TRASH, FLOPPY, HARD_DISK, PROGRAM, DOCUMENT };       /* in ICONS */
enum { ASK_NAME = 1, ASK_TEXT = 3, ASK_CANCEL, ASK_OK };
enum { P_TITLE = 1, P_NAME, P_COUNT, P_PERCENT, P_FRAME, P_BAR, P_CANCEL };    /* in PROGRESS */
enum { Q_TITLE = 1, Q_LINES, Q_CHECK = 5, Q_LABEL, Q_FIRST, Q_SKIP, Q_CANCEL };  /* in QUESTION */
enum { ROOT, DOCK, DOCK_FOLDER, DOCK_LINE, DOCK_TRASH, DESK_OBJECTS };  /* the desktop itself */

struct rect { short x, y, w, h; };

/* Something in a window */
struct item {
    char name[14];
    short kind;                             /* one of ICONS */
    short was;                              /* chosen before the rubber band or the drag */
    u16 time, date;
    u32 size;
    struct color_icon_block icon;
};
enum { MOST = 7, KIND = 0x1FF };          /* name, close, full, move, info, size, up, down, slider */

struct view {
    short handle;                           /* 0: free */
    short n, top, columns, chosen;          /* top: a row; chosen: the last one, -1 for none */
    struct item **items;                    /* in their order */
    struct object *tree;                    /* a white box, then the items */
    struct rect before;                     /* full size */
    char path[128];                         /* "" for the drives; ends with a backslash */
    char info[48];
};
static struct view views[MOST];

/* What is kept while a program runs */
static struct state {
    u32 magic;
    short sort, n;
    struct { struct rect at; short top, n, chosen; char path[128]; } view[MOST];
} state;
enum { MAGIC = 0x4E4F4255 };

static short width, height, small, bar, screen;     /* small: the height of an icon's name */
static short cell_w, cell_h, sort, ending;
static struct object *menu, *icons, *ask_tree, *progress, *question;
static struct object desk[DESK_OBJECTS];
static struct rect room;                    /* the desktop without the bar; full windows end above the dock */

/* -------------------------------------------------------------- the calls --- */

static short most(short a, short b)  { return a > b ? a : b; }
static short least(short a, short b) { return a < b ? a : b; }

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

static void wind_text(short handle, short field, const char *s)
{
    wind_set(handle, field, (long)s >> 16, (long)s, 0, 0);
}

static void wind_update(short what)
{
    aes_in[0] = what;
    aes(107);
}

static short alert_with(short standard, const char *text)
{
    aes_in[0] = standard;
    aes_from[0] = (void *)text;
    return aes(52);
}

static short alert(const char *text)
{
    return alert_with(1, text);
}

/* Begin (0) or end (3) a dialog there. */
static void dial(short what, const struct rect *r)
{
    aes_in[0] = what;
    aes_set(1, r->x, r->y, r->w, r->h, r->x);
    aes_in[6] = r->y;
    aes_in[7] = r->w;
    aes_in[8] = r->h;
    aes(51);
}

/* Draw a tree inside `r`, or only its object n where that is */
static void draw_form(struct object *tree, short n, const struct rect *r)
{
    struct rect at = { tree[0].x + tree[n].x, tree[0].y + tree[n].y, tree[n].w, tree[n].h };

    if (!r)
        r = &at;
    aes_set(0, 0, 8, r->x, r->y, r->w);
    aes_in[5] = r->h;
    aes_from[0] = tree;
    aes(42);
}

static short find(struct object *tree, short x, short y)
{
    aes_set(0, 0, 8, x, y, 0);
    aes_from[0] = tree;
    return aes(43);
}

static struct object *tree_of(short number)
{
    aes_in[0] = 0;
    aes_in[1] = number;
    aes(112);
    return aes_to[0];
}

/* -> is there anything that both have?  It is in b. */
static int common(const struct rect *a, struct rect *b)
{
    short x = most(a->x, b->x), y = most(a->y, b->y), x2 = least(a->x + a->w, b->x + b->w), y2 = least(a->y + a->h, b->y + b->h);

    *b = (struct rect){ x, y, x2 - x, y2 - y };
    return x2 > x && y2 > y;
}

/* ------------------------------------------------------------------- words --- */

/* A long number: there is no 32-bit division without libgcc. */
static char *append_number(char *to, u32 n)
{
    char digits[12];
    short k = 11;

    digits[11] = 0;
    do {
        u32 high = n >> 16, low = n & 0xFFFF;

        __asm__("divu.w #10,%0" : "+d"(high) : : "cc");
        low |= high & 0xFFFF0000;
        __asm__("divu.w #10,%0" : "+d"(low) : : "cc");
        digits[--k] = '0' + (low >> 16);
        n = high << 16 | (low & 0xFFFF);
    } while (n);
    return copy_text(to, digits + k);
}

/* A size in KB, or in MB with one decimal */
static char *append_size(char *to, u32 kb)
{
    if (kb < 10000) {
        to = append_number(to, kb);
        return copy_text(to, " KB");
    }
    to = append_number(to, kb >> 10);
    *to++ = '.';
    to = append_number(to, ((kb & 1023) * 10) >> 10);
    return copy_text(to, " MB");
}

static int ends_with(const char *name, const char *end)
{
    while (*name && *name != '.')
        name++;
    if (*name)
        name++;
    while (*name && *name == *end)
        name++, end++;
    return *name == *end;
}

/* ------------------------------------------------------------- the contents --- */

static short kind_of(const struct dta *d)
{
    if (d->attribute & 0x10)
        return FOLDER;
    return ends_with(d->name, "PRG") || ends_with(d->name, "APP") || ends_with(d->name, "TOS") || ends_with(d->name, "TTP")
               ? PROGRAM : DOCUMENT;
}

static short by_name(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return (short)(unsigned char)*a - (short)(unsigned char)*b;
}

/* Is a before b?  Folders are always first. */
static int before(const struct item *a, const struct item *b)
{
    if ((a->kind == FOLDER) != (b->kind == FOLDER))
        return a->kind == FOLDER;
    if (sort == 1) {                        /* by kind: programs, then what the names end with */
        const char *x = a->name, *y = b->name;
        short order;

        if (a->kind != b->kind)
            return a->kind < b->kind;
        while (*x && *x != '.')
            x++;
        while (*y && *y != '.')
            y++;
        order = by_name(x, y);
        if (order)
            return order < 0;
    } else if (sort == 2 && a->size != b->size) {
        return a->size > b->size;
    } else if (sort == 3 && (a->date != b->date || a->time != b->time)) {
        return a->date != b->date ? a->date > b->date : a->time > b->time;
    }
    return by_name(a->name, b->name) < 0;
}

static void sort_items(struct item **items, short n)
{
    static const short steps[] = { 301, 132, 57, 23, 10, 4, 1 };

    for (short i = 0; i < 7; i++)
        for (short k = steps[i]; k < n; k++) {
            struct item *it = items[k], **to = &items[k];

            while (to - steps[i] >= items && before(it, to[-steps[i]])) {
                *to = to[-steps[i]];
                to -= steps[i];
            }
            *to = it;
        }
}

static void put(struct object *o, u16 type, long spec, short x, short y, short w, short h)
{
    o->head = o->tail = -1;
    o->type = type;
    o->flags = SELECTABLE;
    o->state = 0;
    o->spec = spec;
    o->x = x;
    o->y = y;
    o->w = w;
    o->h = h;
}

/* Give an item its picture and its name below. */
static void dress(struct item *it)
{
    short wide = copy_length(it->name) * (small == 8 ? 8 : 6) + 4;

    it->icon = *(struct color_icon_block *)icons[it->kind].spec;
    it->icon.mono.text = it->name;
    it->icon.mono.x = (cell_w - 32) >> 1;
    it->icon.mono.y = 0;
    it->icon.mono.text_x = (cell_w - wide) >> 1;
    it->icon.mono.text_y = 20;
    it->icon.mono.text_w = wide;
    it->icon.mono.text_h = small + 2;
}

static void set_slider(struct view *v)
{
    struct rect in = wind_get(v->handle, 4);
    short rows = (u16)(v->n + v->columns - 1) / (u16)v->columns, seen = most((u16)(in.h - 2) / (u16)cell_h, 1);

    if (v->top > rows - seen)
        v->top = most(rows - seen, 0);
    wind_set(v->handle, 16, rows <= seen ? 1000 : (u16)(seen * 1000U) / (u16)rows, 0, 0, 0);
    if (rows > seen) {
        u32 at = (u32)(u16)v->top * 1000U;

        __asm__("divu.w %1,%0" : "+d"(at) : "d"((u16)(rows - seen)) : "cc");
        wind_set(v->handle, 9, at, 0, 0, 0);
    } else {
        wind_set(v->handle, 9, 0, 0, 0, 0);
    }
}

/* Put the items where they belong in the window. */
static void arrange(struct view *v)
{
    struct rect in = wind_get(v->handle, 4);
    short x = 0, y;

    v->columns = most((u16)in.w / (u16)cell_w, 1);
    set_slider(v);
    y = 3 - v->top * cell_h;
    v->tree[0].x = in.x;
    v->tree[0].y = in.y;
    v->tree[0].w = in.w;
    v->tree[0].h = in.h;
    for (short i = 1, column = 0; i <= v->n; i++) {
        v->tree[i].x = x;
        v->tree[i].y = y;
        x += cell_w;
        if (++column == v->columns) {
            column = x = 0;
            y += cell_h;
        }
    }
}

/* The part of a window that is inside `part`, and that can be seen */
static void draw(const struct view *v, const struct rect *part)
{
    struct rect r;

    wind_update(1);
    for (r = wind_get(v->handle, 11); r.w && r.h; r = wind_get(v->handle, 12)) {
        if (!common(part, &r))
            continue;
        aes_set(0, 0, 8, r.x, r.y, r.w);
        aes_in[5] = r.h;
        aes_from[0] = v->tree;
        aes(42);
    }
    wind_update(0);
}

static void draw_all(const struct view *v)
{
    struct rect in = wind_get(v->handle, 4);

    draw(v, &in);
}

static void draw_item(const struct view *v, short i)
{
    const struct object *o = &v->tree[i + 1];
    struct rect r = { v->tree[0].x + o->x, v->tree[0].y + o->y, o->w, o->h };

    draw(v, &r);
}

static void enable(short item, short on)
{
    if (!(menu[item].state & DISABLED) == !on) {
        aes_in[0] = item;
        aes_in[1] = on;
        aes_from[0] = menu;
        aes(32);
    }
}

static struct view *view_of(short handle)
{
    for (short i = 0; i < MOST; i++)
        if (handle > 0 && views[i].handle == handle)
            return &views[i];
    return 0;
}

static struct view *top_view(void)
{
    return view_of(wind_get(0, 10).x);
}

/* What can be chosen from the menu now */
static void update_menu(void)
{
    struct view *v = top_view();

    enable(OPEN, v && v->chosen >= 0);
    enable(CLOSE, v != 0);
    enable(UP, v && v->path[0]);
    enable(ALL, v && v->n);
}

static int is_chosen(const struct view *v, short i)
{
    return v->tree[i + 1].state & SELECTED;
}

static void set_chosen(struct view *v, short i, short on)
{
    if (!is_chosen(v, i) != !on) {
        v->tree[i + 1].state ^= SELECTED;
        draw_item(v, i);
    }
}

static short count_chosen(const struct view *v)
{
    short n = 0;

    for (short i = 0; i < v->n; i++)
        n += is_chosen(v, i);
    return n;
}

/* One, and none else; -1 for none */
static void choose(struct view *v, short i)
{
    for (short k = 0; k < v->n; k++)
        set_chosen(v, k, k == i);
    v->chosen = i;
    update_menu();
}

/* Some have come or gone: `chosen` has to be one of them. */
static void chosen_changed(struct view *v, short last)
{
    if (last < 0 || !is_chosen(v, last))
        for (last = v->n - 1; last >= 0 && !is_chosen(v, last); last--)
            ;
    v->chosen = last;
    update_menu();
}

static void choose_all(struct view *v)
{
    for (short i = 0; i < v->n; i++)
        set_chosen(v, i, 1);
    chosen_changed(v, v->chosen);
}

/* Read what the window is to show.  -> 0 if the folder is gone, -1 if there is no memory for
   it, -2 if the drive cannot be read, which the system has said; then nothing has changed */
static int read_view(struct view *v, const char *path)
{
    static struct dta d;
    static char all[134];
    struct item *it, **items;
    struct object *tree;
    short n = 0, count = 0;
    u32 drives = Drvmap(), bytes;
    char *to;

    Fsetdta(&d);
    if (path[0]) {
        long r;

        copy_text(copy_text(all, path), "*.*");
        for (r = Fsfirst(all, 0x10); r == 0; r = Fsnext())
            count += d.name[0] != '.';
        if (r != -33 && r != -49)
            return r == -34 ? 0 : -2;
    } else {
        for (short i = 0; i < 16; i++)
            count += drives >> i & 1;
    }
    bytes = (u32)(u16)(count + 1) * (u16)(sizeof *it + sizeof *items + sizeof *tree);
    tree = (struct object *)Malloc(bytes);
    if (!tree)
        return -1;
    items = (struct item **)(tree + count + 1);
    it = (struct item *)(items + count + 1);
    if (path[0]) {
        for (long r = Fsfirst(all, 0x10); r == 0 && n < count; r = Fsnext()) {
            if (d.name[0] == '.')
                continue;
            copy_text(it->name, d.name);
            it->kind = kind_of(&d);
            it->time = d.time;
            it->date = d.date;
            it->size = d.attribute & 0x10 ? 0 : d.size;
            items[n++] = it++;
        }
        sort_items(items, n);
    } else {
        for (short i = 0; i < 16; i++)
            if (drives >> i & 1) {
                to = copy_text(it->name, i < 2 ? "Floppy " : "Disk ");
                *to++ = 'A' + i;
                *to = 0;
                it->kind = i < 2 ? FLOPPY : HARD_DISK;
                items[n++] = it++;
            }
    }
    if (v->tree)
        Mfree(v->tree);
    v->tree = tree;
    v->items = items;
    v->n = n;
    v->top = 0;
    v->chosen = -1;
    if (path != v->path)
        copy_text(v->path, path);
    put(tree, G_BOX, BOX_SPEC(0, 0, COLORS(0, 1, 0, 7, 0)), 0, 0, 0, 0);
    tree[0].next = -1;
    tree[0].flags = n ? 0 : LASTOB;
    if (n) {
        tree[0].head = 1;
        tree[0].tail = n;
    }
    for (short i = 0; i < n; i++) {
        dress(items[i]);
        put(&tree[i + 1], G_CICON, (long)&items[i]->icon, 0, 0, cell_w, cell_h - 2);
        tree[i + 1].next = i + 1 == n ? 0 : i + 2;
    }
    if (n)
        tree[n].flags |= LASTOB;

    to = append_number(v->info, n);
    to = copy_text(to, path[0] ? n == 1 ? " item" : " items" : n == 1 ? " drive" : " drives");
    if (path[0]) {
        u32 space[4];

        if (Dfree(space, (path[0] & 0x5F) - 'A' + 1) == 0) {
            u32 kb = space[0];

            /* clusters, times sectors in one, times 512: both are powers of two */
            for (u32 k = space[3]; k > 1; k >>= 1)
                kb <<= 1;
            for (u32 k = space[2]; k > 1024; k >>= 1)
                kb <<= 1;
            for (u32 k = space[2]; k < 1024; k <<= 1)
                kb >>= 1;
            to = copy_text(append_size(copy_text(to, ", "), kb), " free");
        }
    }
    return 1;
}

/* --------------------------------------------------------------- windows --- */

static void name_view(struct view *v)
{
    wind_text(v->handle, 2, v->path[0] ? v->path : "Drives");
    wind_text(v->handle, 3, v->info);
}

static void complain(int why)
{
    if (why == -1)
        alert("[1][There is not enough memory|to show this folder.][ OK ]");
    else if (!why)
        alert("[1][This folder is not there|any more.][ OK ]");
}

/* Show another folder in the same window. */
static void go_to(struct view *v, const char *path)
{
    int ok;

    graf_mouse(2);
    ok = read_view(v, path);
    if (ok > 0) {
        name_view(v);
        arrange(v);
        draw_all(v);
        update_menu();
    }
    graf_mouse(0);
    if (ok <= 0)
        complain(ok);
}

/* `at`: where, or 0 for a place that suits */
static struct view *open_view(const char *path, const struct rect *at)
{
    struct view *v = 0;
    struct rect r;
    short i, shift;

    for (i = 0; i < MOST && !v; i++)
        if (!views[i].handle)
            v = &views[i];
    shift = (i - 1) * 12;
    if (!v) {
        alert("[1][No more than seven windows|can be open.][ OK ]");
        return 0;
    }
    graf_mouse(2);
    v->tree = 0;
    v->path[0] = 0;
    i = read_view(v, path);
    graf_mouse(0);
    if (i <= 0) {
        if (!at)
            complain(i);
        return 0;
    }
    if (at) {
        r = *at;
    } else {
        r.w = least(cell_w * (path[0] ? 3 : 2) + 60 + (width == 640 ? cell_w * 2 : 0), room.w - 8);
        r.h = least(cell_h * (path[0] ? 3 : 2) + (height == 400 ? 90 : 46), room.h - 6);
        r.x = 8 + (path[0] ? 40 : 0) + shift;
        r.y = room.y + 4 + (path[0] ? bar : 0) + (shift >> (height == 400 ? 0 : 1));
        if (r.x + r.w > room.w)
            r.x = room.w - r.w;
        if (r.y + r.h > room.y + room.h)
            r.y = room.y + room.h - r.h;
    }
    aes_in[0] = KIND;
    aes_set(1, room.x, room.y, room.w, room.h, 0);
    v->handle = aes(100);
    if (v->handle <= 0) {
        v->handle = 0;
        Mfree(v->tree);
        return 0;
    }
    v->before = r;
    name_view(v);
    aes_in[0] = v->handle;
    aes_set(1, r.x, r.y, r.w, r.h, 0);
    aes(101);
    arrange(v);
    update_menu();
    return v;
}

static void close_view(struct view *v)
{
    aes_in[0] = v->handle;
    aes(102);
    aes(103);
    v->handle = 0;
    Mfree(v->tree);
    v->tree = 0;
    update_menu();
}

/* One window for the drives is enough. */
static void show_drives(void)
{
    for (short i = 0; i < MOST; i++)
        if (views[i].handle && !views[i].path[0]) {
            wind_set(views[i].handle, 10, 0, 0, 0, 0);
            update_menu();
            return;
        }
    open_view("", 0);
}

static void scroll_to(struct view *v, short top)
{
    struct rect in = wind_get(v->handle, 4);
    short rows = (u16)(v->n + v->columns - 1) / (u16)v->columns, seen = most((u16)(in.h - 2) / (u16)cell_h, 1);

    top = most(least(top, rows - seen), 0);
    if (top == v->top)
        return;
    v->top = top;
    arrange(v);
    draw_all(v);
}

static void put_at(struct view *v, struct rect r)
{
    struct rect was = wind_get(v->handle, 5);
    short columns = v->columns, top = v->top;

    wind_set(v->handle, 5, r.x, r.y, r.w, r.h);
    arrange(v);
    if ((r.w != was.w || r.h != was.h) && (columns != v->columns || top != v->top))
        draw_all(v);
}

/* ---------------------------------------------------------------- starting --- */

/* Write down what is open, and leave.  The system starts the program, then the desktop. */
static void start(const char *path, const char *name)
{
    static char command[142], tail[40];
    int text = ends_with(name, "TOS") || ends_with(name, "TTP");

    if (ends_with(name, "TTP")) {           /* it wants parameters */
        struct text_info *t = (struct text_info *)ask_tree[ASK_TEXT].spec;
        struct rect r;
        short button;

        copy_text(((struct text_info *)ask_tree[ASK_NAME].spec)->text, name);
        t->text[0] = 0;
        ask_tree[ASK_OK].state = ask_tree[ASK_CANCEL].state = 0;
        aes_from[0] = ask_tree;
        aes(54);
        r = (struct rect){ aes_out[1], aes_out[2], aes_out[3], aes_out[4] };
        dial(0, &r);
        draw_form(ask_tree, 0, &r);
        aes_in[0] = ASK_TEXT;
        aes_from[0] = ask_tree;
        button = aes(50) & 0x7FFF;
        dial(3, &r);
        if (button != ASK_OK)
            return;
        copy_text(tail + 1, t->text);
    } else {
        tail[1] = 0;
    }
    tail[0] = copy_length(tail + 1);
    copy_text(copy_text(command, path), name);
    aes_set(0, 1, !text, 1, 0, 0);
    aes_from[0] = command;
    aes_from[1] = tail;
    aes(121);
    ending = 1;
}

/* A double click, or Return */
static void open_item(struct view *v, short i)
{
    static char path[142];
    const struct item *it = v->items[i];

    if (!v->path[0]) {
        path[0] = it->name[copy_length(it->name) - 1];
        path[1] = ':';
        path[2] = '\\';
        path[3] = 0;
        open_view(path, 0);
        return;
    }
    if (it->kind == FOLDER) {
        if (copy_length(v->path) + copy_length(it->name) > 125)
            return;
        copy_text(copy_text(copy_text(path, v->path), it->name), "\\");
        go_to(v, path);
    } else if (it->kind == PROGRAM) {
        start(v->path, it->name);
    } else {
        alert("[4][This is not a program.|Documents will open with|their programs later.][ OK ]");
    }
}

/* The folder above; from the root to the drives */
static void go_up(struct view *v)
{
    char path[128], left[14];
    short n = copy_length(v->path) - 1, k = 0;

    if (n <= 2)
        return;
    copy_text(path, v->path);
    path[n] = 0;
    while (path[n - 1] != '\\')
        n--;
    copy_text(left, path + n);
    path[n] = 0;
    go_to(v, path);
    for (; k < v->n; k++)                   /* where it came from is chosen */
        if (!by_name(v->items[k]->name, left)) {
            if (k >= v->columns)
                scroll_to(v, (u16)k / (u16)v->columns);
            choose(v, k);
        }
}

/* ---------------------------------------------------------------- the desk --- */

static void build_desk(void)
{
    short w = 88, h = 26, x = ((width - w) >> 1) & -8, y;

    room = wind_get(0, 4);
    y = room.h - h - 3;
    put(&desk[ROOT], G_BOX, BOX_SPEC(0, 0, height == 400 ? COLORS(1, 1, 0, 4, 1) : COLORS(1, 1, 0, 7, width == 640 ? 3 : 8)),
        room.x, room.y, room.w, room.h);
    put(&desk[DOCK], G_BOX, BOX_SPEC(0, 1, COLORS(1, 1, 0, 7, 0)), x, y, w, h);
    put(&desk[DOCK_FOLDER], G_CICON, icons[FOLDER].spec, 7, 3, 32, 20);
    put(&desk[DOCK_LINE], G_BOX, BOX_SPEC(0, 0, COLORS(1, 1, 0, 7, width == 320 ? 9 : 1)), 43, 5, 1, 16);
    put(&desk[DOCK_TRASH], G_CICON, icons[TRASH].spec, 48, 3, 32, 20);
    desk[ROOT].next = -1;
    desk[ROOT].head = desk[ROOT].tail = DOCK;
    desk[DOCK].next = ROOT;
    desk[DOCK].head = DOCK_FOLDER;
    desk[DOCK].tail = DOCK_TRASH;
    desk[DOCK_FOLDER].next = DOCK_LINE;
    desk[DOCK_LINE].next = DOCK_TRASH;
    desk[DOCK_TRASH].next = DOCK;
    desk[DOCK_TRASH].flags |= LASTOB;
    wind_set(0, 14, (long)desk >> 16, (long)desk, 0, 0);
    aes_in[0] = 3;                          /* draw it */
    aes_set(1, 0, 0, 0, 0, room.x);
    aes_in[6] = room.y;
    aes_in[7] = room.w;
    aes_in[8] = room.h;
    aes(51);
    room.h = y - 3;                         /* windows end above the dock */
}

/* Light up something in the dock, or put it out. */
static void light(short n, short on)
{
    struct rect r, all = wind_get(0, 4);

    desk[n].state = on ? SELECTED : 0;
    wind_update(1);
    for (r = wind_get(0, 11); r.w && r.h; r = wind_get(0, 12)) {
        struct rect dock = { all.x + desk[DOCK].x + desk[n].x, all.y + desk[DOCK].y + desk[n].y, desk[n].w, desk[n].h };

        if (!common(&dock, &r))
            continue;
        aes_set(0, DOCK, 8, r.x, r.y, r.w);
        aes_in[5] = r.h;
        aes_from[0] = desk;
        aes(42);
    }
    wind_update(0);
}

static void use_dock(short n)
{
    light(n, 1);
    if (n == DOCK_FOLDER)
        show_drives();
    else
        alert("[4][The trash does not work yet.|It comes in a later version.][ OK ]");
    light(n, 0);
}

/* ------------------------------------------------------------------ events --- */

static void sort_by(short how)
{
    aes_from[0] = menu;
    for (short i = 0; i < 4; i++) {
        aes_in[0] = BY_NAME + i;
        aes_in[1] = i == how;
        aes_from[0] = menu;
        aes(31);
    }
    if (sort == how)
        return;
    sort = how;
    for (short i = 0; i < MOST; i++)
        if (views[i].handle && views[i].path[0])
            go_to(&views[i], views[i].path);
}

static void about(void)
{
    static char text[120];
    u32 kb = Malloc(-1L);
    char *to = copy_text(text, "[4][NobuOS, milestone 20|For the Atari STE.|");

    to = append_size(to, kb >> 10);
    copy_text(to, " of memory free][ OK ]");
    alert(text);
}

static void chosen_from_menu(short item)
{
    struct view *v = top_view();

    switch (item) {
    case ABOUT: about(); break;
    case OPEN:
        if (v && v->chosen >= 0)
            open_item(v, v->chosen);
        break;
    case CLOSE:
        if (v)
            close_view(v);
        break;
    case UP:
        if (v)
            go_up(v);
        break;
    case ALL:
        if (v)
            choose_all(v);
        break;
    case DRIVES: show_drives(); break;
    case HOVER: {
        short on = !(menu[HOVER].state & CHECKED);

        aes_in[0] = HOVER;
        aes_in[1] = on;
        aes_from[0] = menu;
        aes(31);
        aes_in[0] = !on;
        aes_in[1] = 1;
        aes(37);
        break;
    }
    default:
        if (item >= BY_NAME && item < BY_NAME + 4)
            sort_by(item - BY_NAME);
    }
}

/* The arrows go from one item to the next. */
static void go_by_key(struct view *v, short by)
{
    short to = v->chosen < 0 ? 0 : v->chosen + by, row, seen;

    if (to < 0 || to >= v->n)
        return;
    choose(v, to);
    row = (u16)to / (u16)v->columns;
    seen = most((u16)(wind_get(v->handle, 4).h - 2) / (u16)cell_h, 1);
    if (row < v->top)
        scroll_to(v, row);
    else if (row >= v->top + seen)
        scroll_to(v, row - seen + 1);
}

static void key(u16 k)
{
    struct view *v = top_view();
    char c = k;

    if (c == 15)
        chosen_from_menu(OPEN);
    else if (c == 23)
        chosen_from_menu(CLOSE);
    else if (c == 1)
        chosen_from_menu(ALL);
    else if (c == 4)
        show_drives();
    else if (!v)
        return;
    else if (c == 13 && v->chosen >= 0)
        open_item(v, v->chosen);
    else if (c == 8)
        go_up(v);
    else if (c == 27 && v->path[0])         /* another disk, perhaps */
        go_to(v, v->path);
    else if (k == 0x4800)
        go_by_key(v, -v->columns);
    else if (k == 0x5000)
        go_by_key(v, v->columns);
    else if (k == 0x4B00)
        go_by_key(v, -1);
    else if (k == 0x4D00)
        go_by_key(v, 1);
}

/* Does another click follow, while the first one already shows? */
static int click_again(void)
{
    aes_in[0] = MU_BUTTON | MU_TIMER;
    aes_in[1] = aes_in[2] = aes_in[3] = 1;
    aes_in[14] = 250;
    aes_in[15] = 0;
    return aes(25) & MU_BUTTON;
}

static void wait_release(void)
{
    aes_set(0, 1, 1, 0, 0, 0);
    aes(21);
}

/* The button is down at x, y.  -> 1 if the mouse goes away with it, 0 if it is let go */
static int pulls(short x, short y)
{
    aes_in[0] = MU_BUTTON | MU_M1;
    aes_set(1, 1, 1, 0, 1, x - 3);
    aes_in[6] = y - 3;
    aes_in[7] = aes_in[8] = 7;
    return !(aes(25) & MU_BUTTON);
}

/* What is at x, y: the picture or the name, not the space around them.  -1 for nothing */
static short item_at(const struct view *v, short x, short y)
{
    short n = find(v->tree, x, y) - 1;
    const struct icon_block *b;

    if (n < 0)
        return -1;
    b = &v->items[n]->icon.mono;
    x -= v->tree[0].x + v->tree[n + 1].x;
    y -= v->tree[0].y + v->tree[n + 1].y;
    return (y < b->text_y ? x >= b->x && x < b->x + 32 : x >= b->text_x && x < b->text_x + b->text_w && y < b->text_y + b->text_h)
               ? n : -1;
}

static struct view *view_at(short x, short y)
{
    aes_in[0] = x;
    aes_in[1] = y;
    return view_of(aes(106));
}

/* ------------------------------------------------------------- rubber band --- */

/* Draw it, or take it away again. */
static void draw_band(const struct rect *r)
{
    short x2 = r->x + r->w, y2 = r->y + r->h;

    corners(r->x, r->y, x2, r->y);
    ptsin[4] = x2;
    ptsin[5] = y2;
    ptsin[6] = r->x;
    ptsin[7] = y2;
    ptsin[8] = r->x;
    ptsin[9] = r->y;
    vdi(6, 5, 0);
}

/* From x, y on, everything that the rectangle touches is chosen.  With `keep`, what was
   chosen before stays, and what is touched changes. */
static void rubber_band(struct view *v, short x, short y, int keep)
{
    struct rect in = wind_get(v->handle, 4), r = { x, y, 0, 0 };
    short what, at_x = x, at_y = y;         /* the mouse */

    for (short i = 0; i < v->n; i++)
        v->items[i]->was = keep && is_chosen(v, i);
    if (!keep)
        choose(v, -1);
    wind_update(1);
    wind_update(3);
    corners(in.x, in.y, in.x + in.w - 1, in.y + in.h - 1);
    intin[0] = 1;
    vdi(129, 2, 1);
    vdi1(32, 3);                            /* XOR */
    vdi1(15, 3);                            /* dots */
    graf_mouse(256);
    draw_band(&r);
    graf_mouse(257);
    do {
        short to_x, to_y;

        aes_in[0] = MU_BUTTON | MU_M1;
        aes_set(1, 1, 1, 0, 1, at_x);
        aes_in[6] = at_y;
        aes_in[7] = aes_in[8] = 1;
        what = aes(25);
        at_x = aes_out[1];
        at_y = aes_out[2];
        to_x = most(in.x, least(at_x, in.x + in.w - 1));
        to_y = most(in.y, least(at_y, in.y + in.h - 1));
        Vsync();
        graf_mouse(256);
        draw_band(&r);
        r = (struct rect){ least(x, to_x), least(y, to_y), to_x < x ? x - to_x : to_x - x, to_y < y ? y - to_y : to_y - y };
        for (short i = 0; i < v->n; i++) {
            const struct icon_block *b = &v->items[i]->icon.mono;
            struct rect at = { in.x + v->tree[i + 1].x + b->x, in.y + v->tree[i + 1].y, 32, b->text_y + b->text_h }, box = r;

            box.w++;
            box.h++;
            set_chosen(v, i, common(&at, &box) ? !v->items[i]->was : v->items[i]->was);
        }
        if (!(what & MU_BUTTON))
            draw_band(&r);
        graf_mouse(257);
    } while (!(what & MU_BUTTON));
    intin[0] = 0;
    corners(0, 0, 0, 0);
    vdi(129, 2, 1);
    vdi1(32, 1);
    wind_update(2);
    wind_update(0);
    chosen_changed(v, -1);
}

/* ---------------------------------------------------------------- dragging --- */

/* The arrow with a plus: letting go makes a copy */
static const short plus_shape[37] = { 1, 1, 1, 0, 1,
    0xE000, 0xF000, 0xF800, 0xFC00, 0xFE00, 0xFF00, 0xFF80, 0xFFC0, 0xFFDC, 0xFFDC, 0xFF7F, 0xFFFF, 0xFFFF, 0xEF9C, 0x079C, 0x0700,
    0x0000, 0x4000, 0x6000, 0x7000, 0x7800, 0x7C00, 0x7E00, 0x7F00, 0x7F80, 0x7C08, 0x7E08, 0x663E, 0x4708, 0x0308, 0x0200, 0x0000 };

/*
 * The picture that goes along with the mouse.  Each step is put together in memory: what the
 * screen has at the new place, without the picture where it was, and the picture over that.
 * So nothing on the screen is ever empty, and nothing flickers.
 */
static struct {
    struct object tree;
    struct item item;
    struct raster image, mask, work, below[2];      /* below[0]: what is under it now */
    struct rect at;                         /* where it is, also outside the screen */
    void *memory;
} ghost;
static const struct raster on_screen;

/* Copy a rectangle whose corners are fx, fy and tx, ty there and here. */
static void blit(short how, const struct raster *from, short fx, short fy, const struct raster *to, short tx, short ty, short w, short h)
{
    if (w <= 0 || h <= 0)
        return;
    corners(fx, fy, fx + w - 1, fy + h - 1);
    ptsin[4] = tx;
    ptsin[5] = ty;
    ptsin[6] = tx + w - 1;
    ptsin[7] = ty + h - 1;
    set_raster(7, from);
    set_raster(9, to);
    intin[0] = how;
    vdi(109, 4, 1);
}

/* Everything that belongs to the mask, or does not, becomes empty. */
static void clear_by_mask(const struct raster *to, int inside)
{
    corners(0, 0, ghost.at.w - 1, ghost.at.h - 1);
    ptsin[4] = ptsin[5] = 0;
    ptsin[6] = ghost.at.w - 1;
    ptsin[7] = ghost.at.h - 1;
    set_raster(7, &ghost.mask);
    set_raster(9, to);
    intin[0] = inside ? 2 : 4;
    intin[1] = intin[2] = 0;
    vdi(121, 4, 3);
}

/* The part of the picture at x, y that is on the screen, seen from its corner */
static struct rect ghost_part(short x, short y)
{
    struct rect all = { 0, 0, width, height }, r = { x, y, ghost.at.w, ghost.at.h };

    if (!common(&all, &r))
        r.w = r.h = 0;
    r.x -= x;
    r.y -= y;
    return r;
}

static void ghost_begin(short x, short y)
{
    const struct icon_block *b = &ghost.item.icon.mono;
    short planes = height == 400 ? 1 : width == 640 ? 2 : 4, words = (cell_w + 15) >> 4, h = 20 + small + 2;
    u16 size = (u16)words * (u16)(h << 1);
    struct raster picture = { b->mask, 32, 20, 2, 0, 1, 0, 0, 0 }, *all[5];
    char *at;

    ghost.at = (struct rect){ x, y, cell_w, h };
    ghost.memory = at = (char *)Malloc((long)(u16)(size * (u16)(4 * planes + 1)));
    if (!at)
        return;                             /* then there is no picture */
    all[0] = &ghost.image;
    all[1] = &ghost.work;
    all[2] = &ghost.below[0];
    all[3] = &ghost.below[1];
    all[4] = &ghost.mask;
    for (short i = 0; i < 5; i++) {
        *all[i] = (struct raster){ at, words << 4, h, words, 0, i == 4 ? 1 : planes, 0, 0, 0 };
        at += (u16)(size * (u16)planes);
    }
    blit(0, &ghost.mask, 0, 0, &ghost.mask, 0, 0, cell_w, h);
    blit(3, &picture, 0, 0, &ghost.mask, b->x, 0, 32, 20);
    blit(15, &ghost.mask, b->text_x, b->text_y, &ghost.mask, b->text_x, b->text_y, b->text_w, b->text_h);

    /* The AES draws it once, where it begins; from there it is taken. */
    put(&ghost.tree, G_CICON, (long)&ghost.item.icon, x, y, cell_w, h);
    ghost.tree.next = -1;
    ghost.tree.flags = LASTOB;
    blit(3, &on_screen, x, y, &ghost.below[0], 0, 0, cell_w, h);
    aes_set(0, 0, 0, x, y, cell_w);
    aes_in[5] = h;
    aes_from[0] = &ghost.tree;
    aes(42);
    blit(3, &on_screen, x, y, &ghost.image, 0, 0, cell_w, h);
    clear_by_mask(&ghost.image, 0);
}

/* Take it off the screen. */
static void ghost_hide(void)
{
    struct rect r = ghost_part(ghost.at.x, ghost.at.y);

    if (ghost.memory)
        blit(3, &ghost.below[0], r.x, r.y, &on_screen, ghost.at.x + r.x, ghost.at.y + r.y, r.w, r.h);
}

/* Put it on the screen where it is not yet. */
static void ghost_show(short x, short y)
{
    struct rect r = ghost_part(x, y);

    ghost.at.x = x;
    ghost.at.y = y;
    if (!ghost.memory)
        return;
    blit(3, &on_screen, x + r.x, y + r.y, &ghost.below[0], r.x, r.y, r.w, r.h);
    blit(3, &ghost.below[0], 0, 0, &ghost.work, 0, 0, ghost.at.w, ghost.at.h);
    clear_by_mask(&ghost.work, 1);
    blit(7, &ghost.image, 0, 0, &ghost.work, 0, 0, ghost.at.w, ghost.at.h);
    blit(3, &ghost.work, r.x, r.y, &on_screen, x + r.x, y + r.y, r.w, r.h);
}

static void ghost_move(short x, short y)
{
    short old_x = ghost.at.x, old_y = ghost.at.y, dx = x - old_x, dy = y - old_y, w = ghost.at.w, h = ghost.at.h;
    struct rect r = ghost_part(x, y), was = ghost_part(old_x, old_y), both = { old_x + was.x, old_y + was.y, was.w, was.h };
    struct rect now = { x + r.x, y + r.y, r.w, r.h };
    void *swap;

    if (!ghost.memory || !common(&now, &both)) {
        ghost_hide();
        ghost_show(x, y);
        return;
    }
    blit(3, &on_screen, now.x, now.y, &ghost.below[1], r.x, r.y, r.w, r.h);
    blit(3, &ghost.below[0], both.x - old_x, both.y - old_y, &ghost.below[1], both.x - x, both.y - y, both.w, both.h);
    blit(3, &ghost.below[1], 0, 0, &ghost.work, 0, 0, w, h);
    clear_by_mask(&ghost.work, 1);
    blit(7, &ghost.image, 0, 0, &ghost.work, 0, 0, w, h);

    blit(3, &ghost.work, r.x, r.y, &on_screen, now.x, now.y, r.w, r.h);
    /* what it has left: a strip at one side, and one above or below */
    if (dx > 0)
        blit(3, &ghost.below[0], was.x, was.y, &on_screen, old_x + was.x, old_y + was.y, now.x - old_x - was.x, was.h);
    else
        blit(3, &ghost.below[0], now.x + now.w - old_x, was.y, &on_screen, now.x + now.w, old_y + was.y,
             old_x + was.x + was.w - now.x - now.w, was.h);
    if (dy > 0)
        blit(3, &ghost.below[0], was.x, was.y, &on_screen, old_x + was.x, old_y + was.y, was.w, now.y - old_y - was.y);
    else
        blit(3, &ghost.below[0], was.x, now.y + now.h - old_y, &on_screen, old_x + was.x, now.y + now.h, was.w,
             old_y + was.y + was.h - now.y - now.h);
    swap = ghost.below[0].address;
    ghost.below[0].address = ghost.below[1].address;
    ghost.below[1].address = swap;
    ghost.at.x = x;
    ghost.at.y = y;
}

/* Where the mouse is with what it carries */
struct target {
    struct view *v;                         /* 0: no window */
    short item;                             /* a folder or drive in it, or -1 */
    short dock;                             /* or the folder or the trash can in the dock, or 0 */
    char path[128];                         /* "": it cannot go there */
};

static void find_target(const struct view *from, short x, short y, struct target *t)
{
    const struct item *it;

    t->v = 0;
    t->item = -1;
    t->path[0] = 0;
    aes_in[0] = x;
    aes_in[1] = y;
    if (!aes(106)) {
        t->dock = find(desk, x, y);
        if (t->dock != DOCK_FOLDER && t->dock != DOCK_TRASH)
            t->dock = 0;
        return;
    }
    t->dock = 0;
    t->v = view_at(x, y);
    if (!t->v)
        return;
    t->item = item_at(t->v, x, y);
    it = t->item < 0 ? 0 : t->v->items[t->item];
    if (!t->v->path[0]) {                   /* the drives */
        if (it) {
            t->path[0] = it->name[copy_length(it->name) - 1];
            copy_text(t->path + 1, ":\\");
        }
        return;
    }
    if (it && (it->kind != FOLDER || (t->v == from && it->was)))
        t->item = -1;                       /* it falls beside that */
    if (copy_length(t->v->path) + 14 > 126)
        return;
    copy_text(t->path, t->v->path);
    if (t->item >= 0)
        copy_text(copy_text(t->path + copy_length(t->path), it->name), "\\");
    /* a folder over itself: nothing */
    if (t->v == from && it && it->was)
        t->path[0] = 0;
}

/* Light up the folder that would get it, or put it out. */
static void light_target(const struct target *t, int on)
{
    static short was;

    if (t->dock)
        light(t->dock, on);
    if (t->item < 0)
        return;
    if (on)
        was = is_chosen(t->v, t->item);
    set_chosen(t->v, t->item, on || was);
}

/* Control or Alternate, or another drive: copy.  Else it moves. */
static int copies(const struct view *from, const struct target *t, short keys)
{
    return t->path[0] && (keys & 12 || t->path[0] != from->path[0]);
}

static void carry(struct view *from, const char *to, int copy);
static void draw_waiting(void);

/* Carry what is chosen, as long as the button is down.  It was taken at item i. */
static void drag(struct view *v, short i, short x, short y, short keys)
{
    static struct target targets[2];
    struct target *target = &targets[0], *now = &targets[1], *other;
    short n = count_chosen(v), what, shape = 0, rests = 0;
    short off_x = v->tree[0].x + v->tree[i + 1].x - x, off_y = v->tree[0].y + v->tree[i + 1].y - y;

    ghost.item.kind = v->items[i]->kind;
    if (n > 1)
        copy_text(append_number(ghost.item.name, n), " items");
    else
        copy_text(ghost.item.name, v->items[i]->name);
    dress(&ghost.item);
    for (short k = 0; k < v->n; k++)
        v->items[k]->was = is_chosen(v, k);
    wind_update(1);
    wind_update(3);
    find_target(v, x, y, target);
    graf_mouse(256);
    light_target(target, 1);
    ghost_begin(x + off_x, y + off_y);
    graf_mouse(257);
    do {
        short want = copies(v, target, keys);
        int differs;

        if (want != shape) {
            aes_in[0] = want ? 255 : 0;
            aes_from[0] = (void *)plus_shape;
            aes(78);
            shape = want;
        }
        aes_in[0] = MU_BUTTON | MU_M1 | MU_TIMER;       /* the timer: a key may change */
        aes_set(1, 1, 1, 0, 1, x);
        aes_in[6] = y;
        aes_in[7] = aes_in[8] = 1;
        aes_in[14] = 60;
        aes_in[15] = 0;
        what = aes(25);
        keys = aes_out[4];
        if (aes_out[1] == x && aes_out[2] == y) {
            if (target->dock == DOCK_FOLDER && what == MU_TIMER && ++rests == 8) {
                graf_mouse(256);            /* half a second over the folder: here are the drives */
                ghost_hide();
                show_drives();
                draw_waiting();
                ghost_show(x + off_x, y + off_y);
                graf_mouse(257);
            }
            continue;
        }
        rests = 0;
        x = aes_out[1];
        y = aes_out[2];
        find_target(v, x, y, now);
        differs = now->v != target->v || now->item != target->item || now->dock != target->dock;
        Vsync();
        graf_mouse(256);
        if (differs) {
            ghost_hide();
            light_target(target, 0);
            light_target(now, 1);
            ghost_show(x + off_x, y + off_y);
        } else {
            ghost_move(x + off_x, y + off_y);
        }
        other = target;
        target = now;
        now = other;
        graf_mouse(257);
    } while (!(what & MU_BUTTON));
    graf_mouse(256);
    ghost_hide();
    light_target(target, 0);
    graf_mouse(257);
    if (shape)
        graf_mouse(0);
    if (ghost.memory)
        Mfree(ghost.memory);
    wind_update(2);
    wind_update(0);
    if (target->dock == DOCK_TRASH)
        use_dock(DOCK_TRASH);
    else if (target->path[0])
        carry(v, target->path, copies(v, target, keys));
}

/* --------------------------------------------------------- copying, moving --- */

static struct copying job;

static void draw_progress(short n) { draw_form(progress, n, 0); }

/* Name and number of the file, and how far everything is.  -> 1 if it is cancelled */
static short show_progress(struct copying *c, const char *name)
{
    static u16 file, percent;
    static const char *shown;
    u32 all = c->bytes << 1, done = c->done;
    u16 now;

    if (!name || file != c->file || shown != name) {
        file = c->file;
        shown = name;
        copy_text((char *)progress[P_NAME].spec, name ? name : "");
        append_number(copy_text(append_number((char *)progress[P_COUNT].spec, file), " of "), c->files);
        if (name) {
            draw_progress(P_NAME);
            draw_progress(P_COUNT);
        }
    }
    while (all >= 0x10000 >> 1) {
        all >>= 1;
        done >>= 1;
    }
    now = 100;
    if (all) {
        u32 part = done * 100U;

        __asm__("divu.w %1,%0" : "+d"(part) : "d"((u16)all) : "cc");
        now = part;
    }
    if (now > 100)
        now = 100;
    if (!name || now != percent) {
        char *to = (char *)progress[P_PERCENT].spec;

        percent = now;
        for (short i = now < 10 ? 2 : now < 100; i > 0; i--)
            *to++ = ' ';
        copy_text(append_number(to, now), "%");
        progress[P_BAR].w = (u16)((u16)(progress[P_FRAME].w - 2) * now) / 100;
        if (name) {
            draw_progress(P_PERCENT);
            draw_progress(P_BAR);
        }
    }
    if (!name)
        return 0;
    aes_in[0] = MU_KEYBD | MU_BUTTON | MU_TIMER;
    aes_in[1] = aes_in[2] = aes_in[3] = 1;
    aes_in[14] = aes_in[15] = 0;
    now = aes(25);
    return (now & MU_KEYBD && ((aes_out[5] & 0xFF) == 27 || aes_out[5] == 0x6100)) ||
           (now & MU_BUTTON && find(progress, aes_out[1], aes_out[2]) == P_CANCEL);
}

/* Show the box, or take it away. */
static void progress_box(int on)
{
    static struct rect r;

    if (on) {
        copy_text(((struct text_info *)progress[P_TITLE].spec)->text, job.move ? "Moving" : "Copying");
        progress[P_BAR].x = progress[P_FRAME].x + 1;
        progress[P_BAR].y = progress[P_FRAME].y + 1;
        progress[P_BAR].h = progress[P_FRAME].h - 2;
        show_progress(&job, 0);
        aes_from[0] = progress;
        aes(54);
        r = (struct rect){ aes_out[1], aes_out[2], aes_out[3], aes_out[4] };
        wind_update(1);
        wind_update(3);
    }
    dial(on ? 0 : 3, &r);
    if (on) {
        draw_form(progress, 0, &r);
    } else {
        wind_update(2);
        wind_update(0);
    }
}

/* What is wrong, in lines divided by |; `drive` may be 0 */
static char *reason(char *to, const char *name, long error, char drive)
{
    if (error == -36 || error == -33 || error == -34 || error == COPY_LONG || error == COPY_INSIDE)
        return copy_text(copy_text(to, name), error == -36 ? "|is protected, or the name|is taken." : error == COPY_LONG ? "|would have a path that|is too long."
                                              : error == COPY_INSIDE ? "|cannot be put into itself." : "|is not there any more.");
    if (error == COPY_MEMORY)
        return copy_text(to, "There is not enough memory.");
    to = copy_text(copy_text(to, name), "|Drive ");
    if (drive) {
        *to++ = drive;
        *to++ = ' ';
        *to = 0;
    }
    return copy_text(to, error == COPY_FULL ? "is full." : error == -13 ? "is protected." : "empty|or read error.");
}

/*
 * A question about one of several files, with up to three lines divided by |.  `all` comes
 * back as 1 if the answer is for the others, too; 0 for it: there are no others.
 * -> 1 for the first answer, COPY_SKIP or COPY_CANCEL
 */
static short ask_each(char *text, const char *first_answer, short standard, short *all)
{
    static char empty[1];
    short button;
    struct rect r;

    copy_text(((struct text_info *)question[Q_TITLE].spec)->text, job.move ? "Moving" : "Copying");
    for (short i = 0; i < 3; i++) {
        question[Q_LINES + i].spec = (long)(*text ? text : empty);
        while (*text && *text != '|')
            text++;
        if (*text)
            *text++ = 0;
    }
    question[Q_FIRST].spec = (long)first_answer;
    question[Q_SKIP].spec = (long)"Skip";
    for (short i = 0; i < 3; i++) {
        question[Q_FIRST + i].state = 0;
        question[Q_FIRST + i].flags = SELECTABLE | EXIT | (i + 1 == standard ? DEFAULT : 0) | (i == 2 ? LASTOB : 0);
    }
    for (short i = Q_CHECK; i <= Q_LABEL; i++)
        question[i].flags = all ? TOUCHEXIT : HIDETREE;
    question[Q_CHECK].state = 0;

    aes_from[0] = question;
    aes(54);
    r = (struct rect){ aes_out[1], aes_out[2], aes_out[3], aes_out[4] };
    dial(0, &r);
    draw_form(question, 0, &r);
    for (;;) {
        aes_in[0] = 0;
        aes_from[0] = question;
        button = aes(50) & 0x7FFF;
        if (button != Q_CHECK && button != Q_LABEL)
            break;
        question[Q_CHECK].state ^= CHECKED;
        *all = question[Q_CHECK].state != 0;
        draw_form(question, Q_CHECK, 0);
        wait_release();
    }
    dial(3, &r);
    return button - Q_FIRST + 1;
}

/* An error in the middle.  -> COPY_RETRY, COPY_SKIP or COPY_CANCEL */
static short skip_all, skipped;             /* the answer was for all; how many without a question */

static short ask_copy(struct copying *c, const char *name, long error, char drive)
{
    static char text[140];
    short all = 0, answer;

    if (skip_all) {
        skipped++;
        return COPY_SKIP;
    }
    reason(text, name, error, drive);
    answer = ask_each(text, "Retry", COPY_RETRY, c->n > 1 ? &all : 0);
    skip_all = answer == COPY_SKIP && all;
    return answer;
}

/* Read a window again: something has changed on its drive. */
static void reload(struct view *v)
{
    short top = v->top;
    int ok = read_view(v, v->path);

    if (!ok) {
        close_view(v);
    } else if (ok > 0) {
        name_view(v);
        v->top = top;
        arrange(v);
        draw_all(v);
        update_menu();
    }
}

static void reload_drive(char drive)
{
    for (short i = 0; i < MOST; i++)
        if (views[i].handle && views[i].path[0] == drive)
            reload(&views[i]);
}

/* What did not fit */
static void tell_left(void)
{
    static char text[140];
    char *to = append_number(copy_text(text, "[1]["), job.left);
    short shown = 0, most_shown = job.left > 4 ? 3 : 4;

    to = copy_text(to, job.left == 1 ? " file did not fit:" : " files did not fit:");
    for (short i = 0; i < job.n && shown < most_shown; i++)
        if (job.list[i].state == C_LEFT && !(job.list[i].attribute & 0x10)) {
            to = copy_text(copy_text(to, "|"), job.list[i].name);
            shown++;
        }
    if (job.left > shown)
        to = copy_text(append_number(copy_text(to, "|and "), job.left - shown), " more");
    copy_text(to, "][ OK ]");
    alert(text);
}

/* The questions before anything is written.  -> 1 to go on */
static int agreed(void)
{
    static char text[160];
    char *to;
    short answer;

    for (short i = copy_next(&job, 0), after; i >= 0; i = after) {
        short all = 0;

        after = copy_next(&job, i + 1);
        copy_text(copy_text(text, job.list[i].name), "|is there already.|Replace it?");
        answer = ask_each(text, "Replace", COPY_CANCEL, after >= 0 ? &all : 0);
        if (answer == COPY_CANCEL)
            return 0;
        if (answer == 1)
            copy_replace(&job, i, all);
        if (all)
            break;
    }
    if (copy_fits(&job))
        return 1;
    if (job.need > job.room) {
        to = append_size(copy_text(text, "[1][This needs "), job.shift > 10 ? (u32)job.need << (job.shift - 10) : (u32)job.need >> (10 - job.shift));
        to = copy_text(to, ", but|drive ");
        *to++ = job.to[0];
        to = append_size(copy_text(to, " has "), job.shift > 10 ? job.room << (job.shift - 10) : job.room >> (10 - job.shift));
        to = copy_text(to, " free.");
    } else {
        to = copy_text(text, "[1][The root folder of drive ");
        *to++ = job.to[0];
        to = copy_text(to, "|has room for ");
        to = copy_text(append_number(to, job.names_room), " more names.");
    }
    copy_text(to, job.move ? "][Cancel]" : "][Copy what fits|Cancel]");
    answer = alert_with(job.move ? 1 : 2, text);
    job.fits = 1;
    return !job.move && answer == 1;
}

/* Copy or move what is chosen in a window to the folder `to`. */
static void carry(struct view *from, const char *to, int copy)
{
    char here = from->path[0], there = to[0];
    long r;
    int go = 0;

    if (!copy && copy_equal(from->path, to))
        return;                             /* it is there */
    copy_text(job.from, from->path);
    copy_text(job.to, to);
    job.move = !copy;
    job.ask = ask_copy;
    job.show = show_progress;
    graf_mouse(2);
    r = copy_begin(&job);
    for (short i = 0; i < from->n && !r; i++)
        if (is_chosen(from, i))
            r = copy_list(&job, from->items[i]->name);
    if (!r)
        r = copy_check(&job);
    graf_mouse(0);
    if (r) {
        static char text[140];

        copy_text(reason(copy_text(text, "[1]["), job.trouble, r, 0), "][ OK ]");
        copy_end(&job);
        alert(text);
        return;
    }
    skip_all = skipped = 0;
    if (agreed()) {
        go = 1;
        if (job.same)
            graf_mouse(2);
        else
            progress_box(1);
        copy_go(&job);
        if (job.same)
            graf_mouse(0);
        else
            progress_box(0);
        if (job.left)
            tell_left();
        if (skipped) {
            static char text[80];

            copy_text(append_number(copy_text(text, "[1]["), skipped), skipped == 1 ? " more was skipped because|of an error.][ OK ]"
                                                                                       : " more were skipped because|of errors.][ OK ]");
            alert(text);
        }
    }
    copy_end(&job);
    if (!go)
        return;
    graf_mouse(2);
    if (!copy && here != there)
        reload_drive(here);
    reload_drive(there);
    graf_mouse(0);
}

static void click(short x, short y, short keys)
{
    struct view *v = view_at(x, y);
    short n, alone;

    if (!v) {
        aes_in[0] = x;
        aes_in[1] = y;
        if (aes(106))
            return;
        n = find(desk, x, y);
        if (n == DOCK_FOLDER || n == DOCK_TRASH) {
            wait_release();
            use_dock(n);
        }
        return;
    }
    n = item_at(v, x, y);
    if (n < 0) {
        rubber_band(v, x, y, keys & 3);
        return;
    }
    if (keys & 3) {                         /* one more, or one less */
        set_chosen(v, n, !is_chosen(v, n));
        chosen_changed(v, n);
        wait_release();
        return;
    }
    alone = is_chosen(v, n) && count_chosen(v) > 1;     /* the others go only if it is not dragged */
    if (!is_chosen(v, n))
        choose(v, n);
    v->chosen = n;
    if (pulls(x, y)) {
        if (v->path[0])
            drag(v, n, x, y, keys);
        else
            wait_release();                 /* a drive stays where it is */
        return;
    }
    if (alone)
        choose(v, n);
    if (click_again())
        open_item(v, n);
}

static void message(const short *m)
{
    struct view *v = view_of(m[3]);
    struct rect r = { m[4], m[5], m[6], m[7] };

    if (m[0] == 10) {
        chosen_from_menu(m[4]);
        aes_in[0] = m[3];
        aes_in[1] = 1;
        aes_from[0] = menu;
        aes(33);
        return;
    }
    if (!v)
        return;
    switch (m[0]) {
    case 20: draw(v, &r); break;
    case 21:
        wind_set(v->handle, 10, 0, 0, 0, 0);
        update_menu();
        break;
    case 22: close_view(v); break;
    case 23: {
        struct rect full = wind_get(v->handle, 7), now = wind_get(v->handle, 5);

        if (now.x == full.x && now.y == full.y && now.w == full.w && now.h == full.h) {
            put_at(v, v->before);
        } else {
            v->before = now;
            put_at(v, full);
        }
        break;
    }
    case 24: {
        short seen = most((u16)(wind_get(v->handle, 4).h - 2) / (u16)cell_h, 1);

        if (m[4] < 4)
            scroll_to(v, v->top + (m[4] == 0 ? -seen : m[4] == 1 ? seen : m[4] == 2 ? -1 : 1));
        break;
    }
    case 26: {
        short seen = most((u16)(wind_get(v->handle, 4).h - 2) / (u16)cell_h, 1), rows = (u16)(v->n + v->columns - 1) / (u16)v->columns;
        u32 to = (u32)(u16)m[4] * (u16)most(rows - seen, 0) + 500;

        __asm__("divu.w #1000,%0" : "+d"(to) : : "cc");
        scroll_to(v, to);
        break;
    }
    case 27:
    case 28: put_at(v, r); break;
    }
}

/* Let the windows that are there be drawn, before something slow. */
static void draw_waiting(void)
{
    short m[8];

    for (;;) {
        aes_in[0] = MU_MESAG | MU_TIMER;
        aes_in[14] = aes_in[15] = 0;
        aes_from[0] = m;
        if (!(aes(25) & MU_MESAG))
            break;
        message(m);
    }
}

/* ------------------------------------------------------------- coming back --- */

static void leave_state(void)
{
    short order[MOST], n = 0;

    for (short h = wind_get(0, 25).x; h > 0; h = wind_get(h, 20).w)
        if (view_of(h) && n < MOST)
            order[n++] = h;
    state.magic = MAGIC;
    state.sort = sort;
    state.n = n;
    for (short i = 0; i < n; i++) {
        struct view *v = view_of(order[i]);

        state.view[i].at = wind_get(v->handle, 5);
        state.view[i].top = v->top;
        state.view[i].n = v->n;
        state.view[i].chosen = v->chosen;
        copy_text(state.view[i].path, v->path);
    }
    aes_in[0] = sizeof state;
    aes_from[0] = &state;
    aes(123);
}

static void come_back(void)
{
    aes_in[0] = sizeof state;
    aes_from[0] = &state;
    if (aes(122) != 1 || state.magic != MAGIC)
        return;
    sort = -1;
    sort_by(state.sort);
    for (short i = 0; i < state.n; i++) {
        struct view *v = open_view(state.view[i].path, &state.view[i].at);

        if (v) {
            v->top = state.view[i].top;
            arrange(v);
            if (v->n == state.view[i].n)
                choose(v, state.view[i].chosen);
        }
        draw_waiting();
    }
}

extern char resource[];
__asm__(".data\n\t.balign 4\n\t.globl resource\nresource: .incbin \"desktop.rsc\"\n\t.balign 4\n\t.text");

/* Until a program is to be started */
long main(struct page *page)
{
    short m[8];

    (void)page;
    if (aes(10) < 0)
        return 1;
    aes(77);
    screen = aes_out[0];
    bar = aes_out[4];
    contrl[6] = screen;
    open_vdi(100);
    width = intout[0] + 1;
    height = intout[1] + 1;
    small = height == 400 ? 8 : 6;
    cell_w = height == 400 ? 104 : 80;
    cell_h = 20 + small + 2 + 5;
    aes_from[0] = resource;
    if (aes(115) != 1)
        return 1;
    menu = tree_of(MENU);
    icons = tree_of(ICONS);
    ask_tree = tree_of(ASK);
    progress = tree_of(PROGRESS);
    question = tree_of(QUESTION);
    if (height == 200) {                    /* the title is blue */
        short blue = width == 320 ? 4 : 2;

        ((struct text_info *)ask_tree[ASK_NAME].spec)->colors = COLORS(blue, 0, 0, 7, blue);
        ((struct text_info *)progress[P_TITLE].spec)->colors = COLORS(blue, 0, 0, 7, blue);
        ((struct text_info *)question[Q_TITLE].spec)->colors = COLORS(blue, 0, 0, 7, blue);
        progress[P_BAR].spec = BOX_SPEC(0, 0, COLORS(blue, 1, 0, 7, blue));
    } else {
        progress[P_BAR].spec = BOX_SPEC(0, 0, COLORS(1, 1, 0, 7, 1));
    }
    build_desk();
    aes_in[0] = 1;
    aes_from[0] = menu;
    aes(30);
    graf_mouse(0);
    aes_in[0] = aes_in[1] = 0;
    if (!aes(37)) {                         /* menus open on hover: say so */
        aes_in[0] = HOVER;
        aes_in[1] = 1;
        aes_from[0] = menu;
        aes(31);
    }
    update_menu();
    come_back();
    while (!ending) {
        short what;

        aes_in[0] = MU_KEYBD | MU_BUTTON | MU_MESAG;
        aes_in[1] = aes_in[2] = aes_in[3] = 1;
        aes_from[0] = m;
        what = aes(25);
        if (what & MU_MESAG)
            message(m);
        if (what & MU_KEYBD)
            key(aes_out[5]);
        else if (what & MU_BUTTON && !(what & MU_MESAG))
            click(aes_out[1], aes_out[2], aes_out[4]);
    }
    leave_state();
    vdi(101, 0, 0);
    aes_in[0] = 0;
    aes_from[0] = menu;
    aes(30);
    aes(19);
    return 0;
}
