/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * The program NobuOS starts until there are disks to start one from.  An
 * ordinary TOS program: it only makes system calls and runs in user mode.
 */
#include "../test/trap.h"
#include "page.h"

static void number(unsigned short n)
{
    char s[8], *p = s + 7;

    *p = 0;
    do
        *--p = '0' + n % 10;
    while (n /= 10);
    Cconws(p);
}

static void address(const void *a)
{
    unsigned long v = (unsigned long)a;
    char s[8];

    for (short i = 5; i >= 0; i--, v >>= 4)
        s[i] = "0123456789ABCDEF"[v & 15];
    s[6] = 0;
    Cconws(s);
}

static void free_memory(void)
{
    number(Malloc(-1L) >> 10);
    Cconws(" KB free\r\n");
}

/* Show where the program is, then act on keys until told to quit. */
long main(const struct page *page)
{
    Cconws("\033E\033pNobuOS\033q  A program is running.\r\n\nLoaded at ");
    address(page->text);
    Cconws(", ");
    number(page->text_size + page->data_size);
    Cconws(" bytes\r\n");
    free_memory();
    Cconws("\nM  take 64 KB and never free it\r\n"
           "Q  quit\r\n"
           "Any other key is shown.\r\n\n\033e");
    for (;;) {
        char key = Cnecin();

        if (key == 'q' || key == 'Q')
            return 0;
        if (key == 'm' || key == 'M') {
            char *block = (char *)Malloc(65536L);

            if (block) {
                Cconws("\r\n64 KB at ");
                address(block);
                Cconws(", ");
            } else {
                Cconws("\r\nNo 64 KB left, ");
            }
            free_memory();
        } else {
            Cconout(key);
            if (key == '\r')
                Cconout('\n');
        }
    }
}
