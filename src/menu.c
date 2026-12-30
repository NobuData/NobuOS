/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS - AES: the menu bar.
 *
 * The first title of every program's menu is replaced by the logo of the system.  Its menu
 * is not the program's own: it is put together here from the program's first entry, which
 * says "About ..." by convention, and the names of all accessories.
 *
 * A menu opens with a click on its title.  Pressing on the title and letting go on an entry
 * works, too.  GEM opened menus as soon as the mouse came by; menu_click brings that back,
 * for all programs.  Once a menu is open, going to another title opens that one.  Everything else waits while a menu is open, so nobody
 * can draw into it, and what lies under it is put back afterwards.
 *
 * Written from the published AES documentation.
 */
#include "boot.h"
#include "../test/trap.h"
#include "../programs/objects.h"
#include "aes.h"

enum { MN_SELECTED = 10, AC_OPEN = 40, AC_CLOSE = 41 };
enum { NAMES = 16, SHADOW = 2 };

/* Where the mouse is, x in the upper word: both at the same moment */
static inline u32 mouse_now(void)
{
    u32 at;

    __asm__ volatile("move.l mouse_x,%0" : "=d"(at));
    return at;
}

extern const u16 logo_small[2][9], logo_tall[2][16];    /* the badge, and what is white */

static u16 by_click;                        /* 0: the mouse only has to come by */

/* Names in the first menu; the place in here is the number an accessory gets back */
static struct { const char *text; short id; } names[NAMES];

/* The first menu: a box, "About", a line, the settings, and the names */
enum { SETTINGS = 3 };
static u16 wants_settings;
static struct object own[5 + NAMES];

/* What lies under a menu */
u16 screen_room[SCREEN_ROOM / 2];

/* The menu that is open */
static struct {
    struct object *bar, *tree;              /* the program's, and the one the menu is in */
    short title, box, item;                 /* item: the one that is lit, or -1 */
    short x, y, w, h;                       /* what was saved; w is a multiple of 16 */
    u16 *saved;
} open;

static short width(void)  { return REG8(0x44C) ? 640 : 320; }
static short height(void) { return REG8(0x44C) == 2 ? 400 : 200; }
/* The black line under the bar is in this line of the screen. */
static short bar_height(void) { return line_height() + 2; }

static const char *text_of(const struct object *o)
{
    return (const char *)(o->flags & INDIRECT ? *(long *)o->spec : o->spec);
}

static short count(const char *s)
{
    short n = 0;

    while (s[n])
        n++;
    return n;
}

/* ----------------------------------------------------------------- the bar --- */

static short titles_of(const struct object *tree)
{
    return tree[tree[tree[0].head].head].head < 0 ? 0 : tree[tree[0].head].head;
}

static short first_title(const struct object *tree)
{
    return tree[titles_of(tree)].head;
}

/* Everything in the bar is drawn through here. */
static void draw_title(struct object *tree, short title)
{
    short x, y, h = bar_height();
    int tall = h > 10, lit = tree[title].state & SELECTED;

    objc_offset(tree, title, &x, &y);
    set_clip(0, 0, width(), h);
    if (title != first_title(tree)) {
        if (!lit)
            aes_rect(x, 0, tree[title].w, h, 0, SOLID, REPLACE);
        objc_draw(tree, title, 8);
        return;
    }
    aes_rect(x, 0, tree[title].w, h, lit ? accent_pen() : 0, SOLID, REPLACE);
    x += (tree[title].w - 16) >> 1;
    y = tall ? 16 : 9;
    if (!lit)
        one_color(x, 1, 16, y, tall ? logo_tall[0] : logo_small[0], 1, 0, 0, accent_pen());
    one_color(x, 1, 16, y, tall ? logo_tall[1] : logo_small[1], 1, 0, 0, 0);
}

/* void menu_draw(...): the bar of a program */
void menu_draw(struct object *tree)
{
    short all = titles_of(tree);

    aes_hide();
    set_clip(0, 0, width(), bar_height() + 1);
    aes_rect(0, 0, width(), bar_height(), 0, SOLID, REPLACE);
    aes_rect(0, bar_height(), width(), 1, 1, SOLID, REPLACE);
    if (all)
        for (short n = tree[all].head; n != all; n = tree[n].next)
            draw_title(tree, n);
    aes_show(1);
}

/* void menu_show(...): this is the program's menu from now on; 0 for none */
void menu_show(struct process *p, struct object *tree)
{
    p->menu = tree;
    if (!tree)
        return;
    tree[0].x = tree[0].y = 0;
    tree[0].w = width();
    tree[0].h = height();
    tree[tree[0].head].w = width();
}

/* The title at x, or -1 */
static short title_at(const struct object *tree, short x)
{
    short all = titles_of(tree), left, y;

    if (!all)
        return -1;
    objc_offset(tree, all, &left, &y);
    x -= left;
    for (short n = tree[all].head; n != all; n = tree[n].next)
        if (x >= tree[n].x && x < tree[n].x + tree[n].w && !(tree[n].flags & HIDETREE))
            return tree[n].state & DISABLED ? -1 : n;
    return -1;
}

/* The box with the entries of a title: the first belongs to the first, and so on */
static short box_of(const struct object *tree, short title)
{
    short all = titles_of(tree), screen = tree[0].tail, box = tree[screen].head;

    for (short n = tree[all].head; n != title; n = tree[n].next) {
        if (box < 0 || tree[box].next == screen)
            return -1;
        box = tree[box].next;
    }
    return box;
}

/* ----------------------------------------------------------- opening a menu --- */

/* Is this entry only a line between others? */
static int is_line(const struct object *o)
{
    return (o->type & 0xFF) == G_STRING && o->state & DISABLED && *text_of(o) == '-';
}

/* `fresh`: its box has just been drawn, and is white */
static void draw_item(short n, int fresh)
{
    struct object *o = &open.tree[n];
    short x, y;

    set_clip(0, 0, width(), height());
    if (is_line(o)) {
        objc_offset(open.tree, n, &x, &y);
        aes_rect(x, y + (o->h >> 1), o->w, 1, REG8(0x44C) ? 1 : 9, REG8(0x44C) ? HALF : SOLID, REPLACE);
        return;
    }
    if (!fresh && !(o->state & SELECTED)) {
        objc_offset(open.tree, n, &x, &y);
        aes_rect(x, y, o->w, o->h, 0, SOLID, REPLACE);
    }
    objc_draw(open.tree, n, 8);
}

/* The first menu, in the place of the program's own */
static void build_own(struct object *tree, short box)
{
    short x, y, h = line_height(), w = tree[box].w, n = 1;

    objc_offset(tree, box, &x, &y);
    own[0] = tree[box];
    own[0].next = own[0].head = own[0].tail = -1;
    own[0].x = x;
    own[0].y = y;
    own[1] = tree[tree[box].head];
    own[1].head = own[1].tail = -1;
    own[1].x = own[1].y = 0;
    own[1].h = h;
    objc_add(own, 0, 1);
    for (short i = -2; i < NAMES; i++) {
        const char *text = i == -2 ? "-" : i == -1 ? "  System Settings" : names[i].text;

        if (!text)
            continue;
        if (i >= 0 && n == SETTINGS) {      /* accessories come below a line of their own */
            own[++n].state = DISABLED;
            own[n].spec = (long)"-";
            objc_add(own, 0, n);
        }
        own[++n].state = i == -2 ? DISABLED : 0;
        own[n].spec = (long)text;
        objc_add(own, 0, n);
        if (w < (count(text) + 1) * 8)
            w = (count(text) + 1) * 8;
    }
    for (short i = 2; i <= n; i++) {
        own[i].head = own[i].tail = -1;
        own[i].type = G_STRING;
        own[i].flags = 0;
        own[i].x = 0;
        own[i].y = (i - 1) * h;
        own[i].h = h;
    }
    for (short i = 0; i <= n; i++)
        own[i].w = w;
    own[0].h = n * h;
}

static void light_title(short title, int on)
{
    struct object *o = &open.bar[title];

    o->state = on ? o->state | SELECTED : o->state & ~SELECTED;
    aes_hide();
    draw_title(open.bar, title);
    aes_show(1);
}

/* Show a box with entries where it is.  Without memory for what it covers it stays closed. */
static void unfold(struct object *tree, short box)
{
    short x, y, w = tree[box].w, h = tree[box].h, end;
    u32 size;

    objc_offset(tree, box, &x, &y);
    end = x + w + 1 + SHADOW;
    open.x = x - 1 < 0 ? 0 : (x - 1) & -16;
    open.w = ((end + 15) & -16) - open.x;
    open.y = y - 1;
    open.h = h + 2 + SHADOW;
    if (open.y + open.h > height())
        open.h = height() - open.y;
    size = (u32)(u16)(open.w >> (REG8(0x44C) == 2 ? 3 : REG8(0x44C) ? 2 : 1)) * (u16)open.h;
    open.saved = size <= SCREEN_ROOM ? screen_room : (u16 *)Malloc((long)size);
    if (!open.saved)
        return;                             /* no room: only the title */
    open.tree = tree;
    open.box = box;

    aes_hide();
    screen_copy(open.saved, open.x, open.y, open.w, open.h, 0);
    set_clip(0, 0, width(), height());
    aes_rect(x + w + 1, y - 1 + SHADOW, SHADOW, h + 2, 1, SOLID, REPLACE);
    aes_rect(x - 1 + SHADOW, y + h + 1, w + 2, SHADOW, 1, SOLID, REPLACE);
    objc_draw(tree, box, 0);
    for (short n = tree[box].head; n != box; n = tree[n].next)
        if (!(tree[n].flags & HIDETREE))
            draw_item(n, 1);
    aes_show(1);
}

/* Open the menu of a title. */
static void drop(short title)
{
    struct object *tree = open.bar;
    short box = box_of(tree, title), x, y, end;

    open.title = title;
    open.box = open.item = -1;
    open.saved = 0;
    light_title(title, 1);
    if (box < 0 || tree[box].head < 0)
        return;
    if (title == first_title(tree)) {
        build_own(tree, box);
        tree = own;
        box = 0;
    }
    objc_offset(tree, box, &x, &y);
    end = x + tree[box].w + 1 + SHADOW - width();
    if (end > 0)                            /* it would reach over the edge */
        tree[box].x -= end;
    unfold(tree, box);
}

static void light_item(short item)
{
    if (item == open.item)
        return;
    aes_hide();
    if (open.item >= 0) {
        open.tree[open.item].state &= ~SELECTED;
        draw_item(open.item, 0);
    }
    open.item = item;
    if (item >= 0) {
        open.tree[item].state |= SELECTED;
        draw_item(item, 0);
    }
    aes_show(1);
}

static void put_back(void)
{
    if (open.box < 0)
        return;
    if (open.item >= 0)
        open.tree[open.item].state &= ~SELECTED;
    aes_hide();
    screen_copy(open.saved, open.x, open.y, open.w, open.h, 1);
    aes_show(1);
    if (open.saved != screen_room)
        Mfree(open.saved);
    open.box = -1;
}

/* The entry at a place that can be chosen, or -1 */
static short item_at(short x, short y)
{
    short n;

    if (open.box < 0)
        return -1;
    n = objc_find(open.tree, open.box, 1, x, y);
    return n < 0 || n == open.box || open.tree[n].state & DISABLED ? -1 : n;
}

/* -------------------------------------------------------------- the choice --- */

/* What was chosen goes to the program, or to an accessory. */
static void tell(struct process *p, short item)
{
    short message[8] = { MN_SELECTED, number_of(p), 0, open.title, item, (long)open.bar >> 16, (long)open.bar,
                         box_of(open.bar, open.title) };

    if (open.tree == own) {
        if (item == SETTINGS) {
            wants_settings = 1;             /* when everything here is as it was */
            light_title(open.title, 0);
            return;
        }
        if (item > 1) {
            short i = 0;

            for (item -= SETTINGS + 2; !names[i].text || item--; i++)
                ;
            message[0] = AC_OPEN;
            message[3] = message[4] = i;    /* books do not agree which one it is */
            message[5] = message[6] = message[7] = 0;
            light_title(open.title, 0);
            post(by_number(names[i].id), message);
            return;
        }
        message[4] = open.bar[message[7]].head;
    }
    post(p, message);                       /* the title stays lit until the program is done */
}

static void run_menu(struct process *p, short title)
{
    u16 room[43], pressed = 0, clicked = 0;
    short item, chosen = -1;

    pointer_borrow(room);
    open.bar = p->menu;
    drop(title);
    for (;;) {
        u32 at = mouse_now();
        short x = at >> 16, y = at;

        if (buttons_out != buttons_in) {    /* where it was then, not where it is now */
            const volatile struct button_event *e = EVENT_AT(buttons_out);
            u16 before = seen & 1;

            x = e->x;
            y = e->y;
            seen = e->state;
            buttons_out = NEXT(buttons_out);
            if ((seen & 1) == before)
                continue;
            item = item_at(x, y);
            if (seen & 1) {
                if (by_click && clicked && y < bar_height() && title_at(open.bar, x) == open.title)
                    break;                  /* a second click closes it */
                clicked = 1;
                if (y < bar_height() && title_at(open.bar, x) >= 0) {
                    pressed = 1;            /* and perhaps held until it is on an entry */
                } else {
                    chosen = item;
                    break;
                }
            } else if (pressed) {
                pressed = 0;
                if (item >= 0) {
                    chosen = item;
                    break;
                }
            }
        }
        if (y < bar_height()) {
            title = title_at(open.bar, x);
            if (title >= 0 && title != open.title) {
                put_back();
                light_title(open.title, 0);
                drop(title);
            }
        }
        light_item(item_at(x, y));
        if (buttons_out == buttons_in && mouse_now() == at)
            aes_rest();
    }
    put_back();
    if (chosen >= 0)
        tell(p, chosen);
    else
        light_title(open.title, 0);
    while (*(volatile u16 *)&buttons)       /* the release is nobody's business */
        aes_rest();
    buttons_out = buttons_in;
    seen = 0;
    pointer_return(room);
    if (wants_settings) {
        wants_settings = 0;
        settings_open();
    }
}

/* short menu_popup(...): a menu anywhere on the screen.  Its corner, or the entry m->item, goes to x, y,
   but it always fits.  A click takes an entry, and so does letting go on one if the button
   was down before and the mouse has moved.  -> 1 if something was chosen; it is in `chosen` */
short menu_popup(const struct popup *m, short x, short y, struct popup *chosen)
{
    struct object *tree = m->tree, *box = &tree[m->menu];
    short was_x = box->x, was_y = box->y, at_x, at_y, item = -1, bar = bar_height() + 2;
    u32 start = mouse_now();
    u16 room[43], held, moved = 0;

    if (m->item > 0 && m->item != m->menu)
        y -= tree[m->item].y;
    if (x > width() - box->w - 1 - SHADOW)
        x = width() - box->w - 1 - SHADOW;
    if (x < 1)
        x = 1;
    if (y > height() - box->h - 1 - SHADOW)
        y = height() - box->h - 1 - SHADOW;
    if (y < bar)
        y = bar;
    objc_offset(tree, m->menu, &at_x, &at_y);
    box->x += x - at_x;
    box->y += y - at_y;
    pointer_borrow(room);
    open.box = open.item = -1;
    seen = held = *(volatile u16 *)&buttons;    /* clicks from before do not count */
    buttons_out = buttons_in;
    unfold(tree, m->menu);
    while (open.box >= 0) {
        u32 at = mouse_now();

        x = at >> 16;
        y = at;
        if (x - (short)(start >> 16) > 4 || x - (short)(start >> 16) < -4 || y - (short)start > 4 || y - (short)start < -4)
            moved = 1;
        if (buttons_out != buttons_in) {
            const volatile struct button_event *e = EVENT_AT(buttons_out);
            u16 before = seen;

            x = e->x;
            y = e->y;
            seen = e->state;
            buttons_out = NEXT(buttons_out);
            if (seen & ~before) {
                item = item_at(x, y);
                break;
            }
            if (!seen && held) {
                held = 0;
                item = moved ? item_at(x, y) : -1;
                if (item >= 0)
                    break;
            }
        }
        light_item(item_at(x, y));
        if (buttons_out == buttons_in && mouse_now() == at)
            aes_rest();
    }
    put_back();
    while (*(volatile u16 *)&buttons)
        aes_rest();
    buttons_out = buttons_in;
    seen = 0;
    pointer_return(room);
    box->x = was_x;
    box->y = was_y;
    *chosen = *m;
    if (item >= 0)
        chosen->item = item;
    chosen->keys = shift_keys();
    return item >= 0;
}

/* int menu_owns(...): is a click in this line for the bar, not for the program? */
int menu_owns(const struct process *p, short y)
{
    return p->menu && y < bar_height();
}

/* void menu_watch(...): does the mouse want a menu of the program in front, which waits? */
void menu_watch(struct process *p)
{
    short title;

    if (!p->menu)
        return;
    if (buttons_out != buttons_in) {
        const volatile struct button_event *e = EVENT_AT(buttons_out);

        if (!e->state || seen || !menu_owns(p, e->y))
            return;                         /* somebody else's turn */
        title = title_at(p->menu, e->x);
        if (title >= 0) {
            run_menu(p, title);
            return;
        }
        while (*(volatile u16 *)&buttons)   /* a click on the bar means nothing */
            aes_rest();
        buttons_out = buttons_in;
        return;
    }
    if (by_click || seen || *(volatile u16 *)&buttons || mouse_x[1] >= bar_height())
        return;
    title = title_at(p->menu, mouse_x[0]);
    if (title < 0)
        return;
    run_menu(p, title);
}

/* ---------------------------------------------------------------- the calls --- */

/* short menu_click(...): 1 if menus open with a click, 0 if the mouse only has to come by.
   Changes it if `set` is not 0.  It holds for all programs. */
short menu_click(short click, short set)
{
    if (set)
        by_click = click != 0;
    return by_click;
}

/* void menu_init(void): no names yet, and menus open with a click */
void menu_init(void)
{
    by_click = 1;
    for (short i = 0; i < NAMES; i++)
        names[i].text = 0;
}

/* void menu_forget(...): a program ends, and its names go. */
void menu_forget(short id)
{
    for (short i = 0; i < NAMES; i++)
        if (names[i].id == id)
            names[i].text = 0;
}

/* void menu_closing(void): the program has ended.  Whoever has a name here is told, once for
   each, with the number of the name. */
void menu_closing(void)
{
    for (short i = 0; i < NAMES; i++) {
        short message[8] = { AC_CLOSE, names[i].id, 0, i, i, 0, 0, 0 };

        if (names[i].text && by_number(names[i].id))
            post(by_number(names[i].id), message);
    }
}

/* const char *menu_name(...): what a program has registered, behind place `after`; 0 for none */
const char *menu_name(short id, short after)
{
    while (++after < NAMES)
        if (names[after].text && names[after].id == id)
            return names[after].text;
    return 0;
}

/* short menu_register(...): a name in the first menu.  -> its number, -1 if it is full */
short menu_register(short id, const char *name)
{
    if (!by_number(id))
        return -1;
    for (short i = 0; i < NAMES; i++)
        if (!names[i].text) {
            names[i].text = name;
            names[i].id = id;
            return i;
        }
    return -1;
}

/* void menu_icheck(...): a tick before an entry, or none */
void menu_icheck(struct object *tree, short item, short on)
{
    tree[item].state = on ? tree[item].state | CHECKED : tree[item].state & ~CHECKED;
}

/* void menu_ienable(...): may an entry be chosen?  Bit 15 is for titles: draw them, too. */
void menu_ienable(struct object *tree, u16 item, short on, int shown)
{
    struct object *o = &tree[item & 0x7FFF];

    o->state = on ? o->state & ~DISABLED : o->state | DISABLED;
    if (item & 0x8000 && shown) {
        aes_hide();
        draw_title(tree, item & 0x7FFF);
        aes_show(1);
    }
}

/* void menu_tnormal(...): 1 for a title as usual, 0 for a lit one */
void menu_tnormal(struct object *tree, short title, short normal, int shown)
{
    tree[title].state = normal ? tree[title].state & ~SELECTED : tree[title].state | SELECTED;
    if (shown) {
        aes_hide();
        draw_title(tree, title);
        aes_show(1);
    }
}

/* void menu_text(...): other words; they must not be longer than the first ones */
void menu_text(struct object *tree, short item, const char *text)
{
    char *to = (char *)text_of(&tree[item]);

    while ((*to++ = *text++))
        ;
}
