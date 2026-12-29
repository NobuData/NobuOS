/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * Says how much memory is free: something small for the AUTO folder.
 *
 *   make build/memory.prg               a program for any TOS
 */
#include "../test/trap.h"
#include "page.h"

/* Print it, and end. */
long main(struct page *page)
{
    unsigned short n = Malloc(-1L) >> 10;
    char s[8], *p = s + 7;

    (void)page;
    *p = 0;
    do
        *--p = '0' + n % 10;
    while (n /= 10);
    Cconws("  ");
    Cconws(p);
    Cconws(" KB of memory are free.\r\n");
    return 0;
}
