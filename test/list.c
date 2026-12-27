/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS demo - scroll 200 numbered lines up the console.
 *
 * make B=build/list LIST=strings, or LIST=letters for one Cconout per letter.
 */
#include "../src/boot.h"
#include "trap.h"

enum { LINES = 200, WIDTH = 39 };

static __attribute__((unused)) void letters(const char *s)
{
    while (*s)
        T_ww(1, 2, *s++);                   /* Cconout */
}

static __attribute__((unused)) void strings(const char *s)
{
    Cconws(s);
}

/* n in the last places of a field */
static void digits(char *end, u16 n)
{
    do
        *end-- = '0' + n % 10;
    while (n /= 10);
}

/* Replaces the test run.  Called in supervisor mode. */
void run_tests(void)
{
    static const char passage[] =
        "the console scrolls with one Blitter copy and prints a string as a single run of letters ";
    static const char colors[] = "/!\"$";
    char line[WIDTH + 9], total[8] = "   .  s";
    u32 start;
    u16 at = 0, time;

    set_palette();
    console_init();
    start = REG32(0x4BA);
    for (u16 n = 1; n <= LINES; n++) {
        char *s = line;

        *s++ = '\r';
        *s++ = '\n';
        *s++ = '\033';
        *s++ = 'b';
        *s++ = colors[n / 25 & 3];
        s[0] = s[1] = s[2] = s[3] = ' ';
        digits(s + 2, n);
        for (u16 i = 4; i < WIDTH; i++) {
            s[i] = passage[at++];
            if (at == sizeof passage - 1)
                at = 0;
        }
        s[WIDTH] = 0;
        LIST(line);
    }
    time = (u16)(REG32(0x4BA) - start) / 2; /* hundredths of a second */
    digits(total + 2, time / 100);
    total[4] = '0' + time / 10 % 10;
    total[5] = '0' + time % 10;
    Cconws("\r\n\n\033b/200 lines in");
    Cconws(total);
    for (;;)
        ;
}
