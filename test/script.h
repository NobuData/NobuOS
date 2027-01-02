/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/* NobuOS tests - a script that runs in the vertical blank, moves the mouse and types while
   the AES waits.  Between hook and unhook only. */
#ifndef SCRIPT_H
#define SCRIPT_H

/* What happens, and how many blanks after the one before; entries may leave things out */
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
struct act { u16 after; char what; u16 value; short x, y; };
static const struct act *volatile script;
static u16 passed;
static u32 *volatile snapshot;
#ifndef PROGRAM
extern volatile short mouse_x[2];
#define POINTER_X() mouse_x[0]
#define POINTER_Y() mouse_x[1]
#else
/* A program of the test suite has NobuOS's call for it: XBIOS 200, see docs/CALLS.md */
#define keyboard_byte(b) Ikbdin((b) & 255)
#define POINTER_X() ((short)(Ikbdin(-1) >> 16))
#define POINTER_Y() ((short)Ikbdin(-1))
#endif

/* As if the keyboard controller had sent it */
static __attribute__((unused)) void perform(void)
{
    const struct act *a = script;

    if (!a || passed++ < a->after)
        return;
    passed = 0;
    if (a->what == 'b') {                   /* 1 = right button, 2 = left */
        keyboard_byte(0xF8 | a->value);
        keyboard_byte(a->x & 255);
        keyboard_byte(a->y & 255);
    } else if (a->what == 'k') {
        keyboard_byte(a->value);
        keyboard_byte(a->value | 0x80);
    } else if (a->what == 's') {
        keyboard_byte(a->value);
    } else if (a->what == 'm') {              /* to x, y, with these buttons */
        for (;;) {
            short x = a->x - POINTER_X(), y = a->y - POINTER_Y();

            x = x > 100 ? 100 : x < -100 ? -100 : x;
            y = y > 100 ? 100 : y < -100 ? -100 : y;
            if (!x && !y)
                break;
            keyboard_byte(0xF8 | a->value);
            keyboard_byte(x & 255);
            keyboard_byte(y & 255);
        }
    } else if (a->what == 'c') {            /* press, and be gone at once */
        for (short i = 0; i < 2; i++) {
            keyboard_byte(0xFA);
            keyboard_byte(i ? a->x : 0);
            keyboard_byte(i ? a->y : 0);
        }
    } else if (a->what == 'j') {            /* go there from where it is, and press at once */
        keyboard_byte(0xF8);
        keyboard_byte(a->x & 255);
        keyboard_byte(a->y & 255);
        keyboard_byte(0xFA);
        keyboard_byte(0);
        keyboard_byte(0);
    } else if (a->what == 'p') {            /* take a picture of the screen, `value` longs further */
        const u32 *from = (const u32 *)REG32(0x44E);

        for (u16 i = 0; i < 8000; i++)
            snapshot[i + a->value] = from[i];
    }
    script = a[1].what ? a + 1 : 0;
}

static __attribute__((unused)) long hook(void)
{
    ((void (**)(void))REG32(0x456))[7] = perform;
    return 0;
}
static __attribute__((unused)) long unhook(void)
{
    ((void (**)(void))REG32(0x456))[7] = 0;
    return 0;
}
static __attribute__((unused)) long clock_200(void) { return REG32(0x4BA); }

static __attribute__((unused)) void play(const struct act *a)
{
    passed = 0;
    script = a;
}
static __attribute__((unused)) void finish_script(void)
{
    while (script)
        Vsync();
}

static short to_x, to_y;
static __attribute__((unused)) long move_there(void)
{
    short x = to_x, y = to_y;

    for (u16 i = 0; i < 6; i++) {
        keyboard_byte(0xF8);
        keyboard_byte(0x81);
        keyboard_byte(0x81);
    }
    while (x || y) {
        short dx = x > 100 ? 100 : x, dy = y > 100 ? 100 : y;

        keyboard_byte(0xF8);
        keyboard_byte(dx);
        keyboard_byte(dy);
        x -= dx;
        y -= dy;
    }
    return 0;
}
/* Put the mouse at x, y, by the way of the corner. */
static __attribute__((unused)) void mouse_to(short x, short y)
{
    to_x = x;
    to_y = y;
    Supexec(move_there);
}

#endif
