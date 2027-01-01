/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - VDI.TOS of the test suite: the drawing tests of test/vdi.c as
 * a program.  Every picture is drawn on the screen and compared, pixel for
 * pixel, with what the slow models in the program expect, in the resolution
 * the program is started in.  The log is saved as VDI.TXT.
 */
#include "../src/boot.h"
#include "trap.h"
#include "draw.h"
#include "log.h"

u32 test_screen, test_room;
const char result_name[] = "VDI.TXT";       /* test/start.s saves the log there */

/* Called by test/start.s */
void test_main(void)
{
    static const char *const names[] = { "low: ", "medium: ", "high: " };
    long stack;

    test_room = Malloc(TEST_ROOM);
    if ((long)test_room <= 0) {
        check("memory for the pictures", 0);
        return;
    }
    Cconws("\033f");                        /* no cursor in the pictures */
    where = names[Getrez() & 3];
    test_screen = Logbase();
    stack = Super(0L);                      /* the tests read system variables */
    make_noise();
    test_vdi();
    Super(stack);
    where = 0;
    report();
    test_log.magic = 0x54455354;
}
