/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - FILES.TOS of the test suite: files and folders through GEMDOS, on
 * the disk the program is started from.  It works in a folder FILES.TMP that it
 * makes and removes, and needs 400 free clusters.  The log is saved as FILES.TXT.
 */
#include "../src/boot.h"
#include "trap.h"
#include "log.h"

extern void test_files(void);
const char result_name[] = "FILES.TXT";     /* test/start.s saves the log there */

/* Called by test/start.s */
void test_main(void)
{
    test_files();
    report();
    test_log.magic = 0x54455354;
}
