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

typedef unsigned short u16;
typedef unsigned long u32;

/* As tools/mkrsc.py numbers them when it makes desktop.rsc */
enum { ABOUT = 6, OPEN = 9, CLOSE, UP, DRIVES = 13, BY_NAME = 21, HOVER = 27 };
enum { MENU, ICONS, ASK };                  /* trees */
enum { FOLDER = 1, TRASH, FLOPPY, HARD_DISK, PROGRAM, DOCUMENT };       /* in ICONS */
enum { ASK_NAME = 1, ASK_TEXT = 3, ASK_CANCEL, ASK_OK };
enum { ROOT, DOCK, DOCK_FOLDER, DOCK_LINE, DOCK_TRASH, DESK_OBJECTS };  /* the desktop itself */

struct rect { short x, y, w, h; };
struct dta { char system[21], attribute; u16 time, date; u32 size; char name[14]; };

/* Something in a window */
struct item {
    char name[14];
    short kind;                             /* one of ICONS */
    u16 time, date;
    u32 size;
    struct color_icon_block icon;
};
enum { MOST = 7, KIND = 0x1FF };          /* name, close, full, move, info, size, up, down, slider */

struct view {
    short handle;                           /* 0: free */
    short n, top, columns, chosen;          /* top: a row; chosen: -1 for none */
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
static struct object *menu, *icons, *ask_tree;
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

static short alert(const char *text)
{
    aes_in[0] = 1;
    aes_from[0] = (void *)text;
    return aes(52);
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

static short length(const char *s)
{
    short n = 0;

    while (s[n])
        n++;
    return n;
}

static char *append(char *to, const char *s)
{
    while (*s)
        *to++ = *s++;
    *to = 0;
    return to;
}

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
    return append(to, digits + k);
}

/* A size in KB, or in MB with one decimal */
static char *append_size(char *to, u32 kb)
{
    if (kb < 10000) {
        to = append_number(to, kb);
        return append(to, " KB");
    }
    to = append_number(to, kb >> 10);
    *to++ = '.';
    to = append_number(to, ((kb & 1023) * 10) >> 10);
    return append(to, " MB");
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
    short wide = length(it->name) * (small == 8 ? 8 : 6) + 4;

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
}

static void choose(struct view *v, short i)
{
    short was = v->chosen;

    if (was == i)
        return;
    v->chosen = i;
    if (was >= 0) {
        v->tree[was + 1].state = 0;
        draw_item(v, was);
    }
    if (i >= 0) {
        v->tree[i + 1].state = SELECTED;
        draw_item(v, i);
    }
    update_menu();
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

        append(append(all, path), "*.*");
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
            append(it->name, d.name);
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
                to = append(it->name, i < 2 ? "Floppy " : "Disk ");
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
        append(v->path, path);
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
    to = append(to, path[0] ? n == 1 ? " item" : " items" : " drives");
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
            to = append(append_size(append(to, ", "), kb), " free");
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

        append(((struct text_info *)ask_tree[ASK_NAME].spec)->text, name);
        t->text[0] = 0;
        ask_tree[ASK_OK].state = ask_tree[ASK_CANCEL].state = 0;
        aes_from[0] = ask_tree;
        aes(54);
        r = (struct rect){ aes_out[1], aes_out[2], aes_out[3], aes_out[4] };
        for (short i = 0; i < 2; i++) {
            aes_in[0] = i ? 3 : 0;
            aes_set(1, r.x, r.y, r.w, r.h, r.x);
            aes_in[6] = r.y;
            aes_in[7] = r.w;
            aes_in[8] = r.h;
            aes(51);
            if (i)
                break;
            aes_set(0, 0, 8, r.x, r.y, r.w);
            aes_in[5] = r.h;
            aes_from[0] = ask_tree;
            aes(42);
            aes_in[0] = ASK_TEXT;
            aes_from[0] = ask_tree;
            button = aes(50) & 0x7FFF;
        }
        if (button != ASK_OK)
            return;
        append(tail + 1, t->text);
    } else {
        tail[1] = 0;
    }
    tail[0] = length(tail + 1);
    append(append(command, path), name);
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
        path[0] = it->name[length(it->name) - 1];
        path[1] = ':';
        path[2] = '\\';
        path[3] = 0;
        open_view(path, 0);
        return;
    }
    if (it->kind == FOLDER) {
        if (length(v->path) + length(it->name) > 125)
            return;
        append(append(append(path, v->path), it->name), "\\");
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
    short n = length(v->path) - 1, k = 0;

    if (n <= 2)
        return;
    append(path, v->path);
    path[n] = 0;
    while (path[n - 1] != '\\')
        n--;
    append(left, path + n);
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
    char *to = append(text, "[4][NobuOS, milestone 19|For the Atari STE.|");

    to = append_size(to, kb >> 10);
    append(to, " of memory free][ OK ]");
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
    short what;

    aes_in[0] = 0;
    aes_in[1] = 1;
    aes_set(2, 0, 0, 0, 0, 0);
    aes(21);                                /* let go */
    aes_in[0] = MU_BUTTON | MU_TIMER;
    aes_in[1] = aes_in[2] = aes_in[3] = 1;
    aes_in[14] = 250;
    aes_in[15] = 0;
    what = aes(25);
    return what & MU_BUTTON;
}

static void wait_release(void)
{
    aes_set(0, 1, 1, 0, 0, 0);
    aes(21);
}

static void click(short x, short y)
{
    struct view *v;
    short n;

    aes_in[0] = x;
    aes_in[1] = y;
    n = aes(106);
    if (!n) {
        n = find(desk, x, y);
        if (n == DOCK_FOLDER || n == DOCK_TRASH) {
            wait_release();
            use_dock(n);
        }
        return;
    }
    v = view_of(n);
    if (!v)
        return;
    n = find(v->tree, x, y);
    if (n <= 0) {
        choose(v, -1);
        return;
    }
    choose(v, n - 1);
    wait_release();
    if (click_again())
        open_item(v, n - 1);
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
        append(state.view[i].path, v->path);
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
    vdi(101, 0, 0);
    small = height == 400 ? 8 : 6;
    cell_w = height == 400 ? 104 : 80;
    cell_h = 20 + small + 2 + 5;
    aes_from[0] = resource;
    if (aes(115) != 1)
        return 1;
    menu = tree_of(MENU);
    icons = tree_of(ICONS);
    ask_tree = tree_of(ASK);
    if (height == 200) {                    /* the title is blue */
        short blue = width == 320 ? 4 : 2;

        ((struct text_info *)ask_tree[ASK_NAME].spec)->colors = COLORS(blue, 0, 0, 7, blue);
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
            click(aes_out[1], aes_out[2]);
    }
    leave_state();
    aes_in[0] = 0;
    aes_from[0] = menu;
    aes(30);
    aes(19);
    return 0;
}
