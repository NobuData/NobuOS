/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * Does again what the user did: a desk accessory for appl_trecord and appl_tplay.  It
 * writes down the next 600 things the mouse and the keys do, in any program, and then
 * plays them, as fast as they were or twice as fast.
 *
 *   make build/again.acc                for any TOS; goes into the root folder of the boot disk
 */
#include "../test/trap.h"
#include "page.h"
#include "aes.h"

enum { THINGS = 600 };

/* What the AES writes down: 0 time, 1 buttons, 2 mouse, 3 key */
static struct { unsigned short what; unsigned long value; } things[THINGS];

static short alert(const char *text)
{
    aes_in[0] = 1;
    aes_from[0] = (void *)text;
    return aes(52);
}

/* Write down, ask, play. */
static void again(void)
{
    short n, how;

    if (alert("[1][What you do next with the mouse|and the keys is written down,|for a few seconds of moving.][ Begin | Cancel ]") != 1)
        return;
    aes_in[0] = THINGS;
    aes_from[0] = things;
    n = aes(15);                            /* appl_trecord */
    if (n <= 0) {
        alert("[1][This AES cannot write down|what you do.][ OK ]");
        return;
    }
    how = alert("[2][That is written down.|Do it again?][ Again | Faster | No ]");
    if (how == 3)
        return;
    aes_in[0] = n;
    aes_in[1] = how == 2 ? 200 : 100;
    aes_from[0] = things;
    aes(14);                                /* appl_tplay */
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
