/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - the menu bar, used with the mouse from user mode.  Pictures taken while a
 * menu is open are compared with what was there before and with objects drawn by objc_draw.
 */
#include "../src/boot.h"
#include "trap.h"
#include "../programs/aes.h"
#include "../programs/objects.h"
#include "script.h"
#include "child.h"

enum { ROOT, BAR, ACTIVE, DESK, FILE, VIEW, FAR, SCREEN, BOX0, ABOUT, LINE0, ACC,
       BOX1, OPEN, CLOSE, LINE1, TRASH, QUIT, BOX2, ONE, TWO, BOX3, BIG, SMALL, COUNT };
static struct object menu[COUNT];
static u16 rez_now;
static short line, wide;                    /* letter height, screen width */
static u32 *before, *during, *expected;

static struct act steps[24];
static u16 n_steps;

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

static void put(short parent, short n, u16 type, const char *text, short x, short y, short w, short h)
{
    struct object *o = &menu[n];

    o->next = o->head = o->tail = -1;
    o->type = type;
    o->flags = o->state = 0;
    o->spec = (long)text;
    o->x = x;
    o->y = y;
    o->w = w;
    o->h = h;
    if (parent >= 0) {
        aes_in[0] = parent;
        aes_in[1] = n;
        aes_from[0] = menu;
        aes(40);
    }
}

/* A menu as a resource editor would make it */
static void build(void)
{
    static const char *const words[] = { "  About tests", "-------------", "  Accessory 1" };
    static const char *const file[] = { "  Open", "  Close", "-------------", "  Trash", "  Quit" };
    static char change[16];

    for (short i = 0; i < 16; i++)
        change[i] = "  Close        "[i];
    put(-1, ROOT, G_IBOX, 0, 5, 5, 100, 100);           /* menu_bar puts it right */
    put(ROOT, BAR, G_BOX, (char *)0x1100, 0, 0, 100, line + 2);
    put(BAR, ACTIVE, G_IBOX, 0, 16, 0, wide - 16, line + 3);
    put(ACTIVE, DESK, G_TITLE, " Desk ", 0, 0, 48, line + 3);
    put(ACTIVE, FILE, G_TITLE, " File ", 48, 0, 48, line + 3);
    put(ACTIVE, VIEW, G_TITLE, " View ", 96, 0, 48, line + 3);
    put(ACTIVE, FAR, G_TITLE, " Far ", wide - 16 - 48, 0, 40, line + 3);
    put(ROOT, SCREEN, G_IBOX, 0, 0, line + 3, wide, 19 * line);
    put(SCREEN, BOX0, G_BOX, (char *)0xFF1100, 16, 0, 104, 3 * line);
    for (short i = 0; i < 3; i++)
        put(BOX0, ABOUT + i, G_STRING, words[i], 0, i * line, 104, line);
    put(SCREEN, BOX1, G_BOX, (char *)0xFF1100, 64, 0, 104, 5 * line);
    for (short i = 0; i < 5; i++)
        put(BOX1, OPEN + i, G_STRING, i == 1 ? change : file[i], 0, i * line, 104, line);
    menu[LINE0].state = menu[LINE1].state = menu[TRASH].state = DISABLED;
    /* more than a quarter of the screen */
    put(SCREEN, BOX2, G_BOX, (char *)0xFF1100, 112, 0, wide / 2, 19 * line);
    put(BOX2, ONE, G_STRING, "  One", 0, 0, wide / 2, line);
    put(BOX2, TWO, G_STRING, "  Two", 0, 18 * line, wide / 2, line);
    /* would reach over the edge */
    put(SCREEN, BOX3, G_BOX, (char *)0xFF1100, wide - 48, 0, 80, 2 * line);
    put(BOX3, BIG, G_STRING, "  Big", 0, 0, 80, line);
    put(BOX3, SMALL, G_STRING, "  Small", 0, line, 80, line);
}

/* Where things are on the screen */
static short title_x(short title) { return 16 + menu[title].x + 10; }
static short item_x(short item)
{
    short box = item < BOX1 ? BOX0 : item < BOX2 ? BOX1 : item < BOX3 ? BOX2 : BOX3;

    return menu[box].x + 60;
}
static short item_y(short item) { return line + 3 + menu[item].y + 3; }

static void to_title(u16 after, short title) { step(after, 'm', 0, title_x(title), 5); }
static void to_item(u16 after, short item) { step(after, 'm', 0, item_x(item), item_y(item)); }
static void click(u16 after)
{
    step(after, 'b', 2, 0, 0);
    step(2, 'b', 0, 0, 0);
}

static short message[8];

static short multi(short what, short clicks, short ms)
{
    aes_in[0] = what;
    aes_in[1] = clicks;
    aes_in[2] = aes_in[3] = 1;
    aes_in[14] = ms;
    aes_in[15] = 0;
    return aes(25);
}

static short act_out_now(void)
{
    short what;

    message[0] = message[3] = message[4] = -1;
    aes_from[0] = message;
    what = multi(MU_MESAG | MU_BUTTON | MU_TIMER, 1, 700);
    finish_script();
    n_steps = 0;
    return what;
}

/* Do the steps while waiting for anything.  -> what evnt_multi says */
static short act_out(void)
{
    play(steps);
    return act_out_now();
}

static int told(short title, short item)
{
    return message[0] == 10 && message[1] == aes_global[2] && message[2] == 0 && message[3] == title &&
           message[4] == item && *(struct object **)&message[5] == menu;
}

static void normal(short title)
{
    aes_in[0] = title;
    aes_in[1] = 1;
    aes_from[0] = menu;
    aes(33);
}

/* Nothing may happen under these to the end */
static int nothing_more(void)
{
    aes_from[0] = message;
    return multi(MU_MESAG | MU_BUTTON | MU_TIMER, 1, 20) == MU_TIMER;
}

static void take(u32 *to)
{
    const u32 *from = (const u32 *)Logbase();

    graf_mouse(256);
    for (u16 i = 0; i < 8000; i++)
        to[i] = from[i];
    graf_mouse(257);
}

static int as_before(void)
{
    const u32 *now = (const u32 *)Logbase();
    int ok = 1;

    graf_mouse(256);
    for (u16 i = 0; i < 8000; i++)
        ok &= now[i] == before[i];
    graf_mouse(257);
    return ok;
}

/* The color of a pixel in a picture */
static u16 at(const u32 *picture, short x, short y)
{
    static const u8 planes[] = { 4, 2, 1 };
    u16 n = planes[rez_now], color = 0;
    const u16 *p = (const u16 *)picture + (u16)(rez_now == 2 ? 40 : 80) * y + (x >> 4) * n;

    for (u16 i = 0; i < n; i++)
        color |= (p[i] >> (15 - (x & 15)) & 1) << i;
    return color;
}

static int choosing(void)
{
    int ok;

    to_title(3, FILE);
    to_item(4, CLOSE);
    click(3);
    ok = act_out() == MU_MESAG && told(FILE, CLOSE) && message[7] == BOX1;
    ok &= menu[FILE].state == SELECTED && menu[CLOSE].state == 0 && !as_before();
    ok &= nothing_more();                   /* the click was not for the program */
    normal(FILE);
    ok &= menu[FILE].state == 0 && as_before();
    /* from one title to the next, down and back up */
    to_title(3, FILE);
    to_item(3, OPEN);
    to_item(3, QUIT);
    to_title(3, VIEW);
    to_title(3, FILE);
    to_item(3, QUIT);
    click(3);
    ok &= act_out() == MU_MESAG && told(FILE, QUIT) && menu[VIEW].state == 0;
    normal(FILE);
    return ok && as_before() && nothing_more();
}

static short by_click(short click, short set)
{
    aes_in[0] = click;
    aes_in[1] = set;
    return aes(37);
}

/* As it is after a start: the mouse can go over the bar, only a click opens a menu. */
static int clicking(void)
{
    int ok = by_click(0, 0) == 1;

    snapshot = during;
    to_title(3, FILE);                      /* just passing */
    to_title(3, VIEW);
    step(5, 'p', 0, 0, 0);
    step(1, 'm', 0, 200, 100);
    ok &= act_out() == MU_TIMER && menu[VIEW].state == 0 && at(during, 130, line + 8) == at(before, 130, line + 8) &&
          at(during, 145, line + 12) == at(before, 145, line + 12);
    to_title(3, FILE);                      /* click, click */
    click(3);
    to_item(4, CLOSE);
    click(3);
    ok &= act_out() == MU_MESAG && told(FILE, CLOSE);
    normal(FILE);
    ok &= as_before() && nothing_more();
    to_title(3, FILE);                      /* press, move, let go */
    step(2, 'b', 2, 0, 0);
    step(4, 'm', 2, item_x(QUIT), item_y(QUIT));
    step(3, 'b', 0, 0, 0);
    ok &= act_out() == MU_MESAG && told(FILE, QUIT);
    normal(FILE);
    to_title(3, VIEW);                      /* open, then along the bar */
    click(2);
    to_title(8, FILE);
    to_item(3, OPEN);
    click(3);
    ok &= act_out() == MU_MESAG && told(FILE, OPEN) && menu[VIEW].state == 0;
    normal(FILE);
    to_title(3, FILE);                      /* again on the title: closed, and stays so */
    click(2);
    click(6);
    step(8, 'p', 0, 0, 0);
    step(1, 'm', 0, 200, 100);
    ok &= act_out() == MU_TIMER && menu[FILE].state == 0 && as_before() &&
          at(during, 145, line + 12) == at(before, 145, line + 12);
    to_title(3, FILE);                      /* somewhere else */
    click(2);
    step(5, 'm', 0, 250, 150);
    click(2);
    ok &= act_out() == MU_TIMER && as_before() && nothing_more();
    /* a program that reads no clicks, and one before that nobody wanted */
    step(1, 'm', 0, 200, 100);
    click(0);
    to_title(1, FILE);
    click(1);
    to_item(6, CLOSE);
    click(3);
    play(steps);
    aes_from[0] = message;
    ok &= multi(MU_MESAG | MU_TIMER, 1, 1200) == MU_MESAG && told(FILE, CLOSE);
    finish_script();
    n_steps = 0;
    normal(FILE);
    return ok && as_before() && nothing_more();
}

/* Press on a title, let go on an entry; or click on the title and then on an entry */
static int pressing(void)
{
    int ok;

    step(3, 'm', 0, title_x(FILE), 5);
    step(0, 'b', 2, 0, 0);
    step(3, 'm', 2, item_x(QUIT), item_y(QUIT));
    step(3, 'b', 0, 0, 0);
    ok = act_out() == MU_MESAG && told(FILE, QUIT);
    normal(FILE);
    to_title(3, FILE);
    click(1);
    to_item(5, OPEN);
    click(3);
    ok &= act_out() == MU_MESAG && told(FILE, OPEN);
    normal(FILE);
    /* faster than anybody can look: what counts is where the clicks were */
    to_title(3, FILE);
    step(0, 'b', 2, 0, 0);
    step(0, 'b', 0, 0, 0);
    to_item(0, CLOSE);
    step(3, 'c', 0, 90, 40);
    step(1, 'b', 0, 0, 0);
    ok &= act_out() == MU_MESAG && told(FILE, CLOSE);
    normal(FILE);
    /* the program hears of it when the button is up again */
    to_title(3, FILE);
    to_item(3, OPEN);
    step(3, 'b', 2, 0, 0);
    step(12, 'b', 0, 0, 0);
    ok &= act_out() == MU_MESAG && told(FILE, OPEN) && aes_out[3] == 0;
    normal(FILE);
    return ok && as_before() && nothing_more();
}

/* What closes a menu without a choice, and what the program gets */
static int not_choosing(void)
{
    static const short no[] = { LINE1, TRASH };
    int ok = 1;

    for (u16 i = 0; i < 2; i++) {
        to_title(3, FILE);
        to_item(3, no[i]);
        click(3);
        ok &= act_out() == MU_TIMER && menu[FILE].state == 0 && as_before();
    }
    to_title(3, FILE);
    step(3, 'm', 0, 250, 150);
    click(3);
    ok &= act_out() == MU_TIMER && as_before();
    /* the bar beside the titles */
    step(3, 'm', 0, 200, 5);
    click(2);
    ok &= act_out() == MU_TIMER;
    /* behind a click of the program's, before it has looked at either */
    step(1, 'm', 0, 200, 100);
    step(0, 'b', 2, 0, 0);
    step(0, 'b', 0, 0, 0);
    step(0, 'm', 0, 200, 5);
    step(0, 'b', 2, 0, 0);
    step(0, 'b', 0, 0, 0);
    play(steps);
    finish_script();
    ok &= act_out_now() == MU_BUTTON && aes_out[2] == 100 && nothing_more();
    /* below the bar it is the program's */
    step(3, 'm', 0, 200, line + 3);
    click(2);
    ok &= act_out() == MU_BUTTON && aes_out[1] == 200 && aes_out[2] == line + 3;
    /* a title that is disabled does not open */
    aes_set(0, FILE | 0x8000, 0, 0, 0, 0);
    aes_from[0] = menu;
    ok &= aes(32) == 1 && !as_before();
    to_title(3, FILE);
    step(4, 'p', 0, 0, 0);
    step(1, 'm', 0, 200, 100);
    snapshot = during;
    ok &= act_out() == MU_TIMER && menu[FILE].state == DISABLED && at(during, 100, line + 8) == at(before, 100, line + 8);
    aes_set(0, FILE | 0x8000, 1, 0, 0, 0);
    aes_from[0] = menu;
    aes(32);
    return ok && menu[FILE].state == 0 && as_before() && nothing_more();
}

/* An open menu, pixel by pixel.  The mouse is on `item`, at the far right of it. */
static int looks(short title, short item, struct object *tree, short box, short lit)
{
    short x0 = tree[box].x, y0 = line + 3, w = tree[box].w, h = tree[box].h;
    short mx = x0 + w - 4, my = tree == menu ? item_y(item) : line + 6 + tree[lit].y;
    u16 black = rez_now == 0 ? 15 : rez_now == 1 ? 3 : 1;
    int ok = 1;

    snapshot = during;
    to_title(3, title);
    step(3, 'm', 0, mx, my);
    step(4, 'p', 0, 0, 0);
    step(1, 'm', 0, 300, 150);
    click(3);
    ok = act_out() == MU_TIMER && as_before();
    /* what objc_draw makes of it */
    {
        tree[lit].state |= SELECTED;
        graf_mouse(256);
        aes_set(0, box, 1, 0, 0, 640);
        aes_in[5] = 400;
        aes_from[0] = tree;
        aes(42);
        tree[lit].state &= ~SELECTED;
        {
            const u32 *now = (const u32 *)Logbase();

            for (u16 i = 0; i < 8000; i++)
                expected[i] = now[i];
        }
        graf_mouse(257);
    }
    for (short y = 0; ok && y < y0 + h + 12; y++)
        for (short x = 0; x < x0 + w + 40 && x < wide; x++) {
            u16 is = at(during, x, y), want;
            short a = x - x0, b = y - y0;

            if (x >= mx - 3 && x < mx + 14 && y >= my - 3 && y < my + 18)
                continue;                   /* the mouse */
            if (y <= line + 2) {            /* the bar; its title is lit */
                if (x >= 16 + menu[title].x && x < 16 + menu[title].x + 48)
                    continue;
                want = at(before, x, y);
            } else if (a >= -1 && a <= w && b >= -1 && b <= h) {
                want = at(expected, x, y);
                if (a >= 0 && a < w && b >= 0 && b < h) {
                    short row = b >> (line == 16 ? 4 : 3);
                    const struct object *o = 0;

                    for (short n = tree[box].head; n != box; n = tree[n].next)
                        if (tree[n].y == row * line)
                            o = &tree[n];
                    if (o && o->state & DISABLED && *(char *)o->spec == '-') {
                        ok &= b - row * line == line / 2 || is == 0;
                        if (b - row * line == line / 2 && !(a & 3)) {
                            u16 any = 0;

                            for (short i = 0; i < 4; i++)
                                any |= at(during, x + i, y);
                            ok &= any != 0;
                        }
                        continue;
                    }
                }
            } else if (a >= 1 && a <= w + 2 && b >= 1 && b <= h + 2) {
                want = black;               /* the shadow */
            } else {
                want = at(before, x, y);
            }
            ok &= is == want;
        }
    /* and as it was */
    {
        u32 *now = (u32 *)Logbase();

        graf_mouse(256);
        for (u16 i = 0; i < 8000; i++)
            now[i] = before[i];
        graf_mouse(257);
    }
    return ok;
}

/* The first menu with the settings, a line, and three names, as if the program had made it itself */
static int first_looks(void)
{
    static struct object like[8];
    static const char *const text[] = { 0, "  About tests", "-", "  System Settings", "-", "  Bell", "  Alarm with a long name", "  Clock" };

    for (short i = 0; i < 8; i++) {
        like[i].next = i == 7 ? 0 : i + 1;
        like[i].head = like[i].tail = -1;
        like[i].type = G_STRING;
        like[i].flags = 0;
        like[i].state = i == 2 || i == 4 ? DISABLED : 0;
        like[i].spec = (long)text[i];
        like[i].x = 0;
        like[i].y = (i - 1) * line;
        like[i].w = 25 * 8;                 /* one letter more than the longest */
        like[i].h = line;
        if (i > 4) {
            aes_in[0] = aes_global[2];
            aes_from[0] = (void *)text[i];
            aes(35);
        }
    }
    like[0].next = -1;
    like[0].head = 1;
    like[0].tail = 7;
    like[0].type = G_BOX;
    like[0].spec = 0xFF1100;
    like[0].x = 16;
    like[0].y = line + 3;
    like[0].h = 7 * line;
    return looks(DESK, 0, like, 0, 5);
}

/* A program that starts another gets its bar back when that one ends. */
static int parent(void)
{
    static struct answer to;
    static char command[12];
    unsigned long at = (unsigned long)&to;
    int ok;

    command[0] = 9;
    command[1] = 'b';
    for (short i = 0; i < 8; i++)
        command[2 + i] = "0123456789ABCDEF"[at >> (28 - 4 * i) & 15];
    ok = Pexec(0, CHILD, command, 0L) == 12;
    return ok && to.block == 1 && as_before();
}

/* Menus that are large, or too far to the right */
static int odd_sizes(void)
{
    long most = Malloc(-1L);
    int ok;

    to_title(3, VIEW);
    to_item(3, TWO);
    click(4);
    ok = act_out() == MU_MESAG && told(VIEW, TWO) && message[7] == BOX2;
    normal(VIEW);
    ok &= as_before() && Malloc(-1L) == most;
    to_title(3, FAR);
    step(5, 'm', 0, wide - 20, item_y(SMALL));
    click(3);
    ok &= act_out() == MU_MESAG && told(FAR, SMALL) && menu[BOX3].x + 80 + 3 == wide;
    normal(FAR);
    return ok && as_before();
}

static short name_it(const char *name)
{
    aes_in[0] = aes_global[2];
    aes_from[0] = (void *)name;
    return aes(35);
}

/* The first menu: "About", and more names than a program has room for */
static int first_menu(void)
{
    static const char *const names[] = { "  Alarm", "  Bell", "  Calculator with a long name", "  Dial", "  Editor",
                                         "  Fonts", "  Games", "  Help" };
    int ok;

    to_title(3, DESK);
    to_item(3, ABOUT);
    click(3);
    ok = act_out() == MU_MESAG && told(DESK, ABOUT) && message[7] == BOX0;
    normal(DESK);
    ok &= as_before();
    to_title(3, DESK);
    step(3, 'm', 0, 60, line + 3 + line + 3);       /* the line in it */
    click(3);
    ok &= act_out() == MU_TIMER && as_before();

    for (short i = 0; i < 8; i++)
        ok &= name_it(names[i]) == i;
    to_title(3, DESK);
    step(3, 'm', 0, 60, line + 3 + 3 * line + 3);   /* the line above the accessories */
    click(3);
    ok &= act_out() == MU_TIMER && as_before();
    for (short i = 0; i < 8; i++) {
        to_title(3, DESK);
        step(3, 'm', 0, 60, line + 3 + (i + 4) * line + 3);
        click(3);
        ok &= act_out() == MU_MESAG && message[0] == 40 && message[4] == i && message[3] == i && menu[DESK].state == 0;
        ok &= as_before() && nothing_more();
    }
    return ok;
}

static int too_many_names(void)
{
    int ok = 1;

    for (short i = 8; i < 16; i++)
        ok &= name_it("  More") == i;
    ok &= name_it("  Too many") == -1;
    aes_in[0] = 7;                          /* nobody */
    aes_from[0] = "  Nobody";
    ok &= aes(35) == -1;
    return ok;
}

/* The pointer a program had, or had not, comes back. */
static int pointer(void)
{
    u32 *now = (u32 *)Logbase();
    int ok = 1, same = 1;

    for (u16 k = 0; k < 2; k++) {
        mouse_to(200, 100);
        graf_mouse(2);
        if (k)
            graf_mouse(256);
        Vsync();
        for (u16 i = 0; i < 8000; i++)
            during[i] = now[i];
        to_title(3, FILE);
        step(3, 'm', 0, 200, 100);
        click(2);
        ok &= act_out() == MU_TIMER;
        Vsync();
        for (u16 i = 0; i < 8000; i++)
            same &= during[i] == now[i];
        if (k)
            graf_mouse(257);
        graf_mouse(0);
    }
    return ok && same;
}

static int changing(void)
{
    int ok;

    aes_set(0, CLOSE, 1, 0, 0, 0);
    aes_from[0] = menu;
    ok = aes(31) == 1 && menu[CLOSE].state == CHECKED;
    aes_in[1] = 0;
    ok &= aes(31) == 1 && menu[CLOSE].state == 0;
    aes_set(0, TRASH, 1, 0, 0, 0);
    ok &= aes(32) == 1 && menu[TRASH].state == 0;
    aes_in[1] = 0;
    ok &= aes(32) == 1 && menu[TRASH].state == DISABLED;
    aes_in[0] = CLOSE;
    aes_from[1] = (void *)"  Shut";
    ok &= aes(34) == 1 && ((char *)menu[CLOSE].spec)[2] == 'S' && ((char *)menu[CLOSE].spec)[6] == 0;
    aes_set(0, VIEW, 0, 0, 0, 0);
    ok &= aes(33) == 1 && menu[VIEW].state == SELECTED && !as_before();
    normal(VIEW);
    ok &= as_before();
    aes_set(0, DESK, 0, 0, 0, 0);
    aes_from[0] = menu;
    ok &= aes(33) == 1 && !as_before();
    normal(DESK);
    return ok && as_before();
}

/* Results are shown at the end: the screen is what is tested. */
static struct { const char *name; int ok; } results[20];
static u16 n_results;

static void keep(const char *name, int ok)
{
    results[n_results].name = name;
    results[n_results++].ok = ok;
}

/* menu_popup at x, y while the steps are done.  -> the entry, or 0 */
static short pop(short item, short x, short y)
{
    struct popup m = { menu, BOX1, item, 0, 0 }, chosen = { 0, 0, 0, 0, 0 };
    short was;

    play(steps);
    aes_in[0] = x;
    aes_in[1] = y;
    aes_from[0] = &m;
    aes_from[1] = &chosen;
    was = aes(36);
    finish_script();
    n_steps = 0;
    return chosen.tree != menu || chosen.menu != BOX1 ? -1 : was ? chosen.item : 0;
}

/* A menu anywhere: a click takes an entry, or closes it; so does letting go after the mouse
   has moved with the button down.  It always fits on the screen. */
static int popping(void)
{
    short bottom = (line == 8 ? 200 : 400) - 5 * line - 3, x = menu[BOX1].x, y = menu[BOX1].y, state = menu[OPEN].state;
    int ok;

    step(10, 'm', 0, 110, 100 + line + 3);
    step(3, 'p', 0, 0, 0);
    click(3);
    snapshot = during;
    ok = pop(0, 100, 100) == CLOSE && as_before() && at(during, 90, 110) == at(before, 90, 110) && at(during, 150, 98) == at(before, 150, 98);
    for (short i = 101; i < 120; i++)       /* its border */
        ok &= at(during, 99, i) && at(during, 99, i) == at(during, 99, 101);
    /* beside it, on a line, and on what is disabled: nothing */
    step(10, 'm', 0, 50, 50);
    click(3);
    ok &= pop(0, 100, 100) == 0 && as_before();
    step(10, 'm', 0, 110, 100 + 3 * line + 3);
    click(3);
    ok &= pop(0, 100, 100) == 0 && as_before();
    /* that entry comes to the place; both edges */
    step(10, 'm', 0, 110, 103);
    click(3);
    ok &= pop(QUIT, 100, 100) == QUIT && as_before();
    step(10, 'm', 0, wide - 20, bottom + 3);
    click(3);
    ok &= pop(0, wide - 5, bottom + 20) == OPEN && as_before();
    /* the button is down from the beginning: the right one, without moving; then moved */
    step(3, 'm', 0, 110, 103);
    step(3, 'b', 1, 0, 0);
    play(steps);
    finish_script();
    n_steps = 0;
    step(10, 'b', 0, 0, 0);
    step(10, 'm', 0, 110, 100 + 4 * line + 3);
    click(3);
    ok &= pop(0, 100, 100) == QUIT;
    step(3, 'm', 0, 110, 90);
    step(3, 'b', 1, 0, 0);
    play(steps);
    finish_script();
    n_steps = 0;
    step(10, 'm', 1, 110, 103);
    step(10, 'b', 0, 0, 0);
    ok &= pop(0, 100, 100) == OPEN && as_before();
    return ok && nothing_more() && menu[BOX1].x == x && menu[BOX1].y == y && menu[OPEN].state == state;
}

/* Called in user mode. */
void test_menus(void)
{
    u32 *room = (u32 *)Malloc(3 * 32000L), *screen = (u32 *)Logbase();
    u32 noise = 0x12345678;

    before = room;
    during = room + 8000;
    expected = room + 16000;
    rez_now = Getrez();
    line = rez_now == 2 ? 16 : 8;
    wide = rez_now ? 640 : 320;
    n_steps = n_results = 0;
    Supexec(hook);
    aes(10);
    build();
    mouse_to(200, 100);
    graf_mouse(256);
    for (u16 i = 0; i < 8000; i++)
        screen[i] = noise = noise << 1 | ((noise >> 31 ^ noise >> 21) & 1);
    graf_mouse(257);
    aes_in[0] = -1;
    keep("menu_bar: nobody's", aes(30) == -1);
    aes_in[0] = 1;
    aes_from[0] = menu;
    keep("menu_bar", aes(30) == 1 && menu[ROOT].x == 0 && menu[ROOT].w == wide && menu[BAR].w == wide);
    aes_in[0] = -1;
    keep("menu_bar: whose", aes(30) == aes_global[2]);
    take(before);
    keep("menus by click", clicking());
    keep("menu_click", by_click(0, 1) == 0 && by_click(1, 0) == 0);
    /* from here on as in GEM */
    keep("menu choice", choosing());
    keep("menu press, slide", pressing());
    keep("menu without choice", not_choosing());
    keep("menu looks", looks(FILE, OPEN, menu, BOX1, OPEN) && looks(FILE, QUIT, menu, BOX1, QUIT));
    keep("menu sizes", odd_sizes());
    keep("menu of the parent", parent());
#ifndef PROGRAM     /* the first menu has the accessories of the machine in it */
    keep("menu_register, first menu", first_menu());
    keep("menu names full", too_many_names());
#endif
    keep("menu gives pointer back", pointer());
    keep("menu_icheck _ienable _text", changing());
    by_click(1, 1);
    keep("menu_popup", popping());
    aes_in[0] = 0;
    aes(30);
    to_title(3, FILE);
    to_item(4, CLOSE);
    click(3);
    keep("menu_bar off", act_out() == MU_BUTTON && as_before() && aes_out[2] == item_y(CLOSE));
    Vsync();
    nothing_more();
    aes(19);
#ifndef PROGRAM
    aes(10);
    {
        int ok = name_it("  First") == 0;

        aes(19);
        aes(10);
        aes_in[0] = 1;
        aes_from[0] = menu;
        aes(30);
        keep("appl_exit frees names", ok);
        by_click(0, 1);
        keep("first menu looks", first_looks());
        by_click(1, 1);
        aes(19);
    }
#endif
    Supexec(unhook);
    Mfree(room);
    for (u16 i = 0; i < n_results; i++)
        check(results[i].name, results[i].ok);
}
