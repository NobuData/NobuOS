/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * Does again what the user did: a desk accessory for appl_trecord and appl_tplay.  It
 * writes down what the mouse and the keys do, in any program, until both Shift keys are
 * pressed or there are 2000 things, and then plays them, as fast as they were or twice as fast.  What it wrote down it keeps in the
 * file AGAIN.REC, six bytes a thing, and plays that again whenever it is asked to.
 *
 *   make build/again.acc                for any TOS; goes into the root folder of the boot disk
 */
#include "../test/trap.h"
#include "page.h"
#include "aes.h"

enum { THINGS = 2000 };

/* What the AES writes down: 0 time, 1 buttons, 2 mouse, 3 key */
static struct { unsigned short what; unsigned long value; } things[THINGS];

static short alert(const char *text)
{
    aes_in[0] = 1;
    aes_from[0] = (void *)text;
    return aes(52);
}

static const char file[] = "AGAIN.REC";

static void play(short n, short speed)
{
    aes_in[0] = n;
    aes_in[1] = speed;
    aes_from[0] = things;
    aes(14);                                /* appl_tplay */
}

/* Write down, keep, ask, play; or play what was kept. */
static void again(void)
{
    short n, how, handle;

    how = alert("[1][What you do next is|written down.  Press both|Shift keys to end.][ Begin | Play file | Cancel ]");
    if (how == 2) {
        long size = -1;

        handle = Fopen(file, 0);
        if (handle >= 0) {
            size = Fread(handle, (long)sizeof things, things);
            Fclose(handle);
        }
        if (size < 6)
            alert("[1][There is no AGAIN.REC here.][ OK ]");
        else
            play((unsigned short)size / 6, 100);
        return;
    }
    if (how != 1)
        return;
    aes_in[0] = THINGS;
    aes_from[0] = things;
    n = aes(15);                            /* appl_trecord */
    if (n <= 0) {
        alert("[1][This AES cannot write down|what you do.][ OK ]");
        return;
    }
    how = alert("[2][That is written down.|Do it again?][ Again | Faster | No ]");
    if (how != 3)
        play(n, how == 2 ? 200 : 100);
    handle = Fcreate(file, 0);              /* and keep it */
    if (handle >= 0) {
        Fwrite(handle, (long)n * 6, things);
        Fclose(handle);
    }
}

/* As an accessory it waits in the menu; as a program it does it once. */
long main(struct page *page, long accessory)
{
    short m[8], id = aes(10), number;

    (void)page;
    if (!accessory) {
        again();
        aes(19);
        return 0;
    }
    aes_in[0] = id;
    aes_from[0] = "  Do it again";
    number = aes(35);
    for (;;) {
        aes_from[0] = m;
        aes(23);                            /* evnt_mesag */
        if (m[0] == 40 && (m[4] == number || m[3] == number))
            again();
    }
}
