/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS - AES: the file selector.
 *
 * All drives are one click away, folders come first, and names are sorted.  A name with a
 * * or ? in it chooses which files are listed.  Everything can be done with keys:
 *
 *   up, down (with Shift: a page)   go through the list
 *   Return                          open the folder, or take the file
 *   Backspace, if no name is typed  the folder above
 *   Alternate and a letter          that drive
 *   Undo                            cancel
 */
#include "boot.h"
#include "../test/trap.h"
#include "../programs/objects.h"
#include "aes.h"

struct entry { char name[14]; u16 folder; u32 size; };
struct dta { char reserved[21], attribute; u16 time, date; u32 size; char name[14]; };

enum { ROOT, TITLE, PATH, LIST, BAR, NAME, CANCEL, OK, DRIVES };
enum { MOST_DRIVES = 16, SHOWN = 34, ESCAPE = 27 };

static struct object tree[DRIVES + MOST_DRIVES];
static char letters[MOST_DRIVES][2];         /* on the buttons of the drives */
static char path[128], wanted[13], shown[SHOWN + 1], typed[12];
static struct text_info title_info, path_info, name_info;
static struct entry *entries;
static short room, n_entries, top, lit;     /* lit: the one that is chosen, or -1 */
static short rows, row_height, origin_x, origin_y;

static short copy(char *to, const char *from, short most)
{
    short n = 0;

    while (n < most - 1 && from[n])
        to[n] = from[n], n++;
    to[n] = 0;
    return n;
}

static char big(char c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }

/* -------------------------------------------------------------- the folder --- */

/* Does a name fit something like *.PRG?  Both have at most one dot. */
static int fits(const char *name, const char *with)
{
    for (; *with && *with != '.'; with++) {
        if (*with == '*') {
            while (*name && *name != '.')
                name++;
            while (*with && *with != '.')
                with++;
            break;
        }
        if (!*name || *name == '.' || (*with != '?' && big(*with) != *name)) {
            if (*with != '?' || (*name && *name != '.'))
                return 0;
            continue;                       /* ? may also stand for nothing */
        }
        name++;
    }
    if (*name && *name != '.')
        return 0;
    if (*name)
        name++;
    if (*with)
        with++;
    for (; *with; with++) {
        if (*with == '*')
            return 1;
        if (*name && (*with == '?' || big(*with) == *name))
            name++;
        else if (*with != '?')
            return 0;
    }
    return !*name;
}

static int before(const struct entry *a, const struct entry *b)
{
    const char *s = a->name, *t = b->name;

    if (a->folder != b->folder)
        return a->folder;
    while (*s && *s == *t)
        s++, t++;
    return *s < *t;
}

/* Steps that get smaller: a thousand names in well under a second */
static void sort(void)
{
    static const short steps[] = { 701, 301, 132, 57, 23, 10, 4, 1 };

    for (u16 i = 0; i < 8; i++) {
        short step = steps[i];

        for (short k = step; k < n_entries; k++) {
            struct entry e = entries[k], *to = &entries[k];

            while (to - step >= entries && before(&e, to - step)) {
                *to = to[-step];
                to -= step;
            }
            *to = e;
        }
    }
}

/* Read the folder `path`. */
static void read_folder(void)
{
    static struct dta dta;
    void *old = (void *)Fgetdta();
    char all[132];
    long more;

    copy(all + copy(all, path, 128), "*.*", 4);
    n_entries = top = 0;
    lit = -1;
    Fsetdta(&dta);
    for (more = Fsfirst(all, 0x10); more >= 0 && n_entries < room; more = Fsnext()) {
        struct entry *e = &entries[n_entries];

        e->folder = (dta.attribute & 0x10) != 0;
        if (e->folder ? dta.name[0] == '.' && !dta.name[1] : !fits(dta.name, wanted))
            continue;
        copy(e->name, dta.name, 14);
        e->size = dta.size;
        n_entries++;
    }
    Fsetdta(old);
    sort();
}

/* ------------------------------------------------------------- what is seen --- */

static const u16 folder_picture[8] = { 0x0000, 0x7000, 0x8E00, 0x8100, 0x8100, 0x8100, 0xFF00, 0 };
static const u16 up_picture[8] = { 0x0000, 0x1000, 0x3800, 0x7C00, 0xFE00, 0, 0, 0 };
static const u16 down_picture[8] = { 0x0000, 0xFE00, 0x7C00, 0x3800, 0x1000, 0, 0, 0 };

/* A size, at the right end of 7 letters; large ones in KB */
static void size_text(u32 size, char to[8])
{
    short n = 7;
    char unit = 0;

    if (size > 99999) {
        size = (size + 1023) >> 10;
        unit = 'K';
    }
    for (short i = 0; i < 7; i++)
        to[i] = ' ';
    to[7] = 0;
    if (unit)
        to[--n] = unit;
    do {
        u32 both = size;                    /* the quotient fits: size is below 655360 */

        __asm__("divu.w #10,%0" : "+d"(both) : : "cc");
        to[--n] = '0' + (both >> 16);
        size = (u16)both;
    } while (size && n);
}

static void draw_row(short row)
{
    short number = top + row, x = origin_x + tree[LIST].x + 1, y = origin_y + tree[LIST].y + 1 + row * row_height;
    short w = tree[LIST].w - 2, in = (row_height - line_height()) >> 1;
    const struct entry *e = &entries[number];
    u16 on = number == lit, ink = on ? 0 : 1;
    char size[8];

    aes_rect(x, y, w, row_height, on ? accent_pen() : 0, SOLID, REPLACE);
    if (number >= n_entries)
        return;
    if (e->folder)
        one_color(x + 4, y + ((row_height - 8) >> 1), 16, 8, folder_picture, 1, 0, 0, ink);
    draw_letters(x + 16, y + in, e->name, text_length(e->name), ink, OVER);
    if (!e->folder) {
        size_text(e->size, size);
        draw_letters(x + w - 60, y + in, size, 7, ink, OVER);
    }
}

/* Where the slider is: *y from the top of its way, and its height */
static void slider(short *y, short *h)
{
    short way = tree[BAR].h - 2 * tree[BAR].w;

    *y = 0;
    *h = way;
    if (n_entries > rows) {
        *h = divide((u32)(u16)way * (u16)rows, n_entries);
        if (*h < 8)
            *h = 8;
        *y = divide((u32)(u16)(way - *h) * (u16)top, n_entries - rows);
    }
}

static void draw_bar(void)
{
    short x = origin_x + tree[BAR].x, y = origin_y + tree[BAR].y, w = tree[BAR].w, h = tree[BAR].h, at, high;

    aes_rect(x, y, w, h, 1, SOLID, REPLACE);
    aes_rect(x + 1, y + 1, w - 2, h - 2, 0, SOLID, REPLACE);
    if (n_entries <= rows)
        return;                             /* everything can be seen */
    one_color(x + 4, y + 4, 16, 6, up_picture, 1, 0, 0, 1);
    one_color(x + 4, y + h - 10, 16, 6, down_picture, 1, 0, 0, 1);
    slider(&at, &high);
    aes_rect(x + 1, y + w, w - 2, h - 2 * w, 1, 2, REPLACE);
    aes_rect(x + 1, y + w + at, w - 2, high, accent_pen(), SOLID, REPLACE);
}

static void draw_list(void)
{
    aes_hide();
    for (short row = 0; row < rows; row++)
        draw_row(row);
    draw_bar();
    aes_show(1);
}

/* The path, or only its end if it is long */
static void show_path(void)
{
    char all[144];
    short n = copy(all, path, 128);

    n += copy(all + n, wanted, 13);
    copy(shown, n > SHOWN ? all + n - SHOWN : all, SHOWN + 1);
    if (n > SHOWN)
        shown[0] = shown[1] = shown[2] = '.';
}

static void draw_path(void)
{
    aes_hide();
    aes_rect(origin_x + tree[PATH].x, origin_y + tree[PATH].y, tree[PATH].w, tree[PATH].h, 0, SOLID, REPLACE);
    objc_draw(tree, PATH, 0);
    aes_show(1);
}

/* ------------------------------------------------------------- what happens --- */

/* README.TXT <-> README  TXT, as the field has it */
static void to_field(const char *name)
{
    short n = 0;

    while (*name && *name != '.' && n < 8)
        typed[n++] = *name++;
    while (*name && *name != '.')
        name++;
    if (*name && name[1]) {
        name++;
        while (n < 8)
            typed[n++] = ' ';
        while (*name && n < 11)
            typed[n++] = *name++;
    }
    typed[n] = 0;
}

static void from_field(char *name)
{
    short n = 0, k = 0;

    for (; n < 8 && typed[n]; n++)
        if (typed[n] != ' ')
            name[k++] = typed[n];
    if (n == 8 && typed[8]) {
        name[k++] = '.';
        for (; typed[n]; n++)
            if (typed[n] != ' ')
                name[k++] = typed[n];
    }
    name[k] = 0;
}

static short at;                            /* the cursor in the name */

/* Another name in the field */
static void show_name(const char *name)
{
    objc_edit(tree, NAME, 0, &at, 3);
    to_field(name);
    objc_draw(tree, NAME, 0);
    objc_edit(tree, NAME, 0, &at, 1);
}

/* Choose an entry, and bring it into view. */
static void light(short number)
{
    short was = lit, old_top = top;

    if (number < 0 || number >= n_entries)
        return;
    lit = number;
    if (lit < top)
        top = lit;
    if (lit >= top + rows)
        top = lit - rows + 1;
    if (top != old_top) {
        draw_list();
    } else if (was != lit) {
        aes_hide();
        if (was >= top && was < top + rows)
            draw_row(was - top);
        draw_row(lit - top);
        aes_show(1);
    }
    if (!entries[lit].folder)
        show_name(entries[lit].name);
}

static void scroll_to(short to)
{
    short most = n_entries - rows;

    if (to > most)
        to = most;
    if (to < 0)
        to = 0;
    if (to == top)
        return;
    top = to;
    draw_list();
}

/* The folder has changed: show it. */
static void enter(void)
{
    show_path();
    draw_path();
    read_folder();
    set_clip(0, 0, 640, 400);               /* a disk may have asked something meanwhile */
    draw_list();
}

/* To the folder above.  -> 0 if there is none */
static int go_up(void)
{
    short n = text_length(path) - 1;

    if (n <= 2)
        return 0;
    while (path[n - 1] != '\\')
        n--;
    path[n] = 0;
    enter();
    return 1;
}

static void go_into(const char *name)
{
    short n = text_length(path);

    if (name[0] == '.') {
        go_up();
    } else if (n + text_length(name) < 126) {
        n += copy(path + n, name, 14);
        path[n++] = '\\';
        path[n] = 0;
        enter();
    }
}

static void to_drive(short drive)
{
    for (short n = DRIVES; n < DRIVES + MOST_DRIVES; n++) {
        if (!(tree[n].flags & HIDETREE))
            objc_change(tree, n, letters[n - DRIVES][0] == 'A' + drive ? SELECTED : 0, 1);
        if (tree[n].flags & LASTOB)
            break;
    }
    path[0] = 'A' + drive;
    path[1] = ':';
    path[2] = '\\';
    path[3] = 0;
    enter();
}

static int has_drive(short drive)
{
    return drive >= 0 && drive < MOST_DRIVES && (u32)Drvmap() >> drive & 1;
}

/* OK, Return, or a double click.  -> 1 if a file is chosen */
static int accept(void)
{
    char name[14];
    short wild = 0;

    if (lit >= 0 && entries[lit].folder) {
        go_into(entries[lit].name);
        return 0;
    }
    from_field(name);
    for (short i = 0; name[i]; i++)
        wild |= name[i] == '*' || name[i] == '?';
    if (!wild)
        return 1;
    copy(wanted, name, 13);
    show_name("");
    enter();
    return 0;
}

/* The mouse is on the scroll bar. */
static void use_bar(short y)
{
    short from = origin_y + tree[BAR].y + tree[BAR].w, slide, high, x = 0, my = y;
    u32 next = REG32(0x4BA) + 60;           /* held: again, after a moment */

    if (n_entries <= rows)
        return;
    slider(&slide, &high);
    if (y >= from + slide && y < from + slide + high) {
        short way = tree[BAR].h - 2 * tree[BAR].w - high, down;

        do {
            short to;

            down = mouse_held(&x, &my);
            to = slide + my - y;
            to = to < 0 ? 0 : to > way ? way : to;
            if (way > 0)
                scroll_to(divide((u32)(u16)to * (u16)(n_entries - rows) + (way >> 1), way));
        } while (down);
        return;
    }
    for (;;) {
        short step = y < from ? -1 : y >= from + tree[BAR].h - 2 * tree[BAR].w ? 1 : y < from + slide ? -rows : rows;

        scroll_to(top + step);
        if (step > 1 || step < -1)
            break;
        while ((long)(REG32(0x4BA) - next) < 0)
            if (!mouse_held(&x, &my))
                return;
        next = REG32(0x4BA) + 8;
        if (!(seen & 1))
            return;
    }
    mouse_up();
}

/* ------------------------------------------------------------------ the box --- */

static void put(short n, u16 type, long spec, short x, short y, short w, short h)
{
    struct object *o = &tree[n];

    o->next = o->head = o->tail = -1;
    o->type = type;
    o->flags = o->state = 0;
    o->spec = spec;
    o->x = x;
    o->y = y;
    o->w = w;
    o->h = h;
    if (n)
        objc_add(tree, ROOT, n);
}

static void info(struct text_info *t, char *text, const char *form, u16 colors, short length)
{
    t->text = text;
    t->template = (char *)form;
    t->valid = (char *)"F";
    t->font = 3;
    t->justify = 0;
    t->colors = colors;
    t->thickness = 0;
    t->text_length = length;
}

static void build(const char *title)
{
    short line = line_height(), n = DRIVES, y, list, below;

    rows = line == 16 ? 10 : 9;
    row_height = line == 16 ? 16 : 9;
    list = rows * row_height + 2;
    info(&title_info, (char *)title, "", COLORS(accent_pen(), 0, 0, 7, accent_pen()), 0);
    title_info.justify = 2;
    info(&path_info, shown, "", COLORS(1, 1, 0, 0, 0), 0);
    info(&name_info, typed, "Name: ________.___", COLORS(1, 1, 1, 0, 0), 12);
    y = line + 3;
    put(ROOT, G_BOX, BOX_SPEC(0, 0, COLORS(1, 1, 0, 7, 0)), 0, 0, 296, 0);
    tree[ROOT].state = OUTLINED;
    put(TITLE, G_BOXTEXT, (long)&title_info, 0, 0, 296, y);
    put(PATH, G_TEXT, (long)&path_info, 8, y + 5, SHOWN * 8, line);
    y += line + 10;
    put(LIST, G_BOX, BOX_SPEC(0, 1, COLORS(1, 1, 0, 7, 0)), 8, y, 198, list);
    put(BAR, G_IBOX, 0, 205, y, 15, list);
    below = y + list + 6;
    put(NAME, G_FTEXT, (long)&name_info, 8, below, 18 * 8, line + 4);
    tree[NAME].flags = EDITABLE;
    put(CANCEL, G_BUTTON, (long)"Cancel", 160, below, 60, line + 4);
    tree[CANCEL].flags = SELECTABLE | EXIT;
    put(OK, G_BUTTON, (long)"OK", 232, below, 56, line + 4);
    tree[OK].flags = SELECTABLE | EXIT | DEFAULT;
    tree[ROOT].h = below + line + 4 + 8;
    for (short drive = 0, k = 0; drive < MOST_DRIVES; drive++) {
        short high = line == 16 ? 22 : 12;

        if (!has_drive(drive))
            continue;
        letters[k][0] = 'A' + drive;
        letters[k][1] = 0;
        put(n, G_BUTTON, (long)letters[k], 231 + (k & 1) * 30, y + 1 + (k >> 1) * (high + 2), 26, high - 2);
        tree[n].flags = SELECTABLE | RBUTTON;
        tree[n].state = path[0] == 'A' + drive ? SELECTED : 0;
        n++;
        k++;
        if ((k >> 1) * (high + 2) + high > list)
            break;
    }
    tree[n - 1].flags |= LASTOB;
}

/* Take the program's path apart: a drive, folders, and what to list. */
static void take_path(const char *from)
{
    short n = 0, last;

    if (from[0] && from[1] == ':') {
        path[0] = big(from[0]);
        from += 2;
    } else {
        path[0] = 'A' + Dgetdrv();
    }
    path[1] = ':';
    if (!has_drive(path[0] - 'A'))
        path[0] = 'A' + Dgetdrv();
    n = 2;
    if (*from != '\\') {                    /* from the folder the program is in */
        path[2] = 0;
        Dgetpath(path + 2, path[0] - 'A' + 1);
        n = text_length(path);
        path[n++] = '\\';
    }
    last = n;
    while (*from && n < 126) {
        path[n] = big(*from++);
        if (path[n++] == '\\')
            last = n;
    }
    path[n] = 0;
    if (!copy(wanted, path + last, 13))
        copy(wanted, "*.*", 4);
    path[last] = 0;
}

/* short fsel_input(...): let the user choose a file.  *button = 1 for OK, 0 for Cancel,
   which changes nothing.  -> 0 if there is no memory for it */
short fsel_input(char *in_path, char *file, const char *title, short *button)
{
    struct below below;
    short area[4], done = 0;
    u16 pointer[43];

    *button = 0;
    for (room = 1000; room > 50; room >>= 1)
        if ((entries = (struct entry *)Malloc((long)((u32)(u16)room * (u16)sizeof *entries))))
            break;
    if (!entries)
        return 0;
    take_path(in_path);
    show_path();
    to_field(file);
    build(title ? title : "Choose a file");
    n_entries = top = 0;
    lit = -1;
    form_center(tree, area);
    if (!below_save(&below, area, 0, 0, 1)) {
        Mfree(entries);
        return 0;
    }
    ask_begin();
    pointer_borrow(pointer);
    origin_x = tree[ROOT].x;
    origin_y = tree[ROOT].y;
    set_clip(0, 0, 640, 400);
    objc_draw(tree, ROOT, 8);
    aes_hide();
    draw_bar();
    aes_show(1);
    read_folder();
    set_clip(0, 0, 640, 400);
    draw_list();
    objc_edit(tree, NAME, 0, &at, 1);
    while (!done) {
        struct wait w;

        w.what = KEY | BUTTON;
        w.clicks = w.mask = w.state = 1;
        if (wait_for(&w) & KEY) {
            char c = w.key;
            short scan = w.key >> 8, page = c ? rows : 1;       /* with Shift it has a letter */

            set_clip(0, 0, 640, 400);
            if (c == 13) {
                if (accept())
                    done = OK;
            } else if (w.key == 0x6100 || c == ESCAPE) {
                done = CANCEL;
            } else if (scan == 0x48 || scan == 0x50) {          /* up, down */
                short to = lit < 0 ? 0 : scan == 0x48 ? lit - page : lit + page;

                light(to < 0 ? 0 : to >= n_entries ? n_entries - 1 : to);
            } else if (scan == 0x47) {                          /* Home */
                light(0);
            } else if (!c && scan >= 0x10 && scan <= 0x32) {    /* with Alternate it has none */
                char letter = big(keys_plain[scan & 127]);

                if (letter >= 'A' && letter <= 'Z' && has_drive(letter - 'A'))
                    to_drive(letter - 'A');
            } else if (c == 8 && !typed[0]) {
                go_up();
            } else {
                if (c >= 32 && lit >= 0 && entries[lit].folder) {
                    short was = lit;        /* a name is typed: no folder is meant */

                    lit = -1;
                    aes_hide();
                    if (was >= top && was < top + rows)
                        draw_row(was - top);
                    aes_show(1);
                }
                objc_edit(tree, NAME, w.key, &at, 2);
            }
        } else {
            short n = objc_find(tree, ROOT, 8, w.x, w.y);

            set_clip(0, 0, 640, 400);
            if (n < 0) {
                Cconout(7);
            } else if (n == LIST) {
                short row = (short)divide((u16)(w.y - origin_y - tree[LIST].y - 1), row_height);

                if (row >= 0 && row < rows && top + row < n_entries) {
                    light(top + row);
                    if (second_click()) {
                        mouse_up();
                        if (accept())
                            done = OK;
                    }
                }
            } else if (n == BAR) {
                use_bar(w.y);
            } else if (n == OK || n == CANCEL) {
                if (graf_watchbox(tree, n, SELECTED, 0)) {
                    if (n == CANCEL)
                        done = CANCEL;
                    else if (accept())
                        done = OK;
                    else
                        objc_change(tree, OK, 0, 1);
                }
            } else if (n >= DRIVES) {
                to_drive(letters[n - DRIVES][0] - 'A');
            }
            mouse_up();
        }
    }
    below_back(&below);
    pointer_return(pointer);
    ask_end();
    Mfree(entries);
    if (done == OK) {
        short n = copy(in_path, path, 128);

        copy(in_path + n, wanted, 13);
        from_field(file);
        *button = 1;
    }
    return 1;
}
