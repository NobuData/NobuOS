/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - AES: programs, messages and events, from user mode.  A script that runs
 * in the vertical blank moves the mouse and types while a call waits.
 */
#include "../src/boot.h"
#include "trap.h"
#include "../programs/page.h"
#include "../programs/aes.h"
#include "script.h"
#ifdef PROGRAM
extern void check(const char *name, int ok);
#endif

/* A hundred clicks */
static long too_many(void)
{
    for (u16 i = 0; i < 200; i++) {
        keyboard_byte(0xF8 | (i & 1 ? 0 : 2));
        keyboard_byte(0);
        keyboard_byte(0);
    }
    return 0;
}

static short button_event(short clicks, short mask, short state)
{
    aes_set(0, clicks, mask, state, 0, 0);
    return aes(21);
}

static short multi(short what, short clicks, short ms)
{
    aes_in[0] = what;
    aes_in[1] = clicks;
    aes_in[2] = aes_in[3] = 1;
    aes_in[14] = ms;
    aes_in[15] = 0;
    return aes(25);
}

static int programs(void)
{
    short id = aes(10), high = Getrez() == 2;
    int ok = id >= 0 && aes_global[0] == 0x0320 && aes_global[2] == id && aes(10) == id;

    ok &= aes(77) > 0 && aes_out[1] == 8 && aes_out[2] == (high ? 16 : 8) && aes_out[4] == (high ? 19 : 11);
    return ok;
}

static int keys(void)
{
    static const struct act a[] = { { 3, 'k', 0x1E }, { 0, 's', 0x2A }, { 0, 'k', 0x1E }, { 0, 's', 0xAA }, { 5, 'k', 0x3B }, { 0, 0 } };
    int ok;

    play(a);
    ok = aes(20) == 0x1E61 && aes(20) == 0x1E41 && aes(20) == 0x3B00;
    finish_script();
    aes_from[0] = 0;
    return ok && multi(MU_KEYBD | MU_TIMER, 1, 30) == MU_TIMER;
}

static int clicks(void)
{
    static const struct act one[] = { { 3, 'b', 2 }, { 1, 'b', 0 }, { 0, 0 } };
    static const struct act two[] = { { 3, 'b', 2 }, { 1, 'b', 0 }, { 2, 'b', 2 }, { 1, 'b', 0 }, { 0, 0 } };
    static const struct act slow[] = { { 3, 'b', 2 }, { 1, 'b', 0 }, { 40, 'b', 2 }, { 1, 'b', 0 }, { 0, 0 } };
    static const struct act held[] = { { 3, 'b', 2 }, { 0, 0 } }, let_go[] = { { 6, 'b', 0 }, { 0, 0 } };
    static const struct act gone[] = { { 3, 'b', 2 }, { 1, 'b', 0 }, { 1, 'b', 0, 30, 10 }, { 0, 0 } };
    static const struct act right[] = { { 3, 'b', 2 }, { 1, 'b', 0 }, { 1, 'b', 1 }, { 1, 'b', 0 }, { 0, 0 } };
    int ok;

    mouse_to(50, 40);
    play(one);
    ok = button_event(1, 1, 1) == 1 && aes_out[1] == 50 && aes_out[2] == 40 && aes_out[3] == 1;
    ok &= button_event(1, 1, 0) == 1 && aes_out[3] == 0;
    finish_script();
    play(two);
    ok &= button_event(2, 1, 1) == 2;
    finish_script();
    play(two);
    ok &= multi(MU_BUTTON | MU_TIMER, 2, 2000) == MU_BUTTON && aes_out[6] == 2 && aes_out[1] == 50;
    finish_script();
    play(one);
    ok &= button_event(2, 1, 1) == 1 && aes_out[3] == 0;    /* over, and not held */
    finish_script();
    play(slow);
    ok &= button_event(2, 1, 1) == 1 && button_event(2, 1, 1) == 1;
    finish_script();
    /* clicks nobody was waiting for are not lost, and come in order */
    play(two);
    finish_script();
    ok &= button_event(1, 1, 1) == 1 && button_event(1, 1, 1) == 1 && multi(MU_BUTTON | MU_TIMER, 1, 20) == MU_TIMER;
    play(slow);
    finish_script();
    ok &= button_event(2, 1, 1) == 1 && button_event(2, 1, 1) == 1;
    /* where it was clicked, not where the mouse went since */
    play(gone);
    finish_script();
    ok &= button_event(1, 1, 1) == 1 && aes_out[1] == 50 && aes_out[2] == 40 && aes(79) == 1 && aes_out[1] == 80;
    mouse_to(50, 40);
    /* held down it stays true, and once let go it is not */
    play(held);
    ok &= button_event(1, 1, 1) == 1 && button_event(1, 1, 1) == 1 && button_event(2, 1, 1) == 1 && aes_out[3] == 1;
    finish_script();
    play(let_go);
    ok &= button_event(1, 1, 0) == 1 && multi(MU_BUTTON | MU_TIMER, 1, 20) == MU_TIMER;
    finish_script();
    /* only the button that was asked for; and "anything but this" */
    play(right);
    ok &= button_event(1, 2, 2) == 1 && aes_out[3] == 2;
    finish_script();
    play(right);
    ok &= button_event(0x101, 3, 0) == 1 && aes_out[3] == 1;
    finish_script();
    ok &= multi(MU_BUTTON | MU_TIMER, 1, 300) == MU_TIMER;
    /* far more than there is room for: the state at the end is right */
    Supexec(too_many);
    for (u16 i = 0; i < 40; i++)
        multi(MU_BUTTON | MU_TIMER, 1, 1);
    ok &= multi(MU_BUTTON | MU_TIMER, 1, 20) == MU_TIMER;
    play(held);
    ok &= button_event(1, 1, 1) == 1 && aes(79) == 1 && aes_out[3] == 1;
    finish_script();
    play(let_go);
    ok &= button_event(1, 1, 0) == 1;
    finish_script();
    return ok;
}

static int mouse(void)
{
    static const struct act in[] = { { 3, 'b', 0, 30, 0 }, { 0, 'b', 0, 30, 0 }, { 0, 0 } };
    static const struct act out[] = { { 3, 'b', 0, 0, 5 }, { 1, 'b', 0, 0, 5 }, { 1, 'b', 0, 0, 1 }, { 0, 0 } };
    static const struct act shift[] = { { 1, 's', 0x2A }, { 0, 0 } }, back[] = { { 1, 's', 0xAA }, { 0, 0 } };
    int ok;

    mouse_to(20, 30);
    play(in);
    aes_set(0, 0, 60, 20, 40, 21);          /* enter */
    ok = aes(22) == 1 && aes_out[1] == 80 && aes_out[2] == 30;
    play(out);
    aes_set(0, 1, 60, 20, 40, 21);          /* leave: 40 is the last line */
    ok &= aes(22) == 1 && aes_out[1] == 80 && aes_out[2] == 41;
    /* two at once: the second is true already */
    aes_set(4, 0, 0, 0, 5, 5);
    aes_set(9, 1, 0, 0, 5, 5);
    ok &= multi(MU_M1 | MU_M2 | MU_TIMER, 1, 1000) == MU_M2;
    play(shift);
    finish_script();
    ok &= aes(79) == 1 && aes_out[1] == 80 && aes_out[2] == 41 && aes_out[3] == 0 && aes_out[4] == 2;
    play(back);
    finish_script();
    return ok && aes(79) == 1 && aes_out[4] == 0;
}

static int timers(void)
{
    static const u16 wait[] = { 0, 5, 100, 503, 1001 };
    int ok = 1;

    for (u16 i = 0; i < 5; i++) {
        long from = Supexec(clock_200), took, want = (u16)(wait[i] + 4) / (u16)5;

        aes_in[0] = wait[i];
        aes_in[1] = 0;
        ok &= aes(24) == 1;
        took = Supexec(clock_200) - from;
        ok &= took >= want && took <= want + 5;
    }
    /* the high word: one more than 65.5 seconds would take too long, so only that it waits */
    aes_in[15] = 1;
    aes_in[0] = MU_TIMER | MU_KEYBD;
    aes_in[14] = 0;
    {
        static const struct act a[] = { { 20, 'k', 0x1E }, { 0, 0 } };

        play(a);
        ok &= aes(25) == MU_KEYBD && aes_out[5] == 0x1E61;
        finish_script();
    }
    aes_in[0] = 2;
    aes_in[1] = 1;
    ok &= aes(26) == 2;
    aes_in[1] = 0;
    aes_in[0] = 4;
    ok &= aes(26) == 2;
    aes_in[0] = 3;
    aes_in[1] = 1;
    return ok && aes(26) == 3;
}

static short send(short to, short length, const void *what)
{
    aes_in[0] = to;
    aes_in[1] = length;
    aes_from[0] = (void *)what;
    return aes(12);
}

static short receive(short from, short length, void *where)
{
    aes_in[0] = from;
    aes_in[1] = length;
    aes_from[0] = where;
    return aes(11);
}

static int messages(void)
{
    short me = aes(10), m[8] = { 0 }, n[8];
    int ok;

    for (short i = 0; i < 40; i++) {        /* round and round the pipe */
        m[0] = i;
        m[7] = -i;
        ok = send(me, 16, m) == 1 && send(me, 3, "abc") == 1;
        aes_from[0] = n;
        ok &= aes(23) == 1 && n[0] == i && n[7] == -i && receive(me, 3, n) == 1 && ((char *)n)[2] == 'c';
        if (!ok)
            return 0;
    }
    ok &= send(7, 16, m) == 0 && send(-1, 16, m) == 0;
    /* full: a program cannot wait for itself */
    for (short i = 0; i < 16; i++)
        ok &= send(me, 16, m) == 1;
    ok &= send(me, 1, m) == 0;
    for (short i = 0; i < 16; i++) {
        aes_from[0] = n;
        ok &= multi(MU_MESAG | MU_TIMER, 1, 1000) == MU_MESAG;
    }
    aes_from[0] = n;
    return ok && multi(MU_MESAG | MU_TIMER, 1, 10) == MU_TIMER;
}

#ifndef PROGRAM     /* a program cannot start another inside itself */
/* A second program that runs beside this one: it sends back every message with a one
   added to each word, and counts how often it was its turn. */
static short echo_control[5], echo_global[15], echo_in[16], echo_out[8], echo_message[8];
static void *echo_from[4];
static volatile long echo_turns, echo_page, echo_keys;

static void echo_call(short call)
{
    static void *const block[6] = { echo_control, echo_global, echo_in, echo_out, echo_from, echo_from };
    register long d0 __asm__("d0") = 200;
    register const void *d1 __asm__("d1") = block;

    echo_control[0] = call;
    __asm__ volatile("trap #2" : "+d"(d0) : "d"(d1) : "a0", "a1", "d2", "a2", "cc", "memory");
}

static void echo(void)
{
    register long page __asm__("a0");

    __asm__ volatile("" : "=a"(page));
    echo_page = page;
    echo_call(10);
    for (;;) {
        short from;

        echo_from[0] = echo_message;
        echo_in[0] = MU_MESAG | MU_TIMER | MU_KEYBD;
        echo_in[14] = 20;
        echo_in[15] = 0;
        echo_call(25);
        echo_turns++;
        if (echo_out[0] & MU_KEYBD)
            echo_keys++;
        if (!(echo_out[0] & MU_MESAG))
            continue;
        from = echo_message[1];
        for (short i = 0; i < 8; i++)
            echo_message[i]++;
        echo_in[0] = from;
        echo_in[1] = 16;
        echo_from[0] = echo_message;
        echo_call(12);
    }
}

static struct page second;
static u32 *second_stack, *second_user;     /* AES_ROOM and 1 KB */
static short second_id;

static long start_second(void)
{
    u8 *p = (u8 *)&second;

    for (u16 i = 0; i < sizeof second; i++)
        p[i] = 0;
    second.low = (char *)&second;
    second.high = (char *)(second_user + 256);
    second.text = (char *)echo;
    for (u16 i = 0; i < 4; i++)
        second.more[0x30 + i] = "ECHO"[i];
    second_id = aes_start(&second, (u8 *)second_stack);
    return 0;
}
static long end_second(void)
{
    aes_end(&second);
    return 0;
}

static int two_programs(void)
{
    short me = aes(10), m[8], n[8];
    long turns;
    int ok;

    second_stack = (u32 *)Malloc(AES_ROOM + 1024L);
    second_user = second_stack + AES_ROOM / 4;
    Supexec(start_second);
    aes_from[0] = (void *)"ECHO";
    ok = second_id >= 0 && second_id != me && aes(13) == second_id;
    aes_from[0] = (void *)"ECHO    ";
    ok &= aes(13) == second_id;
    aes_from[0] = (void *)"ECH";
    ok &= aes(13) == -1;
    aes_from[0] = (void *)"ECHOES";
    ok &= aes(13) == -1;
    for (short i = 0; i < 50; i++) {
        for (short k = 0; k < 8; k++)
            m[k] = i * 8 + k;
        m[1] = me;
        ok &= send(second_id, 16, m) == 1;
        aes_from[0] = n;
        ok &= aes(23) == 1;
        for (short k = 0; k < 8; k++)
            ok &= n[k] == m[k] + 1;
        if (!ok)
            break;
    }
    ok &= echo_page == (long)&second && echo_global[2] == second_id;
    /* more than fits: the sender waits until the other has read some */
    m[1] = me;
    for (short i = 0; i < 40; i++) {
        ok &= send(second_id, 16, m) == 1;
        if (i > 14) {
            aes_from[0] = n;
            ok &= aes(23) == 1;
        }
    }
    for (short i = 0; i < 15; i++) {
        aes_from[0] = n;
        ok &= aes(23) == 1 && n[7] == m[7] + 1;
    }
    /* it goes on while this one waits, and keys do not go to it */
    turns = echo_turns;
    aes_in[0] = 500;
    aes_in[1] = 0;
    aes(24);
    ok &= echo_turns - turns >= 15 && echo_turns - turns <= 30;
    {
        static const struct act a[] = { { 10, 'k', 0x1E }, { 0, 0 } };

        for (u16 i = 0; i < 5; i++) {
            play(a);
            ok &= aes(20) == 0x1E61 && echo_keys == 0;
            finish_script();
        }
    }
    Supexec(end_second);
    Mfree(second_stack);
    turns = echo_turns;
    aes_in[0] = 100;
    aes(24);
    aes_from[0] = (void *)"ECHO";
    return ok && echo_turns == turns && aes(13) == -1 && send(second_id, 16, m) == 0;
}

#endif

/* The pixels under and around the pointer, as a sum */
static u32 picture(void)
{
    const u32 *p = (const u32 *)Logbase();
    u32 sum = 0;

    Vsync();
    for (u16 i = 0; i < 8000; i++)
        sum = (sum << 1 | sum >> 31) + p[i];
    return sum;
}

static int shapes(void)
{
    u32 bare, seen[8];
    int ok;

    mouse_to(100, 100);
    ok = graf_mouse(256) == 1;
    bare = picture();
    ok &= graf_mouse(257) == 1;
    for (short i = 0; i < 8; i++) {
        ok &= graf_mouse(i) == 1;
        seen[i] = picture();
        ok &= seen[i] != bare;
        for (short k = 0; k < i; k++)
            ok &= seen[k] != seen[i];
    }
    ok &= graf_mouse(99) == 0 && picture() == seen[7];
    graf_mouse(0);
    ok &= picture() == seen[0];
    /* hidden twice, shown twice */
    graf_mouse(256);
    graf_mouse(256);
    graf_mouse(257);
    ok &= picture() == bare;
    graf_mouse(257);
    return ok && picture() == seen[0];
}

/* appl_trecord writes down a key, a click and a way of the mouse with the times between;
   appl_tplay does them again, as fast as they were or faster */
static int recording(void)
{
    static const struct act acts[] = { { 3, 'k', 0x1E }, { 4, 'b', 2 }, { 2, 'b', 0 }, { 3, 'm', 0, 90, 60 }, { 0, 0 } };
    static const struct act enough[] = { { 3, 'k', 0x1E }, { 3, 's', 0x2A }, { 1, 's', 0x36 }, { 2, 's', 0xAA }, { 0, 's', 0xB6 },
                                         { 0, 0 } };
    static const struct act jump[] = { { 3, 'j', 0, 20, 10 }, { 2, 'b', 0 }, { 0, 0 } };
    struct { u16 what; u32 value; } r[10], little[8];
    u32 sum = 0, before, took;
    int ok;

    mouse_to(50, 40);
    for (u16 i = 0; i < 10; i++)
        r[i].what = 99;
    play(acts);
    aes_in[0] = 8;
    aes_from[0] = r;
    ok = aes(15) == 8 && r[8].what == 99;
    finish_script();
    for (u16 i = 0; i < 8; i += 2) {
        ok &= r[i].what == 0 && r[i].value >= 10 && r[i].value < 400 && (u16)r[i].value % 5 == 0;
        sum += r[i].value;
    }
    ok &= r[1].what == 3 && (u16)r[1].value == 0x1E61 && r[1].value >> 16 == 0;
    ok &= r[4].value < r[2].value;          /* each time is from the thing before, and the release came sooner */
    ok &= r[3].what == 1 && r[3].value == 0x10001 && r[5].what == 1 && r[5].value == 0x10000;
    ok &= r[7].what == 2 && r[7].value == (60UL << 16 | 90);
    /* the program that was in front got all of it as well */
    ok &= aes(20) == 0x1E61 && button_event(1, 1, 1) == 1 && button_event(1, 1, 0) == 1;
    ok &= multi(MU_KEYBD | MU_BUTTON | MU_TIMER, 1, 20) == MU_TIMER;

    /* a press where the mouse has only just gone: the place is written down before it.
       Room for four: the last one is the time before the release, and no more */
    mouse_to(50, 40);
    little[4].what = 99;
    play(jump);
    aes_in[0] = 4;
    aes_from[0] = little;
    ok &= aes(15) == 4 && little[0].what == 0 && little[1].what == 2 && little[1].value == (50UL << 16 | 70);
    ok &= little[2].what == 1 && little[2].value == 0x10001 && little[3].what == 0 && little[4].what == 99;
    finish_script();
    ok &= button_event(1, 1, 1) == 1 && aes_out[1] == 70 && button_event(1, 1, 0) == 1;
    aes_in[0] = 0;                          /* and for none */
    ok &= aes(15) == 0;
    /* both Shift keys end it: a key and the time before it, and the Shift keys are no keys */
    play(enough);
    aes_in[0] = 8;
    aes_from[0] = little;
    ok &= aes(15) == 2 && little[0].what == 0 && little[1].what == 3 && (u16)little[1].value == 0x1E61;
    finish_script();
    ok &= aes(20) == 0x1E61 && multi(MU_KEYBD | MU_TIMER, 1, 20) == MU_TIMER;

    /* again, as slowly as it was: the mouse is where it went, and the key and the click wait */
    mouse_to(10, 10);
    before = Supexec(clock_200);
    aes_in[0] = 8;
    aes_in[1] = 100;
    aes_from[0] = r;
    ok &= aes(14) == 1;
    took = (Supexec(clock_200) - before) * 5;
    ok &= took >= sum && took < sum + 100;
    ok &= aes(79) == 1 && aes_out[1] == 90 && aes_out[2] == 60 && aes_out[3] == 0;
    ok &= aes(20) == 0x1E61 && button_event(1, 1, 1) == 1 && aes_out[1] == 10 && aes_out[2] == 10;
    ok &= button_event(1, 1, 0) == 1 && multi(MU_KEYBD | MU_BUTTON | MU_TIMER, 1, 20) == MU_TIMER;

    /* four times as fast; a speed of 0 is the speed it had; what is not known is left out */
    r[8].what = 7;
    r[9].what = 2;
    r[9].value = 5UL << 16 | 7;
    before = Supexec(clock_200);
    aes_in[0] = 10;
    aes_in[1] = 400;
    aes_from[0] = r;
    ok &= aes(14) == 1;
    took = (Supexec(clock_200) - before) * 5;
    ok &= took * 4 + 100 >= sum && took * 4 < sum + 200;     /* each wait may lose a tick */
    ok &= aes(79) == 1 && aes_out[1] == 7 && aes_out[2] == 5;
    ok &= aes(20) == 0x1E61 && button_event(1, 1, 1) == 1 && button_event(1, 1, 0) == 1;
    before = Supexec(clock_200);
    aes_in[0] = 2;
    aes_in[1] = 0;
    aes_from[0] = r;
    ok &= aes(14) == 1;
    took = (Supexec(clock_200) - before) * 5;
    ok &= took >= r[0].value && took < r[0].value + 60 && aes(20) == 0x1E61;
    aes_from[0] = 0;
    return ok;
}

/* Called in user mode. */
void test_aes(void)
{
    Supexec(hook);
    check("appl_init graf_handle", programs());
    check("evnt_keybd", keys());
    check("evnt_button", clicks());
    check("evnt_mouse graf_mkstate", mouse());
    check("evnt_timer evnt_dclick", timers());
    check("appl_write evnt_mesag", messages());
#ifndef PROGRAM
    check("two programs at once", two_programs());
#endif
    check("graf_mouse", shapes());
    check("appl_trecord appl_tplay", recording());
    check("appl_exit", aes(19) == 1 && aes(24) == 0);
    Supexec(unhook);
}
