/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - accessories from the disk, from user mode: loading them, what they are told,
 * and what is left when they or the program end.  They are test/guest.c.
 */
#include "../src/boot.h"
#include "trap.h"
#include "../programs/aes.h"
#include "child.h"

enum { MANY = 20 };
static const char guest[] = "A:\\FOLDER\\DEEP\\DEEPER\\GUEST.ACC";
static const char *file;
static short me, a, b, asked;

static long load_it(void) { return accessory(file); }
static short load(const char *path)
{
    file = path;
    return Supexec(load_it);
}

static long names_of(void)
{
    const char *one = aes_named(asked, -1);

    return one ? one[2] == 'G' : 0;
}
static short is_named(short id)
{
    asked = id;
    return Supexec(names_of);
}

/* Tell one what to do.  -> 1 if it answers; what it says is in a and b */
static short tell(short id, short what)
{
    short m[8] = { 100, me, 0, what, 0, 0, 0, 0 };

    aes_in[0] = id;
    aes_in[1] = 16;
    aes_from[0] = m;
    if (aes(12) != 1)
        return 0;
    for (;;) {
        aes_in[0] = MU_MESAG | MU_TIMER;
        aes_in[14] = 300;
        aes_in[15] = 0;
        aes_from[0] = m;
        if (!(aes(25) & MU_MESAG))
            return 0;
        if (m[0] == 200 && m[1] == id)
            break;
    }
    a = m[3];
    b = m[4];
    return 1;
}

static short top_window(void)
{
    aes_in[0] = 0;
    aes_in[1] = 10;
    aes(104);
    return aes_out[1];
}

static short start(void)
{
    me = aes(10);
    aes(77);
    graf_mouse(0);
    return me;
}

static int loads(void)
{
    long most = Malloc(-1L);
    short one, two;
    int ok = start() >= 0;

    one = load(guest);
    two = load(guest);
    ok &= one >= 0 && two >= 0 && one != two && one != me && two != me;
    ok &= tell(one, 0) && a == 1 && b == one && tell(two, 0) && a == 1 && b == two;
    ok &= is_named(one) && is_named(two);
    aes_from[0] = (void *)"GUEST   ";
    ok &= aes(13) == (one < two ? one : two);
    ok &= tell(one, 4) == 0 && !is_named(one) && tell(two, 0) && a == 1;    /* the other one goes on */
    ok &= tell(two, 4) == 0 && !is_named(two);
    return ok && Malloc(-1L) == most;
}

static int lives_on(void)
{
    static const short mine[8] = { 77, 78, 79, 80, 81, 82, 83, 84 };
    long most = Malloc(-1L), less;
    short one, back[8];
    int ok = 1;

    one = load(guest);
    ok &= tell(one, 1) && a > 0 && top_window() == a && tell(one, 2) && a == 1 && b > 5;
    ok &= tell(one, 3) && a == 0 && b == 0;
    /* a program in a program: nothing changes for it */
    aes_in[0] = me;
    aes_in[1] = 16;
    aes_from[0] = (void *)mine;             /* its messages are its own */
    ok &= aes(12) == 1;
    ok &= run_child('b', 0, "A:\\CHILD.PRG") == 12;
    start();
    aes_from[0] = back;
    ok &= aes(23) == 1 && back[0] == 77 && back[7] == 84;
    ok &= tell(one, 3) && b == 0 && top_window() > 0;
    /* the program ends, another begins */
    less = Malloc(-1L);
    aes(19);
    ok &= Malloc(-1L) == less;
    start();
    ok &= tell(one, 3) && a == 0 && b == 2 && top_window() == 0;            /* once for each name */
    ok &= tell(one, 0) && a == 1 && is_named(one);
    ok &= tell(one, 1) && top_window() == a;
    ok &= tell(one, 5) && a == 1 && top_window() == 0 && !is_named(one);    /* appl_exit */
    ok &= tell(one, 6) && a == -1;                                          /* what CHILD.PRG says to nonsense */
    ok &= tell(one, 1) && top_window() == a;
    ok &= tell(one, 4) == 0 && top_window() == 0;
    return ok && Malloc(-1L) == most;
}

static int many(void)
{
    long most = Malloc(-1L);
    short id[MANY];
    int ok = 1;

    for (short i = 0; i < MANY; i++)
        ok &= (id[i] = load(guest)) >= 0;
    for (short i = 0; i < MANY; i++)
        ok &= tell(id[i], 0) && a == 1 && b == id[i];
    ok &= is_named(id[7]);                  /* 16 names: eight of them have both */
    for (short i = MANY - 1; i >= 0; i--)
        ok &= tell(id[i], 4) == 0;
    return ok && Malloc(-1L) == most;
}

static int fails(void)
{
    long most = Malloc(-1L), all;
    short one;
    int ok = 1;

    ok &= load("A:\\NOTHERE.ACC") == -33 && load("A:\\FOLDER\\DEEP\\DEEPER\\BROKEN.ACC") == -66;
    ok &= Malloc(-1L) == most;
    for (long left = 1000; left < 8000; left += 2000) {
        all = Malloc(most - left);
        ok &= load(guest) == -39 && Malloc(-1L) >= left - 64;
        Mfree(all);
    }
    all = Malloc(most - 11000);             /* enough for one, but not for two */
    one = load(guest);
    ok &= one >= 0 && load(guest) == -39 && tell(one, 0) && a == 1 && tell(one, 4) == 0;
    Mfree(all);
    ok &= Malloc(-1L) == most;
    return ok;
}

/* An accessory plays a press, a way of the mouse and a release, and this program drags a
   box with them.  While a box is dragged no program has a turn, the accessory neither. */
static int plays(void)
{
    static const struct { u16 what; u32 value; } things[] = {
        { 2, 50UL << 16 | 60 }, { 0, 100 }, { 1, 0x10001 }, { 0, 150 }, { 2, 85UL << 16 | 110 }, { 0, 100 }, { 1, 0x10000 } };
    short one = load(guest), m[8] = { 100, me, 0, 7, 0, 0, 7, 100 };
    int ok = one >= 0;

    *(const void **)&m[4] = things;
    aes_in[0] = one;
    aes_in[1] = 16;
    aes_from[0] = m;
    ok &= aes(12) == 1;
    aes_set(0, 1, 1, 1, 0, 0);
    ok &= aes(21) == 1 && aes_out[1] == 60 && aes_out[2] == 50;         /* evnt_button: it is down */
    aes_set(0, 20, 10, 55, 45, 0);
    aes_set(5, 0, 320, 200, 0, 0);
    ok &= aes(71) == 1 && aes_out[1] == 55 + 50 && aes_out[2] == 45 + 35;   /* graf_dragbox */
    for (u16 i = 0; i < 5 && m[0] != 200; i++) {
        aes_in[0] = MU_MESAG | MU_TIMER;
        aes_in[14] = 300;
        aes_in[15] = 0;
        aes_from[0] = m;
        aes(25);
    }
    ok &= m[0] == 200 && m[1] == one && m[3] == 1;
    return ok && tell(one, 4) == 0;
}

/* void test_beside(void): called in user mode. */
void test_beside(void)
{
    static const char *const names[] = { "accessory", "accessory lives on", "20 accessories", "accessory fails",
                                         "appl_tplay while a box is dragged" };
    int ok[5];

    ok[0] = loads();
    ok[1] = lives_on();
    ok[2] = many();
    ok[3] = fails();
    ok[4] = plays();
    aes(19);
    for (u16 i = 0; i < 5; i++)
        check(names[i], ok[i]);
}
