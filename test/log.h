/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - the log of results.  Included once by what has test_main: the
 * test ROM (calls.c) and each program of the test suite.
 */
#ifndef LOG_H
#define LOG_H

/* The log: "ok   name" or "FAIL name" lines, read by tools/runtests.py. */
struct log { u32 magic; u16 length; u16 passed; u16 failed; char text[2560]; };
struct log test_log;

/* Medium resolution gets the same tests, marked in the log. */
static const char *where;

static void put(const char *s)
{
    while (*s)
        test_log.text[test_log.length++] = *s++;
}

/* Record one result, and show it.  When the log gets long, only failures are kept. */
void check(const char *name, int ok)
{
    u16 from = test_log.length;

    put(ok ? "ok   " : "FAIL ");
    if (where)
        put(where);
    put(name);
    put("\r\n");
    test_log.text[test_log.length] = 0;
    Cconws(test_log.text + from);
    if (ok && from > 1536)
        test_log.length = from;
    if (ok)
        test_log.passed++;
    else
        test_log.failed++;
}

/* End with a clean screen: the totals, and whatever failed. */
static void report(void)
{
    char number[8];
    const char *line = test_log.text;

    Cconws("\033E");
    for (u16 i = 0; i < 2; i++) {
        u16 n = i ? test_log.failed : test_log.passed, at = 7;

        number[at] = 0;
        do {
            number[--at] = '0' + n % 10;
            n /= 10;
        } while (n);
        Cconws(number + at);
        Cconws(i ? " failed\r\n\n" : " passed, ");
#ifdef PROGRAM                              /* the saved list ends with the totals */
        put(number + at);
        put(i ? " failed\r\n" : " passed, ");
#endif
    }
    while (line < test_log.text + test_log.length && (line[0] == 'o' || line[0] == 'F')) {
        char *end = (char *)line;

        while (*end != '\n')
            end++;
        if (line[0] == 'F') {
            char keep = end[1];

            end[1] = 0;
            Cconws(line);
            end[1] = keep;
        }
        line = end + 1;
    }
}

#endif
