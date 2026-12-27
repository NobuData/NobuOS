/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS demo - drag a window across a desktop, a few pixels at a time.
 *
 * make B=build/drag DRAG=blit_copy, or DRAG=cpu_copy for the CPU version.
 * Every step copies the window on screen, over itself, then repairs the two
 * strips it uncovered from a saved copy of the desktop.
 */
#include "../src/boot.h"

extern void DRAG(const struct copy *c);

#define DESKTOP 0x20000UL
enum { W = 170, H = 96, STEPS = 400 };

static void bar(u16 x, u16 y, u16 w, u16 h, u16 colour, const u16 *pattern)
{
    struct fill f = { x, y, x + w - 1, y + h - 1, colour, 1, pattern };
    blit_fill(&f);
}

static void move(u32 from, short sx, short sy, short dx, short dy, short w, short h)
{
    struct copy c = { sx, sy, dx, dy, w, h, (const void *)from, (void *)REG32(0x44E),
                      160, 160, 4, 4, { 3, 3, 3, 3 } };
    if (w > 0 && h > 0)
        DRAG(&c);
}

/* Replaces the test run.  Called in supervisor mode. */
void run_tests(void)
{
    static const u16 grey[16] = {
        0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA,
        0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA };
    static const char *const lines[] = {
        "Every step moves", "all four planes of", "this window to a new", "bit position."
    };
    short x = 8, y = 8, vx = 3, vy = 1;
    u32 start, time;
    u16 c;

    /* desktop */
    bar(0, 0, 320, 200, C_PCB, grey);
    for (u16 i = 0; i < 6; i++) {
        bar(12 + 50 * i, 24 + 24 * (i & 1), 32, 24, C_TEXT, 0);
        bar(13 + 50 * i, 25 + 24 * (i & 1), 30, 22, i & 1 ? C_PASS : C_WRITE, 0);
        bar(12 + 50 * i, 110 + 20 * (i & 1), 32, 24, C_TEXT, 0);
        bar(13 + 50 * i, 111 + 20 * (i & 1), 30, 22, i & 1 ? C_MARCH : C_PIN, 0);
    }
    bar(0, 184, 320, 16, C_BG, 0);
    for (u32 i = 0; i < 32000; i += 4)
        REG32(DESKTOP + i) = REG32(REG32(0x44E) + i);

    /* window */
    bar(x, y, W, H, C_TEXT, 0);
    bar(x + 1, y + 1, W - 2, 9, C_PCB, 0);
    bar(x + 1, y + 11, W - 2, H - 12, C_BG, 0);
    text(COL(2), y + 2, C_TEXT, "NobuOS");
    for (u16 i = 0; i < 4; i++)
        text(COL(1) + 1 + 1, y + 20 + 14 * i, C_TEXT, lines[i]);

    start = REG32(0x4BA);
    for (u16 i = 0; i < STEPS; i++) {
        short nx = x + vx, ny = y + vy;

        if (nx < 0 || nx + W > 320) {
            vx = -vx;
            nx = x + vx;
        }
        if (ny < 0 || ny + H > 184) {
            vy = -vy;
            ny = y + vy;
        }
        move(REG32(0x44E), x, y, nx, ny, W, H);
        /* uncovered: a strip above or below, and one at the side */
        if (ny > y)
            move(DESKTOP, x, y, x, y, W, ny - y);
        else
            move(DESKTOP, x, ny + H, x, ny + H, W, y - ny);
        if (nx > x)
            move(DESKTOP, x, y, x, y, nx - x, H);
        else
            move(DESKTOP, nx + W, y, nx + W, y, x - nx, H);
        x = nx;
        y = ny;
    }
    time = (REG32(0x4BA) - start) / 2;          /* hundredths of a second */
    c = dec(COL(1), 188, C_TEXT, STEPS);
    c = text(c, 188, C_TEXT, " moves in ");
    c = dec(c, 188, C_TEXT, (u16)time / 100);
    c = text(c, 188, C_TEXT, ".");
    time = (u16)time % 100;
    c = dec(c, 188, C_TEXT, (u16)time / 10);
    c = dec(c, 188, C_TEXT, (u16)time % 10);
    text(c, 188, C_TEXT, " s");
    for (;;)
        ;
}
