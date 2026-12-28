/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * Shows the events of the AES as they come: keys, clicks, and the mouse entering or leaving
 * a field.  Every field has another shape of the mouse.
 *
 *   make build/watch.prg                a program for any TOS
 */
#include "../test/trap.h"
#include "page.h"
#include "vdi.h"
#include "aes.h"

static short width, height, line, handle, pens;

/* Replace a line of text: 0 to 3 from the bottom up */
static void say(short row, const char *s)
{
    short y = height - 6 - row * (line + 3), n = 0;

    graf_mouse(256);
    vdi1(25, 0);
    corners(8, y - line + 1, width, y + 2);
    vdi(114, 2, 0);
    for (; s[n]; n++)
        intin[n] = (unsigned char)s[n];
    ptsin[0] = 8;
    ptsin[1] = y;
    vdi(8, 1, n);
    graf_mouse(257);
}

static char *put(char *to, const char *s)
{
    while (*s)
        *to++ = *s++;
    *to = 0;
    return to;
}

static char *put_number(char *to, unsigned short n)
{
    char s[6];
    short at = 5;

    s[at] = 0;
    do
        s[--at] = '0' + n % 10;
    while (n /= 10);
    return put(to, s + at);
}

/* The corners of field i */
static void field(short i, short *x, short *y, short *w, short *h)
{
    *w = (width - 40) / 4;
    *h = height / 5;
    *x = 8 + (i & 3) * (*w + 8);
    *y = 12 + line + (i >> 2) * (*h + 8);
}

static short field_at(short mx, short my)
{
    for (short i = 0; i < 8; i++) {
        short x, y, w, h;

        field(i, &x, &y, &w, &h);
        if (mx >= x && mx < x + w && my >= y && my < y + h)
            return i;
    }
    return -1;
}

/* Fill a field: its color says whether the mouse is in it. */
static void paint(short i, short color)
{
    short x, y, w, h;

    field(i, &x, &y, &w, &h);
    graf_mouse(256);
    vdi1(25, 1);
    corners(x, y, x + w - 1, y + h - 1);
    vdi(114, 2, 0);
    vdi1(25, color);
    corners(x + 1, y + 1, x + w - 2, y + h - 2);
    vdi(114, 2, 0);
    graf_mouse(257);
}

/* Wait for something, say what it was, until Esc is pressed. */
long main(struct page *page)
{
    static const char *const names[] = { "arrow", "text", "busy", "finger", "hand", "thin cross", "thick cross", "outline" };
    static char text[60];
    short in = -1;

    (void)page;
    if (aes(10) < 0) {
        Cconws("\r\nThis program needs the AES, and this\r\nsystem has none yet.\r\n\nPress a key.");
        Cnecin();
        return 1;
    }
    aes(77);
    line = aes_out[2];
    contrl[6] = aes_out[0];
    handle = open_vdi(100);
    width = intout[0] + 1;
    height = intout[1] + 1;
    pens = intout[13];
    graf_mouse(256);
    vdi(3, 0, 0);
    graf_mouse(257);
    for (short i = 0; i < 8; i++)
        paint(i, 0);
    say(3, "Move, click or type. Esc ends.");
    for (;;) {
        short x, y, w, h, what;
        char *to = text;

        aes_in[0] = MU_KEYBD | MU_BUTTON | MU_TIMER | (in < 0 ? 0 : MU_M1);
        aes_in[1] = 2;
        aes_in[2] = aes_in[3] = 1;
        if (in >= 0) {
            field(in, &x, &y, &w, &h);
            aes_set(4, 1, x, y, w, h);
        }
        aes_in[14] = in < 0 ? 50 : 1000;
        aes_in[15] = 0;
        what = aes(25);
        if (what & MU_KEYBD) {
            if ((aes_out[5] & 0xFF) == 27)
                break;
            to = put(to, "Key: ");
            if ((aes_out[5] & 0xFF) > 32)
                *to++ = aes_out[5];
            to = put(to, "  scan code ");
            put_number(to, (unsigned short)aes_out[5] >> 8);
            say(2, text);
        } else if (what & MU_BUTTON) {
            to = put(to, aes_out[6] == 2 ? "Double click at " : "Click at ");
            to = put_number(to, aes_out[1]);
            to = put(to, ", ");
            put_number(to, aes_out[2]);
            say(1, text);
            aes_set(0, 1, 1, 0, 0, 0);      /* until it is let go: held down it would count again */
            aes(21);
        }
        x = field_at(aes_out[1], aes_out[2]);
        if (x != in) {
            if (in >= 0)
                paint(in, 0);
            in = x;
            if (in >= 0)
                paint(in, pens > 4 ? 4 : 1);
            graf_mouse(in < 0 ? 0 : in);
            to = put(text, "Mouse: ");
            put(to, in < 0 ? "outside" : names[in]);
            say(0, text);
        }
    }
    vdi(101, 0, 0);
    aes(19);
    return 0;
}
