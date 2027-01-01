/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - an accessory that does what it is told by messages.  See beside.c.
 */
#include "trap.h"
#include "../programs/page.h"
#include "../programs/aes.h"

static const char *const names[] = { "  Guest", "  Second name" };      /* need fixing up */
static short cleared[300], opened, closed, number, second;

/* Wait for messages, and do what they say. */
long main(struct page *page, long accessory)
{
    short id = aes(10), m[8], window = 0;
    long all = 0;

    for (short i = 0; i < 300; i++)
        all |= cleared[i];
    aes_in[0] = id;
    aes_from[0] = (void *)names[0];
    number = aes(35);
    aes_in[0] = id;
    aes_from[0] = (void *)names[1];
    second = aes(35);
    for (;;) {
        short to, a = 0, b = 0;

        aes_from[0] = m;
        aes(23);
        if (m[0] == 40)
            opened++;
        if (m[0] == 41)
            closed += m[3] == number || m[3] == second ? 1 : 100;
        if (m[0] != 100)
            continue;
        to = m[1];
        switch (m[3]) {
        case 0:                             /* is everything as it should be? */
            a = accessory == (long)page && !page->parent && !all && page->bss_size >= 600 && page->low == (char *)page &&
                page->high >= page->bss + page->bss_size + 512 &&
                page->high < page->bss + page->bss_size + 520 && Super(1L) == 0 && page->environment;
            b = id;
            break;
        case 1:
            aes_in[0] = 0x0F;
            aes_set(1, 0, 20, 320, 180, 0);
            window = aes(100);
            aes_in[0] = window;
            aes_set(1, 40, 40, 100, 60, 0);
            aes(101);
            a = window;
            break;
        case 2:
            a = Malloc(5000L) > 0;
            b = Fopen("A:\\EMPTY.DAT", 0);
            break;
        case 3:                             /* how often was it opened and closed? */
            a = opened;
            b = closed;
            opened = closed = 0;
            break;
        case 4:
            return 5;
        case 5:                             /* it says goodbye, and stays */
            aes(19);
            a = 1;
            break;
        case 6:                             /* another program */
            {
                static long answer[16];
                static char command[16];
                unsigned long at = (unsigned long)answer;

                command[0] = 9;
                command[1] = 'z';           /* nothing it knows */
                for (short i = 9; i >= 2; i--, at >>= 4)
                    command[i] = "0123456789ABCDEF"[at & 15];
                a = Pexec(0, "A:\\CHILD.PRG", command, 0L);
            }
            break;
        case 7:                             /* play what the message points to */
            aes_in[0] = m[6];
            aes_in[1] = m[7];
            aes_from[0] = *(void **)&m[4];
            a = aes(14);
            break;
        }
        m[0] = 200;
        m[1] = id;
        m[3] = a;
        m[4] = b;
        aes_in[0] = to;
        aes_in[1] = 16;
        aes_from[0] = m;
        aes(12);
    }
}
