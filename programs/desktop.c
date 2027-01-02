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
#include "settings.h"
#include "copy.h"
#include "format.h"

typedef unsigned short u16;
typedef unsigned long u32;

/* As tools/mkrsc.py numbers them when it makes desktop.rsc */
enum { ABOUT = 6, OPEN = 9, OPEN_WITH, CLOSE, UP, ALL, DRIVES = 15, NEW = 17, RENAME, INFO, FORMAT, THROW = 22, EMPTY, BY_NAME = 26 };
enum { MENU, ICONS, ASK, PROGRESS, QUESTION, FORMATTING, POPUP };       /* trees */
enum { FOLDER = 1, TRASH, FLOPPY, HARD_DISK, PROGRAM, DOCUMENT, FULL_TRASH };    /* in ICONS */
enum { ASK_NAME = 1, ASK_TEXT = 3, ASK_CANCEL, ASK_OK };
enum { P_TITLE = 1, P_NAME, P_COUNT, P_PERCENT, P_FRAME, P_BAR, P_CANCEL };    /* in PROGRESS */
enum { Q_TITLE = 1, Q_LINES, Q_CHECK = 5, Q_LABEL, Q_FIRST, Q_SKIP, Q_CANCEL };  /* in QUESTION */
enum { F_TITLE = 1, F_720 = 3, F_360, F_CANCEL, F_OK };     /* in FORMATTING */
enum { ROOT, DOCK, DOCK_FOLDER, DOCK_LINE, DOCK_TRASH, DESK_OBJECTS };  /* the desktop itself */

struct rect { short x, y, w, h; };

/* Something in a window */
struct item {
    char name[14];
    short kind;                             /* one of ICONS */
    short was;                              /* chosen before the rubber band or the drag */
    char drive;                             /* in the trash: where it is */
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
    char path[128];                         /* "" for the drives, TRASH; else ends with a backslash */
    char info[48];
};
static struct view views[MOST];
static const struct settings *settings;     /* of the system */

/* The trash is one place for the user.  Each hard disk has its part of it in a hidden folder:
   so things go there and back at once, without being copied.  Floppies have none. */
#define TRASH_PATH "*"
static const char trash_name[] = "TRASH.SYS";
static short trash_full;

/* What is kept while a program runs */
/* What is open, and which program opens which kind of document, as text.  The system keeps
   it while programs run, and writes it into the settings file when the user saves them. */
static char state[2400];
enum { OPENS = 12 };
static struct { char kind[4], program[64]; } opens[OPENS];     /* program "": free */

static short width, height, small, bar, screen;     /* small: the height of an icon's name */
static short cell_w, cell_h, sort, ending;
static struct object *menu, *icons, *ask_tree, *progress, *question, *format_tree, *popup;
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

/* Put a form in the middle of the screen, and draw it.  -> what it covers, for dial(3) */
static struct rect center(struct object *tree)
{
    struct rect r;

    aes_from[0] = tree;
    aes(54);
    r = (struct rect){ aes_out[1], aes_out[2], aes_out[3], aes_out[4] };
    dial(0, &r);
    draw_form(tree, 0, &r);
    return r;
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

/* Clusters in KB, on the disk that Dfree has said `space` of */
static u32 in_kb(u32 n, const u32 *space)
{
    /* times sectors in one, times 512: both are powers of two */
    for (u32 k = space[3]; k > 1; k >>= 1)
        n <<= 1;
    for (u32 k = space[2]; k > 1024; k >>= 1)
        n <<= 1;
    for (u32 k = space[2]; k < 1024; k <<= 1)
        n >>= 1;
    return n;
}

/* "1 file", "12 files" */
static char *append_count(char *to, u32 n, const char *what)
{
    to = append_number(to, n);
    *to++ = ' ';
    to = copy_text(to, what);
    return n == 1 ? to : copy_text(to, "s");
}

static char *append_bytes(char *to, u32 n)
{
    to = append_count(to, n, "byte");
    if (n >= 1024)
        to = copy_text(append_size(copy_text(to, " ("), (n + 1023) >> 10), ")");
    return to;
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

static int is_trash(const struct view *v)
{
    return v->path[0] == '*';
}

/* Does the window show a folder of a drive? */
static int is_folder(const struct view *v)
{
    return v && v->path[0] && !is_trash(v);
}

/* The trash of a drive, as a path that ends with a backslash */
static char *trash_of(char *to, char drive)
{
    *to++ = drive;
    return copy_text(copy_text(copy_text(to, ":\\"), trash_name), "\\");
}

/* Has the drive a trash?  Something else of that name does not count. */
static int has_trash(char drive)
{
    char path[20];
    long r;

    trash_of(path, drive)[-1] = 0;
    r = Fattrib(path, 0, 0);
    return r > 0 && (r & 0x12) == 0x12;
}

/* The folder that an item of a window is in.  -> the end */
static char *folder_of(char *to, const struct view *v, const struct item *it)
{
    return is_trash(v) ? trash_of(to, it->drive) : copy_text(to, v->path);
}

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

/* The one item that is chosen, or -1 */
static short only_chosen(const struct view *v)
{
    short one = -1;

    for (short i = 0; i < v->n; i++)
        if (is_chosen(v, i)) {
            if (one >= 0)
                return -1;
            one = i;
        }
    return one;
}

/* The letter of the floppy drive that is chosen, or that the window shows; 0 for none */
static char floppy_of(const struct view *v)
{
    if (!v)
        return 0;
    if (!v->path[0])
        return v->chosen >= 0 && v->items[v->chosen]->kind == FLOPPY ? 'A' + (v->items[v->chosen]->name[7] & 1 ? 0 : 1) : 0;
    return v->path[0] == 'A' || v->path[0] == 'B' ? v->path[0] : 0;
}

/* What can be chosen from the menu now */
static void update_menu(void)
{
    struct view *v = top_view();

    enable(OPEN, v && v->chosen >= 0);
    enable(OPEN_WITH, is_folder(v) && only_chosen(v) >= 0 && v->items[only_chosen(v)]->kind == DOCUMENT);
    enable(CLOSE, v != 0);
    enable(UP, is_folder(v));
    enable(ALL, v && v->n);
    enable(NEW, is_folder(v));
    enable(RENAME, is_folder(v) && count_chosen(v) == 1);
    enable(INFO, v && v->chosen >= 0);
    enable(FORMAT, floppy_of(v) != 0);
    enable(THROW, is_folder(v) && v->chosen >= 0);
    enable(EMPTY, trash_full);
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
    int trash = path[0] == '*';
    char first = trash ? 'C' : 'A', last = trash ? 'P' : 'A', *to;
    short attributes = trash ? 0x16 : 0x10; /* there everything counts: it will be deleted */

    Fsetdta(&d);
    if (path[0]) {
        for (char drive = first; drive <= last; drive++) {
            long r;

            if (trash && (!(drives >> (drive - 'A') & 1) || !has_trash(drive)))
                continue;
            copy_text(trash ? trash_of(all, drive) : copy_text(all, path), "*.*");
            for (r = Fsfirst(all, attributes); r == 0; r = Fsnext())
                count += d.name[0] != '.';
            if (r != -33 && r != -49)
                return r == -34 ? 0 : -2;
        }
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
        for (char drive = first; drive <= last; drive++) {
            if (trash && (!(drives >> (drive - 'A') & 1) || !has_trash(drive)))
                continue;
            copy_text(trash ? trash_of(all, drive) : copy_text(all, path), "*.*");
            for (long r = Fsfirst(all, attributes); r == 0 && n < count; r = Fsnext()) {
                if (d.name[0] == '.')
                    continue;
                copy_text(it->name, d.name);
                it->kind = kind_of(&d);
                it->drive = drive;
                it->time = d.time;
                it->date = d.date;
                it->size = d.attribute & 0x10 ? 0 : d.size;
                items[n++] = it++;
            }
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
    if (path[0] && !trash) {
        u32 space[4];

        if (Dfree(space, (path[0] & 0x5F) - 'A' + 1) == 0) {
            to = copy_text(append_size(copy_text(to, ", "), in_kb(space[0], space)), " free");
        }
    }
    return 1;
}

/* --------------------------------------------------------------- windows --- */

static void name_view(struct view *v)
{
    wind_text(v->handle, 2, is_trash(v) ? "Trash" : v->path[0] ? v->path : "Drives");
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
        if (path[0] == '*') {               /* above the can, and smaller: things are dragged out of it */
            r.w = least(cell_w * 2 + 24, room.w);
            r.h = least(cell_h * 2 + (height == 400 ? 60 : 34), room.h);
            r.x = room.w - r.w - 4;
            r.y = room.y + room.h - r.h - 2;
        }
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

/* One window for the drives is enough, and one for the trash. */
static void show_place(const char *path)
{
    for (short i = 0; i < MOST; i++)
        if (views[i].handle && copy_equal(views[i].path, path)) {
            wind_set(views[i].handle, 10, 0, 0, 0, 0);
            update_menu();
            return;
        }
    open_view(path, 0);
}

static void show_drives(void) { show_place(""); }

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

/* Leave.  The system starts the program, then the desktop.  `tail` begins with its length. */
static void run(const char *command, const char *tail, int text)
{
    aes_set(0, 1, !text, 1, 0, 0);
    aes_from[0] = (void *)command;
    aes_from[1] = (void *)tail;
    aes(121);
    ending = 1;
}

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
        r = center(ask_tree);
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
    run(command, tail, text);
}

/* ---------------------------------------------------------------- documents --- */

/* What comes after the point of a name, or "" */
static const char *kind_in(const char *name)
{
    while (*name && *name != '.')
        name++;
    return *name ? name + 1 : name;
}

static int same_text(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

/* The program that opens this kind of document, or 0 */
static const char *opens_with(const char *kind)
{
    for (short i = 0; i < OPENS; i++)
        if (opens[i].program[0] && same_text(opens[i].kind, kind))
            return opens[i].program;
    return 0;
}

/* From now on.  When there is no more room, the oldest goes. */
static void remember(const char *kind, const char *program)
{
    short i = 0;

    while (i < OPENS && opens[i].program[0] && !same_text(opens[i].kind, kind))
        i++;
    if (i == OPENS) {
        for (i = 0; i < OPENS - 1; i++) {
            copy_text(opens[i].kind, opens[i + 1].kind);
            copy_text(opens[i].program, opens[i + 1].program);
        }
    }
    copy_text(opens[i].kind, kind);
    copy_text(opens[i].program, program);
}

/* The program runs with the whole name of the document as its command line. */
static void start_with(const char *program, const struct view *v, const struct item *it)
{
    static char tail[130];
    const char *name = program;

    if (copy_length(v->path) + copy_length(it->name) > 124) {
        alert("[4][The name of this document,|with its folders, is too long.][ OK ]");
        return;
    }
    copy_text(copy_text(tail + 1, v->path), it->name);
    tail[0] = copy_length(tail + 1);
    for (const char *s = program; *s; s++)
        if (*s == '\\')
            name = s + 1;
    run(program, tail, ends_with(name, "TOS") || ends_with(name, "TTP"));
}

/* The user names the program for this kind of document.  -> 0 if not */
static const char *ask_program(const struct view *v, const char *kind)
{
    static char path[128], file[13], program[142];
    char *end;

    copy_text(copy_text(path, v->path), "*.*");     /* programs have four endings */
    file[0] = 0;
    aes_from[0] = path;
    aes_from[1] = file;
    aes_from[2] = (void *)"Open with";
    if (!aes(91) || !aes_out[1] || !file[0])
        return 0;
    end = path + copy_length(path);
    while (end > path && end[-1] != '\\')
        end--;
    copy_text(copy_text(program, path) - (path + copy_length(path) - end), file);
    if (!(ends_with(file, "PRG") || ends_with(file, "APP") || ends_with(file, "TOS") || ends_with(file, "TTP"))) {
        alert("[4][This is not a program.][ OK ]");
        return 0;
    }
    if (copy_length(program) > 63) {
        alert("[4][The name of this program,|with its folders, is too long.][ OK ]");
        return 0;
    }
    remember(kind, program);
    return program;
}

/* A document opens with its program.  With `ask`, or when none is known, the user names it. */
static void open_document(const struct view *v, const struct item *it, int ask)
{
    const char *kind = kind_in(it->name), *program = ask ? 0 : opens_with(kind);

    if (!program && !ask) {
        static char text[80];

        copy_text(copy_text(copy_text(text, "[1][No program opens ."), kind), "|documents yet.][Choose...|Cancel]");
        if (alert(text) != 1)
            return;
    }
    if (!program)
        program = ask_program(v, kind);
    if (program)
        start_with(program, v, it);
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
    if (is_trash(v)) {
        alert("[4][This is in the trash.|Drag it out to use it.][ OK ]");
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
        open_document(v, it, 0);
    }
}

/* Make sure that an item can be seen. */
static void bring_in(struct view *v, short i)
{
    short row = (u16)i / (u16)v->columns, seen = most((u16)(wind_get(v->handle, 4).h - 2) / (u16)cell_h, 1);

    if (row < v->top)
        scroll_to(v, row);
    else if (row >= v->top + seen)
        scroll_to(v, row - seen + 1);
}

/* -> its number, or -1 if there is nothing of that name */
static short choose_name(struct view *v, const char *name)
{
    short i = v->n - 1;

    while (i >= 0 && by_name(v->items[i]->name, name))
        i--;
    if (i >= 0) {
        bring_in(v, i);
        choose(v, i);
    }
    return i;
}

/* The folder above; from the root to the drives */
static void go_up(struct view *v)
{
    char path[128], left[14];
    short n = copy_length(v->path) - 1;

    if (n <= 2)
        return;
    copy_text(path, v->path);
    path[n] = 0;
    while (path[n - 1] != '\\')
        n--;
    copy_text(left, path + n);
    path[n] = 0;
    go_to(v, path);
    choose_name(v, left);                   /* where it came from */
}

/* ---------------------------------------------------------------- the desk --- */

/* Is there anything in the trash? */
static short look_for_trash(void)
{
    static struct dta d;
    char all[24];
    u32 drives = Drvmap();

    Fsetdta(&d);
    for (char drive = 'C'; drive <= 'P'; drive++) {
        if (!(drives >> (drive - 'A') & 1) || !has_trash(drive))
            continue;
        copy_text(trash_of(all, drive), "*.*");
        for (long r = Fsfirst(all, 0x16); !r; r = Fsnext())
            if (d.name[0] != '.')
                return 1;
    }
    return 0;
}

/* The color and the pattern of the System Settings */
static void color_desk(void)
{
    short rez = height == 400 ? 2 : width == 640, pen = settings->value[S_PEN + rez] & 15;

    desk[ROOT].spec = BOX_SPEC(0, 0, COLORS(1, 1, 0, settings->value[S_PATTERN + rez] & 7, pen));
}

static void build_desk(void)
{
    short w = 88, h = 26, x = ((width - w) >> 1) & -8, y;

    room = wind_get(0, 4);
    y = room.h - h - 3;
    put(&desk[ROOT], G_BOX, 0, room.x, room.y, room.w, room.h);
    color_desk();
    put(&desk[DOCK], G_BOX, BOX_SPEC(0, 1, COLORS(1, 1, 0, 7, 0)), x, y, w, h);
    put(&desk[DOCK_FOLDER], G_CICON, icons[FOLDER].spec, 7, 3, 32, 20);
    put(&desk[DOCK_LINE], G_BOX, BOX_SPEC(0, 0, COLORS(1, 1, 0, 7, width == 320 ? 9 : 1)), 43, 5, 1, 16);
    trash_full = look_for_trash();
    put(&desk[DOCK_TRASH], G_CICON, icons[trash_full ? FULL_TRASH : TRASH].spec, 48, 3, 32, 20);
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

/* The trash can shows whether something is in it. */
static void trash_changed(void)
{
    short full = look_for_trash();

    if (full != trash_full) {
        trash_full = full;
        desk[DOCK_TRASH].spec = icons[full ? FULL_TRASH : TRASH].spec;
        light(DOCK_TRASH, 0);
    }
    update_menu();
}

static void use_dock(short n)
{
    light(n, 1);
    if (n == DOCK_FOLDER)
        show_drives();
    else
        show_place(TRASH_PATH);
    light(n, 0);
}

/* ------------------------------------------------------------------ events --- */

static void new_folder(struct view *v);
static void rename_item(struct view *v, short i);
static void information(struct view *v);
static void format_floppy(char drive);
static void throw_away(struct view *v);
static void empty_trash(void);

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
    char *to = copy_text(text, "[4][NobuOS, milestone 33|For the Atari STE.|");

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
    case OPEN_WITH:
        if (is_folder(v) && only_chosen(v) >= 0 && v->items[only_chosen(v)]->kind == DOCUMENT)
            open_document(v, v->items[only_chosen(v)], 1);
        break;
    case DRIVES: show_drives(); break;
    case NEW:
        if (is_folder(v))
            new_folder(v);
        break;
    case RENAME:
        if (is_folder(v) && count_chosen(v) == 1)
            rename_item(v, v->chosen);
        break;
    case INFO:
        if (v && v->chosen >= 0)
            information(v);
        break;
    case THROW:
        if (is_folder(v) && v->chosen >= 0)
            throw_away(v);
        break;
    case EMPTY:
        if (trash_full)
            empty_trash();
        break;
    case FORMAT:
        if (floppy_of(v))
            format_floppy(floppy_of(v));
        break;
    default:
        if (item >= BY_NAME && item < BY_NAME + 4)
            sort_by(item - BY_NAME);
    }
}

/* The arrows go from one item to the next. */
static void go_by_key(struct view *v, short by)
{
    short to = v->chosen < 0 ? 0 : v->chosen + by;

    if (to < 0 || to >= v->n)
        return;
    choose(v, to);
    bring_in(v, to);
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
    else if (c == 14)
        chosen_from_menu(NEW);
    else if (c == 9 && k != 0x0F09)         /* not Tab */
        chosen_from_menu(INFO);
    else if (c == 127)
        chosen_from_menu(THROW);
    else if (k == 0x3C00)
        chosen_from_menu(RENAME);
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
    short trash;                            /* a window with the trash, or the can */
    short program;                          /* `item` is a program that can open what is carried */
    char path[128];                         /* "": it cannot go there */
};

/* The one item that is carried, or -1.  What is lit below it is chosen, too, but not carried. */
static short only_carried(const struct view *v)
{
    short one = -1;

    for (short i = 0; i < v->n; i++)
        if (v->items[i]->was) {
            if (one >= 0)
                return -1;
            one = i;
        }
    return one;
}

static void find_target(const struct view *from, short x, short y, struct target *t)
{
    const struct item *it;

    t->v = 0;
    t->item = -1;
    t->trash = t->program = 0;
    t->path[0] = 0;
    aes_in[0] = x;
    aes_in[1] = y;
    if (!aes(106)) {
        t->dock = find(desk, x, y);
        if (t->dock != DOCK_FOLDER && t->dock != DOCK_TRASH)
            t->dock = 0;
        t->trash = t->dock == DOCK_TRASH;
        return;
    }
    t->dock = 0;
    t->v = view_at(x, y);
    if (!t->v)
        return;
    if (is_trash(t->v)) {
        t->trash = 1;
        return;
    }
    t->item = item_at(t->v, x, y);
    it = t->item < 0 ? 0 : t->v->items[t->item];
    if (!t->v->path[0]) {                   /* the drives */
        if (it) {
            t->path[0] = it->name[copy_length(it->name) - 1];
            copy_text(t->path + 1, ":\\");
        }
        return;
    }
    if (it && it->kind == PROGRAM && !it->was && is_folder(from) && only_carried(from) >= 0 &&
        from->items[only_carried(from)]->kind == DOCUMENT) {
        t->program = 1;                     /* a document over a program: it opens with it */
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

/* Control or Alternate, or another drive: copy.  Else it moves, and always out of the trash. */
static int copies(const struct view *from, const struct target *t, short keys)
{
    return t->path[0] && (keys & 12 || (!is_trash(from) && t->path[0] != from->path[0]));
}

static void carry(struct view *from, const char *to, int copy);
static void start_with(const char *program, const struct view *v, const struct item *it);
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
    if (target->program) {
        static char program[142];

        copy_text(copy_text(program, target->v->path), target->v->items[target->item]->name);
        start_with(program, v, v->items[only_carried(v)]);
    } else if (target->trash) {
        if (!is_trash(v))
            throw_away(v);
    } else if (target->path[0]) {
        carry(v, target->path, copies(v, target, keys));
    }
}

/* --------------------------------------------------------- copying, moving --- */

static struct copying job;
static const char *doing;                   /* the title of its questions */

static void draw_progress(short n) { draw_form(progress, n, 0); }

/* Has somebody pressed Esc or clicked on Cancel in the box? */
static short cancelled(void)
{
    short what;

    aes_in[0] = MU_KEYBD | MU_BUTTON | MU_TIMER;
    aes_in[1] = aes_in[2] = aes_in[3] = 1;
    aes_in[14] = aes_in[15] = 0;
    what = aes(25);
    return (what & MU_KEYBD && ((aes_out[5] & 0xFF) == 27 || aes_out[5] == 0x6100)) ||
           (what & MU_BUTTON && find(progress, aes_out[1], aes_out[2]) == P_CANCEL);
}

/* The number and the bar; with `draw` also on the screen */
static void show_percent(u16 now, short draw)
{
    static u16 percent;

    if (!draw || now != percent) {
        char *to = (char *)progress[P_PERCENT].spec;
        struct rect r = { 0, progress[0].y + progress[P_BAR].y, 0, progress[P_BAR].h };

        percent = now;
        for (short i = now < 10 ? 2 : now < 100; i > 0; i--)
            *to++ = ' ';
        copy_text(append_number(to, now), "%");
        r.w = -progress[P_BAR].w;
        r.x = progress[0].x + progress[P_BAR].x - r.w;
        progress[P_BAR].w = (u16)((u16)(progress[P_FRAME].w - 2) * now) / 100;
        r.w += progress[P_BAR].w;           /* only what has come to it */
        if (draw) {
            draw_progress(P_PERCENT);
            if (r.w > 0)
                draw_form(progress, P_BAR, &r);
        }
    }
}

/* Name and number of the file, and how far everything is.  -> 1 if it is cancelled */
static short show_progress(struct copying *c, const char *name)
{
    static u16 file;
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
    show_percent(least(now, 100), name != 0);
    return name && cancelled();
}

/* Show the box with a title and what is in it, or take it away for 0. */
static void progress_box(const char *on)
{
    static struct rect r;

    if (on) {
        copy_text(((struct text_info *)progress[P_TITLE].spec)->text, on);
        progress[P_BAR].x = progress[P_FRAME].x + 1;
        progress[P_BAR].y = progress[P_FRAME].y + 1;
        progress[P_BAR].h = progress[P_FRAME].h - 2;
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
 * A form with a title and up to three lines divided by |, which it cuts apart.  With `check`
 * there is a box to check, with that label, which starts and comes back as 1 or 0.
 * Up to three answers; those that are 0 are not there.     -> the answer, from 1 up
 */
static short form(const char *title, char *text, const char *label, short *check, const char *const *answers, short standard)
{
    static char empty[1];
    short button;
    struct rect r;

    copy_text(((struct text_info *)question[Q_TITLE].spec)->text, title);
    for (short i = 0; i < 3; i++) {
        question[Q_LINES + i].spec = (long)(*text ? text : empty);
        while (*text && *text != '|')
            text++;
        if (*text)
            *text++ = 0;
    }
    for (short i = 0; i < 3; i++) {
        question[Q_FIRST + i].spec = (long)answers[i];
        question[Q_FIRST + i].state = 0;
        question[Q_FIRST + i].flags = (answers[i] ? SELECTABLE | EXIT : HIDETREE) | (i + 1 == standard ? DEFAULT : 0) | (i == 2 ? LASTOB : 0);
    }
    for (short i = Q_CHECK; i <= Q_LABEL; i++)
        question[i].flags = check ? TOUCHEXIT : HIDETREE;
    question[Q_LABEL].spec = (long)label;
    question[Q_CHECK].state = check && *check ? CHECKED : 0;

    r = center(question);
    for (;;) {
        aes_in[0] = 0;
        aes_from[0] = question;
        button = aes(50) & 0x7FFF;
        if (button != Q_CHECK && button != Q_LABEL)
            break;
        question[Q_CHECK].state ^= CHECKED;
        *check = question[Q_CHECK].state != 0;
        draw_form(question, Q_CHECK, 0);
        wait_release();
    }
    dial(3, &r);
    return button - Q_FIRST + 1;
}

/*
 * A question about one of several files.  `all` comes back as 1 if the answer is for the
 * others, too; 0 for it: there are no others.
 * -> 1 for the first answer, COPY_SKIP or COPY_CANCEL
 */
static short ask_each(char *text, const char *first_answer, short standard, short *all)
{
    const char *const answers[3] = { first_answer, "Skip", "Cancel" };

    return form(doing, text, " Apply to All", all, answers, standard);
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

/* An error that ended everything before it began */
static void trouble(long error)
{
    static char text[140];

    copy_text(reason(copy_text(text, "[1]["), job.trouble, error, 0), "][ OK ]");
    alert(text);
}

/* How much something is, with all that is inside */
struct sum { u32 files, folders, bytes; };

/* "2 files, 1 folder|1234 bytes (2 KB)" */
static char *append_sum(char *to, const struct sum *sum)
{
    to = append_count(to, sum->files, "file");
    if (sum->folders)
        to = append_count(copy_text(to, ", "), sum->folders, "folder");
    *to++ = '|';
    return append_bytes(to, sum->bytes);
}

/* Add what is chosen in window v and is in the folder `path`; without v all that is there. */
static long measure(const struct view *v, const char *path, struct sum *sum)
{
    long r;

    copy_text(job.from, path);
    job.to[0] = 0;
    job.move = 0;
    r = copy_begin(&job);
    if (!r && !v)
        r = copy_list_all(&job);
    for (short i = 0; v && i < v->n && !r; i++)
        if (is_chosen(v, i) && (!is_trash(v) || v->items[i]->drive == path[0]))
            r = copy_list(&job, v->items[i]->name);
    if (!r)
        r = copy_measure(&job);
    for (short i = 0; i < job.n && !r; i++)
        sum->folders += (job.list[i].attribute & 0x10) != 0;
    if (!r) {
        sum->files += job.files;
        sum->bytes += job.bytes;
    }
    copy_end(&job);
    return r;
}

/* From job.from; then a list, and erase() with the error so far */
static long begin_erasing(void)
{
    job.to[0] = 0;
    job.move = 1;
    job.ask = ask_copy;
    doing = "Deleting";
    skip_all = skipped = 0;
    return copy_begin(&job);
}

static long erase(long r)
{
    if (!r)
        r = copy_measure(&job);
    if (r)
        trouble(r);
    else
        r = copy_erase(&job);
    copy_end(&job);
    return r;
}

/* What is chosen in a window and is in the folder `path`.  With `apart` names that are taken
   get a number.   -> 1 if something may have changed */
static int carry_from(struct view *from, const char *path, const char *to, int copy, int apart)
{
    long r;
    int go = 0;

    if (!copy && copy_equal(path, to))
        return 0;                           /* it is there */
    copy_text(job.from, path);
    copy_text(job.to, to);
    job.move = !copy;
    job.apart = apart;
    doing = copy ? "Copying" : "Moving";
    job.ask = ask_copy;
    job.show = show_progress;
    graf_mouse(2);
    r = copy_begin(&job);
    for (short i = 0; i < from->n && !r; i++)
        if (is_chosen(from, i) && (!is_trash(from) || from->items[i]->drive == path[0]))
            r = copy_list(&job, from->items[i]->name);
    if (!r)
        r = copy_check(&job);
    graf_mouse(0);
    if (r) {
        static char text[140];

        copy_text(reason(copy_text(text, "[1]["), job.trouble, r, 0), "][ OK ]");
        copy_end(&job);
        alert(text);
        return 0;
    }
    skip_all = skipped = 0;
    if (agreed()) {
        go = 1;
        if (job.same)
            graf_mouse(2);
        else {
            show_progress(&job, 0);
            progress_box(doing);
        }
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
    return go;
}

/* Is something chosen in the trash that is on this drive? */
static int chosen_on(const struct view *v, char drive)
{
    for (short i = 0; i < v->n; i++)
        if (is_chosen(v, i) && v->items[i]->drive == drive)
            return 1;
    return 0;
}

/* Windows that show the trash, and the can in the dock */
static void reload_trash(void)
{
    for (short i = 0; i < MOST; i++)
        if (views[i].handle && is_trash(&views[i]))
            reload(&views[i]);
    trash_changed();
}

/* Copy or move what is chosen in a window to the folder `to`. */
static void carry(struct view *from, const char *to, int copy)
{
    char here = from->path[0], path[20];
    int go = 0, out = is_trash(from);

    if (!out)
        go = carry_from(from, from->path, to, copy, 0);
    for (char drive = 'C'; out && drive <= 'P'; drive++)
        if (chosen_on(from, drive)) {
            trash_of(path, drive);
            go |= carry_from(from, path, to, copy, 0);
        }
    if (!go)
        return;
    graf_mouse(2);
    if (!out && !copy && here != to[0])
        reload_drive(here);
    reload_drive(to[0]);
    if (out)
        reload_trash();
    graf_mouse(0);
}

/* --------------------------------------------------------------- the trash --- */

/* The folder for the trash of a hard disk, which is made when it is needed.   -> is it there? */
static int make_trash(char drive)
{
    char path[20];

    if (has_trash(drive))
        return 1;
    trash_of(path, drive)[-1] = 0;
    return Dcreate(path) == 0 && Fattrib(path, 1, 0x12) >= 0;
}

/* What is chosen goes to the trash.  Where there is none it is deleted, after a question. */
static void throw_away(struct view *v)
{
    static const char *const answers[3] = { 0, "Cancel", "Delete" };
    static char text[100];
    char drive = v->path[0], to[20], *end;
    int go;
    long r;

    if (drive > 'B' && make_trash(drive)) {
        trash_of(to, drive);
        go = carry_from(v, v->path, to, 0, 1);
    } else {
        short n = count_chosen(v);

        end = n > 1 ? append_count(text, n, "item") : copy_text(text, v->items[v->chosen]->name);
        end = copy_text(end, "|Drive ");
        *end++ = drive;
        copy_text(end, n > 1 ? " has no trash:|they are deleted for good." : " has no trash:|it is deleted for good.");
        if (settings->value[S_ASK] && form("Deleting", text, 0, 0, answers, 2) != 3)
            return;
        copy_text(job.from, v->path);
        graf_mouse(2);
        r = begin_erasing();
        for (short i = 0; i < v->n && !r; i++)
            if (is_chosen(v, i))
                r = copy_list(&job, v->items[i]->name);
        erase(r);
        graf_mouse(0);
        go = 1;
    }
    if (!go)
        return;
    graf_mouse(2);
    reload_drive(drive);
    reload_trash();
    graf_mouse(0);
}

/* Everything in it is deleted, on all drives, after one question. */
static void empty_trash(void)
{
    static const char *const answers[3] = { 0, "Cancel", "Empty" };
    static char text[100];
    struct sum sum = { 0, 0, 0 };
    char *to;
    long r = 0;
    u32 drives = Drvmap(), had = 0;

    graf_mouse(2);
    for (char drive = 'C'; drive <= 'P' && !r; drive++)
        if (drives >> (drive - 'A') & 1 && has_trash(drive)) {
            char path[20];

            had |= 1UL << (drive - 'A');
            trash_of(path, drive);
            r = measure(0, path, &sum);
        }
    graf_mouse(0);
    if (r) {
        trouble(r);
        return;
    }
    to = append_sum(text, &sum);
    copy_text(to, "|are deleted for good.");
    if (settings->value[S_ASK] && form("Empty the trash", text, 0, 0, answers, 2) != 3)
        return;
    graf_mouse(2);
    for (char drive = 'C'; drive <= 'P'; drive++)
        if (had >> (drive - 'A') & 1) {
            char *end = trash_of(job.from, drive);

            r = begin_erasing();
            if (!r)
                r = copy_list_all(&job);
            r = erase(r);
            end[-1] = 0;
            Ddelete(job.from);              /* the next thing makes it again */
            reload_drive(drive);
            if (r)
                break;
        }
    reload_trash();
    graf_mouse(0);
}

/* The right button on something in the dock */
static void right_click(short x, short y)
{
    struct popup menu = { popup, 0, 1, 0, 0 }, chosen;

    aes_in[0] = x;
    aes_in[1] = y;
    if (aes(106) || find(desk, x, y) != DOCK_TRASH) {
        aes_set(0, 1, 3, 0, 0, 0);          /* nothing: until it is let go */
        aes(21);
        return;
    }
    popup[1].state = trash_full ? 0 : DISABLED;
    light(DOCK_TRASH, 1);
    aes_in[0] = x;
    aes_in[1] = desk[ROOT].y + desk[DOCK].y - popup[0].h - 3;
    aes_from[0] = &menu;
    aes_from[1] = &chosen;
    x = aes(36);
    light(DOCK_TRASH, 0);
    if (x)
        empty_trash();
}

/* ---------------------------------------------------------------- renaming --- */

/* A name being changed, in a white box where it was */
static struct {
    struct rect box, seen;                  /* seen: what of it is inside the window */
    struct object tree[2];                  /* the box, and the letters in it */
    struct text_info text;
    char shown[14];                         /* with spaces up to the end */
    short x, y, w;                          /* the letters: a corner, and how wide one is */
    char name[14];
    short at, drawn, all;                   /* the cursor, where it is on the screen; `all`: */
} edit;                                     /*   what is typed replaces the name up to the point */

static void upright(short x)
{
    corners(x, edit.y, x, edit.y + small - 1);
    vdi(6, 2, 0);
}

/* The letters and the cursor.  Every point is drawn once, so nothing flickers. */
static void show_name(void)
{
    short n = copy_length(edit.name), stem = 0;

    graf_mouse(256);
    vdi1(17, 0);                            /* white: the cursor where it was */
    upright(edit.x + edit.drawn * edit.w - 1);
    vdi1(17, 1);
    for (short i = 0; i < 12; i++)
        edit.shown[i] = i < n ? edit.name[i] : ' ';
    draw_form(edit.tree, 1, &edit.seen);
    while (edit.name[stem] && edit.name[stem] != '.')
        stem++;
    if (edit.all && stem) {
        vdi1(32, 3);
        vdi1(25, 1);
        corners(edit.x - 1, edit.y, edit.x + stem * edit.w - 1, edit.y + small - 1);
        vdi(114, 2, 0);
        vdi1(32, 1);
    } else {
        upright(edit.x + edit.at * edit.w - 1);
    }
    edit.drawn = edit.at;
    graf_mouse(257);
}

/* Is it the beginning of a name with up to eight and three letters? */
static int may_be(const char *s)
{
    short n = 0, most_n = 8;

    for (; *s; s++) {
        if (*s == '.') {
            if (most_n == 3 || !n)
                return 0;
            most_n = 3;
            n = 0;
        } else if (++n > most_n) {
            return 0;
        }
    }
    return 1;
}

/* Put a letter in, unless it cannot be there. */
static void type(char c)
{
    static const char never[] = "\"*+,/:;<=>?[\\]|";
    char was[14];
    short n, stem = 0, at = edit.at;

    if (c >= 'a' && c <= 'z')
        c -= 32;
    if ((unsigned char)c <= ' ')
        return;
    for (const char *s = never; *s; s++)
        if (*s == c)
            return;
    copy_text(was, edit.name);
    if (edit.all) {
        while (edit.name[stem] && edit.name[stem] != '.')
            stem++;
        copy_text(edit.name, was + stem);
        edit.at = 0;
    }
    n = copy_length(edit.name);
    for (short i = n; i >= edit.at; i--)
        edit.name[i + 1] = edit.name[i];
    edit.name[edit.at++] = c;
    if (n < 12 && may_be(edit.name)) {
        edit.all = 0;
        return;
    }
    copy_text(edit.name, was);
    edit.at = at;
}

static void take_out(short at)
{
    for (; edit.name[at]; at++)
        edit.name[at] = edit.name[at + 1];
}

/* Let the name of an item be changed; it is in `name`, and it comes back there.
   -> 1 for Return or a click elsewhere, 0 for Esc.  The box stays on the screen. */
static int edit_name(const struct view *v, short i, char *name)
{
    struct rect in = wind_get(v->handle, 4);
    short going = 1, taken = 1;

    edit.box = (struct rect){ in.x + v->tree[i + 1].x + 1, in.y + v->tree[i + 1].y + 19, cell_w - 2, small + 4 };
    edit.w = small == 8 ? 8 : 6;
    edit.x = edit.box.x + 3;
    edit.y = edit.box.y + 2;
    edit.seen = in;
    common(&edit.box, &edit.seen);
    put(edit.tree, G_BOX, BOX_SPEC(0, 1, COLORS(1, 1, 0, 0, 0)), edit.box.x, edit.box.y, edit.box.w, edit.box.h);
    put(&edit.tree[1], G_TEXT, (long)&edit.text, 3, 2, 12 * edit.w, small);
    edit.tree[0].next = -1;
    edit.tree[0].head = edit.tree[0].tail = 1;
    edit.tree[1].next = 0;
    edit.tree[1].flags = LASTOB;
    edit.text.text = edit.shown;
    edit.text.template = edit.text.valid = edit.shown + 12;
    edit.text.font = 5;
    edit.text.colors = COLORS(1, 1, 1, 0, 0);
    edit.text.text_length = 13;
    copy_text(edit.shown, "            ");
    copy_text(edit.name, name);
    edit.at = edit.drawn = 0;
    edit.all = 1;
    while (edit.name[edit.at] && edit.name[edit.at] != '.')
        edit.at++;

    wind_update(1);
    wind_update(3);
    corners(in.x, in.y, in.x + in.w - 1, in.y + in.h - 1);
    intin[0] = 1;
    vdi(129, 2, 1);
    draw_form(edit.tree, 0, &edit.seen);
    do {
        short what, x, y;
        u16 k;
        char c;

        show_name();
        aes_in[0] = MU_KEYBD | MU_BUTTON;
        aes_in[1] = aes_in[2] = aes_in[3] = 1;
        what = aes(25);
        k = aes_out[5];
        c = k;
        x = aes_out[1] - edit.box.x;
        y = aes_out[2] - edit.box.y;
        if (what & MU_BUTTON) {
            if (x < 0 || y < 0 || x >= edit.box.w || y >= edit.box.h) {
                going = 0;
            } else {
                edit.at = least((u16)most(x - 3 + (edit.w >> 1), 0) / (u16)edit.w, copy_length(edit.name));
                edit.all = 0;
            }
            wait_release();
            continue;
        }
        if (c == 13)
            going = 0;
        else if (c == 27 || k == 0x6100)
            going = taken = 0;
        else if (k == 0x4B00 || k == 0x4D00 || k == 0x4800 || k == 0x4700 || k == 0x5000) {
            short stem = edit.at;

            edit.at = k == 0x4B00 ? most(edit.all ? 0 : stem - 1, 0) : k == 0x4D00 ? least(stem + !edit.all, copy_length(edit.name))
                      : k == 0x5000 ? copy_length(edit.name) : 0;
            edit.all = 0;
        } else if (c == 8 || c == 127) {
            if (edit.all) {
                for (; edit.at; edit.at--)
                    take_out(0);
                edit.all = 0;
            } else if (c == 127) {
                take_out(edit.at);
            } else if (edit.at) {
                take_out(--edit.at);
            }
            if (!may_be(edit.name))         /* the point has gone, and the rest is too long */
                edit.name[8] = 0;
            edit.at = least(edit.at, copy_length(edit.name));
        } else {
            type(c);
        }
    } while (going);
    intin[0] = 0;
    corners(0, 0, 0, 0);
    vdi(129, 2, 1);
    wind_update(2);
    wind_update(0);
    for (short n = copy_length(edit.name); n && edit.name[n - 1] == '.'; n--)
        edit.name[n - 1] = 0;
    if (!edit.name[0] || edit.name[0] == '.' || !taken)
        return 0;
    copy_text(name, edit.name);
    return 1;
}

/* Windows that show something inside a folder with another name now: `old` and `path` end
   with a backslash. */
static void follow(const char *old, const char *path)
{
    static char is[256];
    short n = copy_length(old);

    for (short i = 0; i < MOST; i++) {
        short k = 0;

        if (!views[i].handle)
            continue;
        while (k < n && views[i].path[k] == old[k])
            k++;
        if (k < n)
            continue;
        copy_text(copy_text(is, path), views[i].path + n);
        if (copy_length(is) < 128)
            copy_text(views[i].path, is);
    }
}

/* An error that the system has not told already */
static void tell(const char *name, long error)
{
    static char text[140];

    if (error > -32)
        return;
    copy_text(reason(copy_text(text, "[1]["), name, error, 0), "][ OK ]");
    alert(text);
}

static void rename_item(struct view *v, short i)
{
    static char old[144], path[144];
    char name[14], was[14];
    int folder = v->items[i]->kind == FOLDER;

    bring_in(v, i);
    copy_text(was, v->items[i]->name);
    copy_text(name, was);
    for (;;) {
        int taken = edit_name(v, i, name) && by_name(name, was);
        long r;

        if (!taken) {
            draw_item(v, i);
            return;
        }
        copy_text(copy_text(old, v->path), was);
        copy_text(copy_text(path, v->path), name);
        graf_mouse(2);
        r = Frename(old, path);
        if (!r) {
            if (folder) {
                old[copy_length(old) + 1] = 0;
                old[copy_length(old)] = '\\';
                path[copy_length(path) + 1] = 0;
                path[copy_length(path)] = '\\';
                follow(old, path);
            }
            reload_drive(v->path[0]);
        }
        graf_mouse(0);
        if (!r) {
            choose_name(v, name);
            return;
        }
        draw_item(v, i);                    /* until now the new name has been there */
        tell(name, r);
        if (r != -36)
            return;
    }
}

/* It is made at once, and its name can be changed. */
static void new_folder(struct view *v)
{
    static struct dta d;
    static char path[144];
    char name[14];
    long r = 0;

    Fsetdta(&d);
    copy_text(name, "FOLDER");
    for (char digit = '2'; digit <= '9' + 1; digit++) {
        copy_text(copy_text(path, v->path), name);
        r = Fsfirst(path, 0x16);
        if (r || digit > '9')
            break;
        copy_text(name + 6, "_2");
        name[7] = digit;
    }
    if (r == -33) {
        graf_mouse(2);
        r = Dcreate(path);
        if (!r)
            reload_drive(v->path[0]);
        graf_mouse(0);
        if (r == -36)
            alert("[1][There is no room here|for another folder.][ OK ]");
        else if (!r && v->handle && choose_name(v, name) >= 0)
            rename_item(v, v->chosen);
    }
}

/* ------------------------------------------------------------- information --- */

/* "Dec 29, 2026, 15:22", or 3:22 PM */
static char *append_date(char *to, u16 date, u16 time)
{
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    u16 month = (date >> 5 & 15) - 1, minute = time >> 5 & 63, hour = time >> 11;
    int half = settings->value[S_12H];

    for (short i = 0; i < 3; i++)
        *to++ = month < 12 ? months[month * 3 + i] : '?';
    *to++ = ' ';
    to = copy_text(append_number(to, date & 31), ", ");
    to = copy_text(append_number(to, (date >> 9) + 1980), ", ");
    to = append_number(to, half ? hour % 12 ? hour % 12 : 12 : hour);
    *to++ = ':';
    if (minute < 10)
        *to++ = '0';
    to = append_number(to, minute);
    return half ? copy_text(to, hour < 12 ? " AM" : " PM") : to;
}

/* What is chosen: a file, which can be protected here; a folder or several things with
   everything inside; or a drive */
static void information(struct view *v)
{
    static char text[140], path[144];
    static const char *const change[3] = { 0, "Cancel", "OK" }, *const only[3] = { 0, 0, "OK" };
    const struct item *it = v->items[v->chosen];
    short several = count_chosen(v), locked, was;
    char *to = copy_text(text, it->name);

    if (!v->path[0]) {
        u32 space[4], kb[2];
        long r;

        graf_mouse(2);
        r = Dfree(space, (it->name[copy_length(it->name) - 1] & 0x5F) - 'A' + 1);
        graf_mouse(0);
        if (r)
            return;
        for (short i = 0; i < 2; i++)
            kb[i] = in_kb(space[i], space);
        to = copy_text(append_size(copy_text(to, "|"), kb[1]), " for files|");
        copy_text(append_size(to, kb[0]), " free");
        form("Information", text, 0, 0, only, 3);
        return;
    }
    if (several == 1 && it->kind != FOLDER) {
        copy_text(folder_of(path, v, it), it->name);
        was = Fattrib(path, 0, 0);
        if (was < 0) {
            tell(it->name, was);
            return;
        }
        *to++ = '|';
        to = append_bytes(to, it->size);
        *to++ = '|';
        append_date(to, it->date, it->time);
        locked = was & 1;
        if (form("Information", text, " Read only", &locked, change, 3) == 3 && locked != (was & 1))
            tell(it->name, Fattrib(path, 1, (was & 0x26) | locked));
        return;
    }
    {
        struct sum sum = { 0, 0, 0 };
        long r = 0;

        graf_mouse(2);
        if (!is_trash(v))
            r = measure(v, v->path, &sum);
        for (char drive = 'C'; is_trash(v) && drive <= 'P' && !r; drive++)
            if (chosen_on(v, drive)) {
                trash_of(path, drive);
                r = measure(v, path, &sum);
            }
        graf_mouse(0);
        if (r) {
            trouble(r);
            return;
        }
        if (several > 1)
            to = append_count(text, several, "item");
        else
            sum.folders--;
        *to++ = '|';
        append_sum(to, &sum);
        form("Information", text, 0, 0, only, 3);
    }
}

/* -------------------------------------------------------------- formatting --- */

static short ask_format(struct formatting *f, long error)
{
    static char text[70];
    char *to = copy_text(text, "[1][Drive ");

    *to++ = 'A' + f->drive;
    copy_text(to, error == -13 ? " is protected.][Cancel|Retry]" : " empty or read error.][Cancel|Retry]");
    return alert_with(2, text) == 2;
}

/* Only one thing at a time, the percentage or a look at the mouse and the keys: with both the
   next track would have to wait for another turn of the disk.   -> 1 if it is cancelled */
static short show_format(struct formatting *f, short track)
{
    (void)f;
    if (track & 1)
        return cancelled();
    show_percent((u16)((track + 2) * 100) / FORMAT_TRACKS, 1);
    return 0;
}

static void format_floppy(char drive)
{
    static struct formatting f;
    static char text[140];
    char *to = copy_text(((struct text_info *)format_tree[F_TITLE].spec)->text, "Format drive ");
    struct rect r;
    long error;

    *to++ = drive;
    *to = 0;
    format_tree[F_CANCEL].state = format_tree[F_OK].state = 0;
    format_tree[F_720].state = SELECTED;
    format_tree[F_360].state = 0;
    r = center(format_tree);
    aes_in[0] = 0;
    aes_from[0] = format_tree;
    error = aes(50) & 0x7FFF;
    dial(3, &r);
    if (error != F_OK)
        return;
    f.drive = drive - 'A';
    f.sides = format_tree[F_360].state & SELECTED ? 1 : 2;
    f.ask = ask_format;
    f.show = show_format;
    if (Mediach(f.drive) < 0)               /* with a single drive, the right disk has to be in it */
        return;
    to = copy_text((char *)progress[P_NAME].spec, "Drive ");
    *to++ = drive;
    *to = 0;
    copy_text((char *)progress[P_COUNT].spec, f.sides == 2 ? "        720 KB" : "        360 KB");
    show_percent(0, 0);
    progress_box("Formatting");
    error = format_disk(&f);
    progress_box(0);
    graf_mouse(2);
    if (!error)
        reload_drive(drive);
    graf_mouse(0);
    if (error == FORMAT_MEMORY) {
        alert("[1][There is not enough memory.][ OK ]");
    } else if (error && f.written) {        /* otherwise it is as it was */
        alert(error == FORMAT_USELESS ? "[1][This disk is bad where|its folders would be.|It cannot be used.][ OK ]"
                                      : "[1][The disk is not finished.|It has to be formatted|before it can be used.][ OK ]");
    } else if (!error && f.bad) {
        copy_text(append_size(copy_text(text, "[1][The disk is formatted.|"), f.bad), " are bad and will|not be used.][ OK ]");
        alert(text);
    }
}

static void click(short x, short y, short keys)
{
    struct view *v = view_at(x, y);
    short n, alone, again;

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
    again = is_chosen(v, n) && !alone && is_folder(v) &&  /* the name of the one that is chosen */
            y >= v->tree[0].y + v->tree[n + 1].y + v->items[n]->icon.mono.text_y;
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
    else if (again)
        rename_item(v, n);
}

static void new_settings(void);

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
    if (m[0] == SETTINGS_CHANGED)
        new_settings();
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

/* A number and a space */
static char *append_short(char *to, short n)
{
    if (n < 0) {
        *to++ = '-';
        n = -n;
    }
    to = append_number(to, n);
    *to++ = ' ';
    return to;
}

static void leave_state(void)
{
    short order[MOST], n = 0;
    char *to = copy_text(state, "[desktop]\r\nscreen=");

    for (short h = wind_get(0, 25).x; h > 0; h = wind_get(h, 20).w)
        if (view_of(h) && n < MOST)
            order[n++] = h;
    to = copy_text(append_short(to, width), "\r\nsort=");
    to = copy_text(append_short(to, sort), "\r\n");
    for (short i = 0; i < n; i++) {
        struct view *v = view_of(order[i]);
        struct rect at = wind_get(v->handle, 5);

        to = append_short(append_short(append_short(append_short(copy_text(to, "window="), at.x), at.y), at.w), at.h);
        to = append_short(append_short(append_short(to, v->top), v->n), v->chosen);
        to = copy_text(copy_text(to, v->path), "\r\n");
    }
    for (short i = 0; i < OPENS; i++)
        if (opens[i].program[0])
            to = copy_text(copy_text(copy_text(copy_text(copy_text(to, "open="), opens[i].kind), " "), opens[i].program), "\r\n");
    aes_in[0] = to - state + 1;
    aes_from[0] = state;
    aes(123);
}

/* If the line begins with `key`: what comes after it */
static const char *after(const char *line, const char *key)
{
    while (*key && *line == *key)
        line++, key++;
    return *key ? 0 : line;
}

static short read_short(const char **from)
{
    const char *s = *from;
    short n = 0, minus = *s == '-';

    s += minus;
    while (*s >= '0' && *s <= '9')
        n = n * 10 + (*s++ - '0');
    while (*s == ' ')
        s++;
    *from = s;
    return minus ? -n : n;
}

/* Up to the end of the line or a space, and not more than `most` letters */
static const char *read_word(const char *from, char *to, short most)
{
    while (*from > ' ' && most--)
        *to++ = *from++;
    *to = 0;
    while (*from > ' ')
        from++;
    return *from == ' ' ? from + 1 : from;
}

static void come_back(void)
{
    short was = width;

    aes_in[0] = sizeof state;
    aes_from[0] = state;
    if (aes(122) != 1 || !after(state, "[desktop]"))
        return;
    state[sizeof state - 1] = 0;
    for (const char *s = state; *s;) {
        const char *v;

        if ((v = after(s, "screen="))) {
            was = read_short(&v);
        } else if ((v = after(s, "sort="))) {
            sort = -1;
            sort_by(read_short(&v) & 3);
        } else if ((v = after(s, "open="))) {
            char kind[4], program[64];

            read_word(read_word(v, kind, 3), program, 63);
            if (program[0])
                remember(kind, program);
        } else if ((v = after(s, "window="))) {
            static char path[128];
            struct rect at;
            short top, n, chosen;
            struct view *view;

            at.x = read_short(&v);
            at.y = read_short(&v);
            at.w = read_short(&v);
            at.h = read_short(&v);
            top = read_short(&v);
            n = read_short(&v);
            chosen = read_short(&v);
            read_word(v, path, 127);
            view = open_view(path, was == width ? &at : 0);
            if (view) {
                view->top = top;
                arrange(view);
                if (view->n == n)
                    choose(view, chosen);
            }
            draw_waiting();
        }
        while (*s && *s++ != '\n')
            ;
    }
}

extern char resource[];
__asm__(".data\n\t.balign 4\n\t.globl resource\nresource: .incbin \"desktop.rsc\"\n\t.balign 4\n\t.text");

/* The cookie is behind a pointer that only the system may read. */
static void find_settings(void)
{
    long stack = Super(0L);
    const long *cookie = *(const long *const *)0x5A0;

    Super(stack);
    while (cookie[0] && cookie[0] != SETTINGS_COOKIE)
        cookie += 2;
    settings = (const struct settings *)cookie[1];
}

/* Something else was chosen in the System Settings.  Another resolution begins with another
   desktop, which finds the windows again. */
static void new_settings(void)
{
    struct rect all = { 0, 0, width, height };

    if (height == 200 && (settings->value[S_REZ] != 0) != (width == 640)) {
        ending = 1;
        return;
    }
    color_desk();
    dial(3, &all);
}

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
    format_tree = tree_of(FORMATTING);
    popup = tree_of(POPUP);
    if (height == 200) {                    /* the title is blue */
        short blue = width == 320 ? 4 : 2;

        ((struct text_info *)ask_tree[ASK_NAME].spec)->colors = COLORS(blue, 0, 0, 7, blue);
        ((struct text_info *)progress[P_TITLE].spec)->colors = COLORS(blue, 0, 0, 7, blue);
        ((struct text_info *)question[Q_TITLE].spec)->colors = COLORS(blue, 0, 0, 7, blue);
        ((struct text_info *)format_tree[F_TITLE].spec)->colors = COLORS(blue, 0, 0, 7, blue);
        progress[P_BAR].spec = BOX_SPEC(0, 0, COLORS(blue, 1, 0, 7, blue));
    } else {
        progress[P_BAR].spec = BOX_SPEC(0, 0, COLORS(1, 1, 0, 7, 1));
    }
    find_settings();
    build_desk();
    aes_in[0] = 1;
    aes_from[0] = menu;
    aes(30);
    graf_mouse(0);
    sort = -1;
    sort_by(settings->value[S_SORT] & 3);
    update_menu();
    come_back();
    while (!ending) {
        short what;

        aes_in[0] = MU_KEYBD | MU_BUTTON | MU_MESAG;
        aes_in[1] = 0x101;                  /* any button: not all of them up */
        aes_in[2] = 3;
        aes_in[3] = 0;
        aes_from[0] = m;
        what = aes(25);
        if (what & MU_MESAG)
            message(m);
        if (what & MU_KEYBD)
            key(aes_out[5]);
        else if (what & MU_BUTTON && !(what & MU_MESAG) && aes_out[3] & 2)
            right_click(aes_out[1], aes_out[2]);
        else if (what & MU_BUTTON && !(what & MU_MESAG))
            click(aes_out[1], aes_out[2], aes_out[4]);
        leave_state();                      /* so that it is what the settings file gets */
    }
    vdi(101, 0, 0);
    aes_in[0] = 0;
    aes_from[0] = menu;
    aes(30);
    aes(19);
    return 0;
}
