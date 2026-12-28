/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * Shows the objects of the AES: a panel with buttons and a field to type in, and the dock.
 * They come from a resource file.
 *
 *   make build/show.prg build/show.rsc  a program for any TOS, and its file
 */
#include "../test/trap.h"
#include "page.h"
#include "vdi.h"
#include "aes.h"
#include "objects.h"

static short width, height;

static struct object *tree(short number)
{
    aes_in[0] = 0;
    aes_in[1] = number;
    aes(112);
    return aes_to[0];
}

static void draw(struct object *t)
{
    graf_mouse(256);                        /* first: it uses the same arrays */
    aes_set(0, 0, 8, 0, 0, width);
    aes_in[5] = height;
    aes_from[0] = t;
    aes(42);
    graf_mouse(257);
}

/* Change the state of an object and show it */
static void change(struct object *t, short number, short state)
{
    graf_mouse(256);
    aes_set(0, number, 0, 0, 0, width);
    aes_set(5, height, state, 1, 0, 0);
    aes_from[0] = t;
    aes(47);
    graf_mouse(257);
}

static short edit(struct object *t, short number, short key, short at, short kind)
{
    short to;

    graf_mouse(256);
    aes_in[0] = number;
    aes_in[1] = key;
    aes_in[2] = at;
    aes_in[3] = kind;
    aes_from[0] = t;
    aes(46);
    to = aes_out[1];
    graf_mouse(257);
    return to;
}

static short find(struct object *t, short x, short y)
{
    aes_set(0, 0, 8, x, y, 0);
    aes_from[0] = t;
    return aes(43);
}

/* A click on an object -> 1 if it ends the program */
static short click(struct object *t, short number)
{
    struct object *o;

    if (number < 0)
        return 0;
    o = &t[number];
    if (!(o->flags & SELECTABLE) || o->state & DISABLED)
        return 0;
    if (o->flags & RBUTTON) {               /* only one of them */
        short parent = o->next, last = number;

        while (t[parent].tail != last)
            last = parent, parent = t[parent].next;
        for (short n = t[parent].head; n != parent; n = t[n].next)
            if (n != number && t[n].state & SELECTED)
                change(t, n, t[n].state & ~SELECTED);
        if (!(o->state & SELECTED))
            change(t, number, o->state | SELECTED);
        return 0;
    }
    change(t, number, o->state ^ SELECTED);
    return o->flags & EXIT;
}

/* Show both trees, and take clicks and keys until OK, Cancel, Return or Esc. */
long main(struct page *page)
{
    struct object *panel, *dock;
    short field = 0, at, what, mx, my, end = 0;

    (void)page;
    if (aes(10) < 0) {
        Cconws("\r\nThis program needs the AES, and this\r\nsystem has none yet.\r\n\nPress a key.");
        Cnecin();
        return 1;
    }
    aes(77);
    contrl[6] = aes_out[0];
    open_vdi(100);
    width = intout[0] + 1;
    height = intout[1] + 1;
    aes_from[0] = "SHOW.RSC";
    if (aes(110) != 1) {
        Cconws("\r\nThis program needs resource files:\r\nSHOW.RSC could not be loaded.\r\n\nPress a key.");
        Cnecin();
        return 1;
    }
    graf_mouse(256);
    vdi1(23, 2);
    vdi1(24, 4);
    vdi1(25, 1);
    corners(0, 0, width - 1, height - 1);
    vdi(114, 2, 0);
    graf_mouse(257);
    graf_mouse(0);

    panel = tree(0);
    dock = tree(1);
    panel[0].x = (width - panel[0].w) / 2;
    dock[0].x = (width - dock[0].w) / 2;
    dock[0].h = 24;
    dock[0].y = height - 30;
    panel[0].y = (dock[0].y - panel[0].h) / 2;
    while (!(panel[field].flags & EDITABLE))
        field++;
    draw(panel);
    draw(dock);
    at = edit(panel, field, 0, 0, 1);
    while (!end) {
        aes_in[0] = MU_KEYBD | MU_BUTTON;
        aes_in[1] = aes_in[2] = aes_in[3] = 1;
        what = aes(25);
        mx = aes_out[1];
        my = aes_out[2];
        if (what & MU_KEYBD) {
            short key = aes_out[5];

            if ((key & 0xFF) == 13 || (key & 0xFF) == 27)
                break;
            at = edit(panel, field, key, at, 2);
        }
        if (what & MU_BUTTON) {
            end = click(panel, find(panel, mx, my));
            click(dock, find(dock, mx, my));
            aes_set(0, 1, 1, 0, 0, 0);      /* until it is let go */
            aes(21);
        }
    }
    aes(111);
    vdi(101, 0, 0);
    aes(19);
    return 0;
}
