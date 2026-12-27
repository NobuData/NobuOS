/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - Blitter drawing, compared pixel by pixel.
 *
 * Every case is drawn twice, by the ROM into one screen-sized buffer and by a
 * slow, obvious routine into another, both starting from the same noise.  The
 * whole buffers are compared, so a stray write outside the rectangle fails too.
 */
#include "../src/boot.h"

#define DRAWN    0x20000UL
#define EXPECTED 0x28000UL

extern void cpu_fill(const struct fill *f);
extern void check(const char *name, int ok);

static u32 noise;

static u16 rnd(void)
{
    noise ^= noise << 13;
    noise ^= noise >> 17;
    noise ^= noise << 5;
    return noise;
}

/* 0 to n-1, without the 32-bit division a 68000 lacks */
static u16 below(u16 n)
{
    return (u32)rnd() * n >> 16;
}

static void fill_noise(void)
{
    u32 *a = (u32 *)DRAWN, *b = (u32 *)EXPECTED;

    for (u16 i = 0; i < 8000; i++) {
        rnd();
        *a++ = *b++ = noise;
    }
}

static int same(void)
{
    const u32 *a = (const u32 *)DRAWN, *b = (const u32 *)EXPECTED;

    for (u16 i = 0; i < 8000; i++)
        if (*a++ != *b++)
            return 0;
    return 1;
}

/* The definition of each writing mode, one pixel in one plane at a time. */
static void slow_fill(const struct fill *f, u16 planes, u16 line)
{
    for (u16 y = f->y1; y <= f->y2; y++) {
        u16 pattern = f->pattern ? f->pattern[y & 15] : 0xFFFF;
        u16 *row = (u16 *)(EXPECTED + (u32)y * line);

        for (u16 x = f->x1; x <= f->x2; x++) {
            u16 bit = 0x8000 >> (x & 15);
            int on = (pattern & bit) != 0;

            for (u16 p = 0; p < planes; p++) {
                u16 *w = &row[(x >> 4) * planes + p];
                int colour = f->colour >> p & 1, old = (*w & bit) != 0, new = old;

                switch (f->mode) {
                case 1: new = on & colour; break;
                case 2: new = on ? colour : old; break;
                case 3: new = old ^ on; break;
                case 4: new = on ? old : colour; break;
                }
                *w = new ? *w | bit : *w & ~bit;
            }
        }
    }
}

static int fill_cases(u8 rez, u16 mode, void (*draw)(const struct fill *), u16 cases)
{
    static const u16 width[] = { 320, 640, 640 }, height[] = { 200, 200, 400 };
    static const u16 bytes[] = { 160, 160, 80 };
    u32 screen = REG32(0x44E);
    u8 shift = REG8(0x44C);
    u16 pattern[16];
    int ok = 1;

    for (u16 n = 0; n < cases && ok; n++) {
        struct fill f;
        u16 planes = 4 >> rez;
        /* mostly small, sometimes most of the screen; always one-pixel cases */
        u16 w = n < 4 ? n : below(n & 7 ? 70 : width[rez]);
        u16 h = n < 4 ? 3 - n : below(n & 7 ? 20 : 90);

        for (u16 i = 0; i < 16; i++)
            pattern[i] = rnd();
        f.x1 = below(width[rez] - w);
        f.y1 = below(height[rez] - h);
        f.x2 = f.x1 + w;
        f.y2 = f.y1 + h;
        f.colour = rnd() & 15;
        f.mode = mode;
        f.pattern = n & 1 ? pattern : 0;
        fill_noise();
        slow_fill(&f, planes, bytes[rez]);
        REG32(0x44E) = DRAWN;
        REG8(0x44C) = rez;
        draw(&f);
        REG32(0x44E) = screen;
        REG8(0x44C) = shift;
        ok = same();
    }
    return ok;
}

/*
 * Fill without pause and make sure the 200 Hz clock loses nothing.  A mono
 * screen is the hard case: one plane, so one 16 ms pass if it were not cut.
 */
static int clock_survives(void)
{
    struct fill f = { 0, 0, 639, 399, 1, 3, 0 };
    volatile u32 *frames = &REG32(0x466), *ticks = &REG32(0x4BA);
    u32 screen = REG32(0x44E), start, idle, busy;
    u8 shift = REG8(0x44C);

    start = *frames;
    while (*frames == start)
        ;
    idle = *ticks;
    while (*frames < start + 61)
        ;
    idle = *ticks - idle;

    REG32(0x44E) = DRAWN;
    REG8(0x44C) = 2;
    start = *frames;
    while (*frames == start)
        ;
    busy = *ticks;
    while (*frames < start + 61)
        blit_fill(&f);
    busy = *ticks - busy;
    REG32(0x44E) = screen;
    REG8(0x44C) = shift;
    return busy + 1 >= idle && busy <= idle + 5;    /* the last fill overruns */
}

/* Called in supervisor mode, before the system call tests. */
void test_blitter(void)
{
    static const char *const names[] = { "fill replace", "fill transp.", "fill XOR", "fill reverse" };

    noise = 0x2468ACE1;
    for (u16 mode = 1; mode <= 4; mode++)
        check(names[mode - 1], fill_cases(0, mode, blit_fill, 24) &&
                               fill_cases(1, mode, blit_fill, 12) &&
                               fill_cases(2, mode, blit_fill, 12));
    check("clock with fill", clock_survives());
#ifdef BENCH
    check("CPU baseline", fill_cases(0, 1, cpu_fill, 24) && fill_cases(0, 2, cpu_fill, 24) &&
                          fill_cases(0, 3, cpu_fill, 24) && fill_cases(0, 4, cpu_fill, 24));
#endif
}
