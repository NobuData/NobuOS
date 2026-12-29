/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * Shows the menu bar of the AES.  The menu comes from a resource file.
 *
 *   make build/menus.prg build/menus.rsc    a program for any TOS, and its file
 */
#include "../test/trap.h"
#include "page.h"
#include "vdi.h"
#include "aes.h"
#include "objects.h"

/* As tools/mkrsc.py numbers them when it makes menus.rsc */
enum { DESK = 4, ABOUT = 6, OPEN = 9, FOLDER, TRASH = 12, QUIT = 14, LIGHT = 17, MEDIUM, DARK, EMPTYING = 22, BEE, HOVER };
enum { SAID = 2 };                          /* in the panel */

static short width, height, line;
static struct object *menu, *panel;

static struct object *tree(short number)
{
    aes_in[0] = 0;
    aes_in[1] = number;
    aes(112);
    return aes_to[0];
}

static void redraw(void)
{
    static const short shade[] = { 2, 4, 6 };
    short now = 0;

    while (!(menu[LIGHT + now].state & CHECKED))
        now++;
    graf_mouse(256);
    vdi1(24, shade[now]);
    corners(0, line + 3, width - 1, height - 1);
    vdi(114, 2, 0);
    aes_set(0, 0, 8, 0, 0, width);
    aes_in[5] = height;
    aes_from[0] = panel;
    aes(42);
    graf_mouse(257);
}

static void say(const char *what)
{
    char *to = ((struct text_info *)panel[SAID].spec)->text;

    while (*what == ' ')
        what++;
    for (short n = 0; n < 30 && *what && !(what[0] == ' ' && what[1] == ' '); n++)
        *to++ = *what++;
    *to = 0;
}

static void check_it(short item, short on)
{
    aes_in[0] = item;
    aes_in[1] = on;
    aes_from[0] = menu;
    aes(31);
}

/* Do menus open with a click, or when the mouse comes by? */
static void menu_click(short click)
{
    aes_in[0] = click;
    aes_in[1] = 1;
    aes(37);
}

/* An entry was chosen.  -> 1 for the one that ends the program */
static short chosen(short item)
{
    const char *name = (const char *)menu[item].spec;

    if (item == QUIT)
        return 1;
    if (item >= LIGHT && item <= DARK) {
        for (short i = LIGHT; i <= DARK; i++)
            check_it(i, i == item);
    } else if (item == EMPTYING) {
        short on = !(menu[item].state & CHECKED);

        check_it(item, on);
        aes_in[0] = TRASH;
        aes_in[1] = on;
        aes(32);
    } else if (item == BEE) {
        short on = !(menu[item].state & CHECKED);

        check_it(item, on);
        graf_mouse(on ? 2 : 0);
    } else if (item == HOVER) {             /* for all programs, until Quit */
        short on = !(menu[item].state & CHECKED);

        check_it(item, on);
        menu_click(!on);
    }
    say(name);
    redraw();
    return 0;
}

/* Show the menu and what is chosen from it, until Quit or Esc. */
long main(struct page *page)
{
    static const char *const names[] = { "  Calculator", "  Clock", "  Control panel", "  Notepad" };
    short message[8], id, end = 0;

    (void)page;
    id = aes(10);
    if (id >= 0) {
        aes(77);
        contrl[6] = aes_out[0];
        aes_from[0] = "MENUS.RSC";
    }
    if (id < 0 || aes(110) != 1) {
        Cconws("\r\nThis program needs an AES with resource\r\nfiles, and MENUS.RSC.\r\n\nPress a key.");
        Cnecin();
        return 1;
    }
    open_vdi(100);
    width = intout[0] + 1;
    height = intout[1] + 1;
    line = height == 400 ? 16 : 8;
    vdi1(23, 2);
    vdi1(25, 1);
    menu = tree(0);
    panel = tree(1);
    panel[0].x = (width - panel[0].w) / 2;
    panel[0].y = height - panel[0].h - 3 * line;
    redraw();
    graf_mouse(0);
    aes_in[0] = 1;
    aes_from[0] = menu;
    if (aes(30) != 1) {
        ((struct text_info *)panel[1].spec)->text = "This system has no menus yet";
        redraw();
    }
    /* stand-ins until there are accessories */
    for (short i = 0; i < 4; i++) {
        aes_in[0] = id;
        aes_from[0] = (void *)names[i];
        aes(35);
    }
    while (!end) {
        short what;

        aes_in[0] = MU_KEYBD | MU_MESAG;
        aes_from[0] = message;
        what = aes(25);
        if (what & MU_KEYBD && ((aes_out[5] & 0xFF) == 27 || (aes_out[5] & 0xFF) == 17))
            break;
        if (!(what & MU_MESAG))
            continue;
        if (message[0] == 10) {
            end = chosen(message[4]);
            aes_in[0] = message[3];
            aes_in[1] = 1;
            aes_from[0] = menu;
            aes(33);
        } else if (message[0] == 40 && message[4] >= 0 && message[4] < 4) {
            say(names[message[4]]);
            redraw();
        }
    }
    menu_click(1);
    aes_in[0] = 0;
    aes_from[0] = menu;
    aes(30);
    aes(111);
    vdi(101, 0, 0);
    aes(19);
    return 0;
}
