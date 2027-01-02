/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - AES.TOS of the test suite: the AES tests as a program.  They work the
 * mouse and the keys themselves, through NobuOS's call for that (Ikbdin, XBIOS 200), so
 * this program runs on NobuOS only.  The log is saved as AES.TXT.
 */
#include "../src/boot.h"
#include "trap.h"
#include "draw.h"
#include "log.h"

#include "child.h"

extern void test_aes(void), test_menus(void), test_asking(void), test_frames(void);
extern void test_objects(void), test_resources(void);
u32 test_screen, test_room;                 /* see test/draw.h */

/* long run_child(...): start CHILD.PRG, which is beside this program, with a letter for
   what to do.  -> what Pexec says */
long run_child(char what, unsigned short mode, const char *path)
{
    static struct answer answer;
    static char command[16];
    u32 at = (u32)&answer;

    command[0] = 9;
    command[1] = what;
    for (u16 i = 9; i >= 2; i--, at >>= 4)
        command[i] = "0123456789ABCDEF"[at & 15];
    return Pexec(mode, path, command, 0L);
}
const char result_name[] = "AES.TXT";       /* test/start.s saves the log there */

/* Called by test/start.s */
void test_main(void)
{
    if (Ikbdin(-1) == 200)                  /* a call that is not there returns its number */
        check("NobuOS, for working the mouse and the keys", 0);
    else {
        Cconws("\033f");                    /* no cursor blinking in the pictures */
        test_aes();
        test_menus();
        test_asking();
        test_frames();
        test_resources();
        test_room = Malloc(TEST_ROOM);
        if ((long)test_room > 0) {          /* the objects are drawn over noise and compared */
            long stack;

            test_screen = Logbase();
            stack = Super(0L);
            make_noise();
            test_objects();
            Super(stack);
            Cconws("\033E");
        } else
            check("memory for the pictures", 0);
    }
    while (Bconstat(2))                     /* keys the tests typed and nobody read */
        Bconin(2);
    report();
    test_log.magic = 0x54455354;
}

/* Called by test/start.s when the log is saved.  The desktop does not ask for a key after a
   program that used the AES, so this one does. */
void test_end(void)
{
    Cconws("\r\nPress a key.");
    Cnecin();
}
