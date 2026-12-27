/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS demo - draw a pile of windows out of rectangles and time it.
 *
 * make B=build/demo DEMO=blit_fill, or DEMO=cpu_fill for the CPU version.
 */
#include "../src/boot.h"

extern void DEMO(const struct fill *f);

static u32 seed;

static u16 below(u16 n)
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return (u32)(u16)seed * n >> 16;
}

static void bar(u16 x, u16 y, u16 w, u16 h, u16 colour, const u16 *pattern)
{
    struct fill f = { x, y, x + w - 1, y + h - 1, colour, 1, pattern };
    DEMO(&f);
}

/* Shadow, frame, body, title bar, two scroll bars, two gadgets. */
static void window(u16 x, u16 y, u16 w, u16 h, const u16 *grey)
{
    bar(x + 3, y + 3, w, h, C_DIM, 0);
    bar(x, y, w, h, C_TEXT, 0);
    bar(x + 1, y + 11, w - 2, h - 12, C_BG, 0);
    bar(x + 1, y + 1, w - 2, 9, C_PCB, 0);
    bar(x + w - 11, y + 11, 10, h - 21, C_PCB, grey);
    bar(x + 1, y + h - 10, w - 12, 9, C_PCB, grey);
    bar(x + 2, y + 2, 7, 7, C_BG, 0);
    bar(x + w - 9, y + 2, 7, 7, C_BG, 0);
}

/* Replaces the test run.  Called in supervisor mode. */
void run_tests(void)
{
    static const u16 grey[16] = {
        0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA,
        0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA };
    u32 start = REG32(0x4BA), time;
    u16 c;

    seed = 0x1D2C3B4A;
    bar(0, 0, 320, 200, C_PCB, grey);
    for (u16 i = 0; i < 400; i++) {
        u16 w = 60 + below(120), h = 40 + below(80);
        window(below(320 - 3 - w), below(184 - 3 - h), w, h, grey);
    }
    time = (REG32(0x4BA) - start) / 2;          /* hundredths of a second */
    bar(0, 184, 320, 16, C_BG, 0);
    c = dec(COL(1), 188, C_TEXT, 400);
    c = text(c, 188, C_TEXT, " windows in ");
    c = dec(c, 188, C_TEXT, (u16)time / 100);
    c = text(c, 188, C_TEXT, ".");
    time = (u16)time % 100;
    c = dec(c, 188, C_TEXT, (u16)time / 10);
    c = dec(c, 188, C_TEXT, (u16)time % 10);
    text(c, 188, C_TEXT, " s");
    for (;;)
        ;
}
