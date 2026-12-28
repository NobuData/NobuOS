/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * Shows a dialog, the alerts and the file selector of the AES.
 *
 *   make build/dialogs.prg build/dialogs.rsc    a program for any TOS, and its file
 */
#include "../test/trap.h"
#include "page.h"
#include "vdi.h"
#include "aes.h"
#include "objects.h"

/* As tools/mkrsc.py numbers them when it makes dialogs.rsc */
enum { DESK = 4, ABOUT = 6, OPEN = 9, SETTINGS, QUIT = 12, FIRST_ALERT = 15 };

static short width, height, line;
static struct object *menu, *settings;
static char said[40];

static struct object *tree(short number)
{
    aes_in[0] = 0;
    aes_in[1] = number;
    aes(112);
    return aes_to[0];
}

/* The background, and what happened last in the middle of the lowest line */
static void redraw(void)
{
    short n = 0;

    while (said[n])
        n++;
    graf_mouse(256);
    vdi1(23, 2);
    vdi1(24, 2);
    vdi1(25, 1);
    corners(0, line + 3, width - 1, height - 1);
    vdi(114, 2, 0);
    if (n) {
        for (short i = 0; i < n; i++)
            intin[i] = said[i];
        ptsin[0] = (width - n * 8) / 2;
        ptsin[1] = height - line;
        vdi(8, 1, n);
    }
    graf_mouse(257);
}

static void say(const char *what)
{
    short n = 0;

    said[n++] = ' ';
    while (*what && n < 38)
        said[n++] = *what++;
    said[n++] = ' ';
    said[n] = 0;
    redraw();
}

static short alert(short standard, const char *text)
{
    aes_in[0] = standard;
    aes_from[0] = (void *)text;
    return aes(52);
}

/* form_dial with the place that form_center gave */
static void dial(short what, const short *place)
{
    aes_in[0] = what;
    for (short i = 1; i < 9; i++)
        aes_in[i] = place[(i - 1) & 3];
    aes(51);
}

static void ask_settings(void)
{
    short place[4], button;

    aes_from[0] = settings;
    aes(54);
    for (short i = 0; i < 4; i++)
        place[i] = aes_out[i + 1];
    dial(0, place);
    aes_set(0, 0, 8, place[0], place[1], place[2]);
    aes_in[5] = place[3];
    aes_from[0] = settings;
    aes(42);
    aes_in[0] = 0;
    aes_from[0] = settings;
    button = aes(50) & 0x7FFF;
    settings[button].state &= ~SELECTED;
    dial(3, place);
    say(settings[button].flags & DEFAULT ? "Settings: OK" : "Settings: Cancel");
}

static void choose_file(void)
{
    static char path[128] = "", file[13] = "";

    aes_from[0] = path;
    aes_from[1] = file;
    aes_from[2] = (void *)"Open a file";
    if (!aes(91))
        alert(1, "[1][There is not enough memory.][ OK ]");
    else
        say(!aes_out[1] ? "Open: Cancel" : file[0] ? file : "Open: OK, without a name");
}

static void one_alert(short number)
{
    static const char *const texts[] = {
        "[1][Your changes are not saved.|Save them now?][Save|Don't save|Cancel]",
        "[2][Do you like this so far?][Yes|No]",
        "[3][This cannot be undone.][Stop|Go on]",
        "[4][NobuOS is written from|scratch for the Atari STE.][ OK ]",
        "[5][This disk is not formatted.|Format it?][Format|Cancel]"
    };
    static const char *const answers[] = { "The first answer", "The second answer", "The third answer" };

    say(answers[alert(1, texts[number]) - 1]);
}

/* Show the menu, and what is chosen from it, until Quit. */
long main(struct page *page)
{
    short message[8], end = 0;

    (void)page;
    if (aes(10) < 0) {
        Cconws("\r\nThis program needs the AES.\r\n\nPress a key.");
        Cnecin();
        return 1;
    }
    aes(77);
    contrl[6] = aes_out[0];
    open_vdi(100);
    width = intout[0] + 1;
    height = intout[1] + 1;
    line = height == 400 ? 16 : 8;
    graf_mouse(0);
    aes_from[0] = "DIALOGS.RSC";
    if (aes(110) != 1) {
        alert(1, "[3][DIALOGS.RSC is missing.][ OK ]");
        return 1;
    }
    menu = tree(0);
    settings = tree(1);
    aes_in[0] = 1;
    aes_from[0] = menu;
    aes(30);
    say("Choose something from the menu");
    while (!end) {
        aes_from[0] = message;
        aes(23);
        if (message[0] != 10)
            continue;
        switch (message[4]) {
        case ABOUT: alert(1, "[4][Dialogs, alerts and the|file selector of NobuOS][ OK ]"); break;
        case OPEN: choose_file(); break;
        case SETTINGS: ask_settings(); break;
        case QUIT: end = 1; break;
        default: one_alert(message[4] - FIRST_ALERT);
        }
        aes_in[0] = message[3];
        aes_in[1] = 1;
        aes_from[0] = menu;
        aes(33);
    }
    aes_in[0] = 0;
    aes_from[0] = menu;
    aes(30);
    aes(111);
    vdi(101, 0, 0);
    aes(19);
    return 0;
}
