/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS demo - fill the screen with text, 100 pages of it.
 *
 * make B=build/page PAGE=blit_text, or PAGE=cpu_text for the CPU version.
 */
#include "../src/boot.h"

extern void PAGE(const struct text *t);

enum { LINES = 23, WIDTH = 40, PAGES = 100 };

/* Replaces the test run.  Called in supervisor mode. */
void run_tests(void)
{
    static const char passage[] =
        "The Blitter was built to move blocks of memory, and a line of text is a "
        "block of memory once somebody has put the letters next to each other. So "
        "the processor sets the type and the Blitter prints it, one whole line at "
        "a time, in four colour planes. Every page here holds 920 letters. ";
    static const u8 colours[] = { C_TEXT, C_FAIL, C_PASS, C_MARCH };
    struct fill bottom = { 0, 184, 319, 199, C_BG, 1, 0 };
    u32 start = REG32(0x4BA), time;
    u16 at = 0, c;

    for (u16 page = 0; page < PAGES; page++)
        for (u16 line = 0; line < LINES; line++) {
            struct text t = { 0, line * 8, colours[page & 3], 1, passage + at, WIDTH };

            PAGE(&t);
            at += WIDTH;
            if (at > sizeof passage - 1 - WIDTH)
                at -= sizeof passage - 1 - WIDTH;
        }
    time = (REG32(0x4BA) - start) / 2;          /* hundredths of a second */
    blit_fill(&bottom);
    c = dec(COL(1), 188, C_TEXT, PAGES);
    c = text(c, 188, C_TEXT, " pages in ");
    c = dec(c, 188, C_TEXT, (u16)time / 100);
    c = text(c, 188, C_TEXT, ".");
    time = (u16)time % 100;
    c = dec(c, 188, C_TEXT, (u16)time / 10);
    c = dec(c, 188, C_TEXT, (u16)time % 10);
    text(c, 188, C_TEXT, " s");
    for (;;)
        ;
}
