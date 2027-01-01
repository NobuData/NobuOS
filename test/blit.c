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
#include "draw.h"

extern void cpu_fill(const struct fill *f);
extern void cpu_copy(const struct copy *c);
extern void cpu_text(const struct text *t);
extern void check(const char *name, int ok);

const u16 screen_w[] = { 320, 640, 640 }, screen_h[] = { 200, 200, 400 };
const u16 screen_line[] = { 160, 160, 80 };

static u32 noise;

/* The next 16 random bits */
u16 rnd(void)
{
    if (!noise)
        noise = 0x1D872B41;                 /* 0 would stay 0 */
    noise ^= noise << 13;
    noise ^= noise >> 17;
    noise ^= noise << 5;
    return noise;
}

/* 0 to n-1, without the 32-bit division a 68000 lacks */
u16 below(u16 n)
{
    return (u32)rnd() * n >> 16;
}

/* Fill NOISE with random bits: what every picture is drawn over. */
void make_noise(void)
{
    u32 *a = (u32 *)NOISE;

    for (u16 i = 0; i < 8000; i++) {
        rnd();
        *a++ = noise;
    }
}

/* Both buffers get the same noise. */
void start_from_noise(void)
{
    const u32 *from = (const u32 *)NOISE;
    u32 *a = (u32 *)DRAWN, *b = (u32 *)EXPECTED;

    for (u16 i = 0; i < 1000; i++) {
        *a++ = *b++ = *from++; *a++ = *b++ = *from++; *a++ = *b++ = *from++; *a++ = *b++ = *from++;
        *a++ = *b++ = *from++; *a++ = *b++ = *from++; *a++ = *b++ = *from++; *a++ = *b++ = *from++;
    }
}

/* 1 if both buffers hold the same picture */
int same(void)
{
    const u32 *a = (const u32 *)DRAWN, *b = (const u32 *)EXPECTED;

    for (u16 i = 0; i < 8000; i++)
        if (*a++ != *b++)
            return 0;
    return 1;
}

#ifndef PROGRAM     /* the rest tests what only the ROM has */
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
        u16 h = n < 4 ? 3 - n : below(n & 7 ? 20 : 45);

        for (u16 i = 0; i < 16; i++)
            pattern[i] = rnd();
        f.x1 = below(width[rez] - w);
        f.y1 = below(height[rez] - h);
        f.x2 = f.x1 + w;
        f.y2 = f.y1 + h;
        f.colour = n % 3 ? rnd() & 15 : n & 1 ? 15 : 0;
        f.mode = mode;
        f.pattern = n & 1 ? pattern : 0;
        start_from_noise();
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

/* One pixel of one letter at a time, straight from the font. */
static void slow_text(const struct text *t, u16 rez)
{
    u16 planes = 4 >> rez, high = rez == 2 ? 16 : 8;

    for (u16 i = 0; i < t->length; i++) {
        u8 c = ((const u8 *)t->string)[i];
        const u8 *glyph = (rez == 2 ? font8x16 : font8x8) +
                          (c >= 32 && c < 128 ? (c - 32) * high : 0);

        for (u16 row = 0; row < high; row++)
            for (u16 col = 0; col < 8; col++) {
                u16 x = t->x + 8 * i + col, bit = 0x8000 >> (x & 15);
                int on = glyph[row] >> (7 - col) & 1;
                u16 *w = (u16 *)(EXPECTED + (u32)(u16)(t->y + row) * screen_line[rez])
                         + (x >> 4) * planes;

                for (u16 p = 0; p < planes; p++) {
                    int colour = t->colour >> p & 1, old = (w[p] & bit) != 0, new = old;

                    switch (t->mode) {
                    case 1: new = on & colour; break;
                    case 2: new = on ? colour : old; break;
                    case 3: new = old ^ on; break;
                    case 4: new = on ? old : colour; break;
                    }
                    w[p] = new ? w[p] | bit : w[p] & ~bit;
                }
            }
    }
}

static int text_cases(u8 rez, void (*draw)(const struct text *), int any_place, u16 cases)
{
    static char string[82];
    u32 screen = REG32(0x44E);
    u8 shift = REG8(0x44C);
    int ok = 1;

    for (u16 n = 0; n < cases && ok; n++) {
        struct text t;

        t.length = 1 + (n < 20 ? n : below(screen_w[rez] / 8));
        for (u16 i = 0; i < sizeof string; i++)
            string[i] = n % 5 ? 32 + below(96) : rnd();
        t.string = string;
        t.wide = 0;
        t.x = below(screen_w[rez] - 8 * t.length + 1);
        if (!any_place)
            t.x &= ~7;
        t.y = below(screen_h[rez] - 15);
        t.colour = rnd() & 15;
        t.mode = any_place ? 1 + (n & 3) : 1;
        start_from_noise();
        slow_text(&t, rez);
        REG32(0x44E) = DRAWN;
        REG8(0x44C) = rez;
        draw(&t);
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

/*
 * What a copy means, a pixel at a time, always read from the untouched noise,
 * which is what a correct overlapping copy amounts to.
 */
static void slow_copy(const struct copy *c)
{
    for (u16 y = 0; y < c->h; y++)
        for (u16 x = 0; x < c->w; x++) {
            u16 sx = c->sx + x, dx = c->dx + x;
            const u16 *s = (const u16 *)(NOISE + (u32)(u16)(c->sy + y) * (u16)c->src_line)
                           + (sx >> 4) * c->src_planes;
            u16 *d = (u16 *)(EXPECTED + (u32)(u16)(c->dy + y) * (u16)c->dst_line)
                     + (dx >> 4) * c->dst_planes;
            u16 sbit = 0x8000 >> (sx & 15), dbit = 0x8000 >> (dx & 15);

            for (u16 p = 0; p < c->dst_planes; p++) {
                int from = (s[c->src_planes == 1 ? 0 : p] & sbit) != 0;
                int to = (d[p] & dbit) != 0;
                /* the operation number is its own truth table */
                int bit = c->op[p] >> (from ? to ? 0 : 1 : to ? 2 : 3) & 1;
                d[p] = bit ? d[p] | dbit : d[p] & ~dbit;
            }
        }
}

enum { APART, SAME_LINES, SAME_RASTER, SPREAD };

#ifndef BENCH
#define cpu_copy 0
#endif
static int copy_cases(u8 rez, u16 kind, void (*draw)(const struct copy *), u16 ops, u16 cases)
{
    for (u16 n = 0; n < cases; n++) {
        struct copy c;

        c.w = 1 + (n < 40 ? n : below(n & 7 ? 90 : screen_w[rez]));
        c.h = 1 + below(n & 7 ? 16 : 45);
        c.sx = below(screen_w[rez] - c.w + 1);
        c.dx = below(screen_w[rez] - c.w + 1);
        c.sy = below(screen_h[rez] - c.h + 1);
        c.dy = below(screen_h[rez] - c.h + 1);
        if (kind == SAME_LINES) {               /* overlap for certain */
            c.dy = c.sy;
            c.dx = c.sx + (short)below(41) - 20;
        } else if (kind == SAME_RASTER) {
            c.dy = c.sy + (short)below(9) - 4;
            c.dx = c.sx + (short)below(41) - 20;
        }
        if (draw == cpu_copy && kind == SAME_RASTER && c.dy == c.sy)
            continue;
        if (c.dx < 0 || c.dy < 0 || c.dx + c.w > screen_w[rez] || c.dy + c.h > screen_h[rez])
            continue;
        c.src = (const void *)(kind == APART || kind == SPREAD ? NOISE : DRAWN);
        c.dst = (void *)DRAWN;
        c.src_line = c.dst_line = screen_line[rez];
        c.src_planes = c.dst_planes = 4 >> rez;
        if (kind == SPREAD) {
            c.src_planes = 1;
            c.sx = below((screen_line[rez] << 3) - c.w + 1);
        }
        for (u16 p = 0; p < 4; p++)
            c.op[p] = ops == 1 ? 3 : kind == SPREAD ? below(16) : n & 15;
        start_from_noise();
        slow_copy(&c);
        draw(&c);
        if (!same())
            return 0;
    }
    return 1;
}

static int copy_all(u16 kind)
{
    return copy_cases(0, kind, blit_copy, 16, 64) && copy_cases(1, kind, blit_copy, 16, 48) &&
           copy_cases(2, kind, blit_copy, 16, 48);
}

/* Called in supervisor mode, before the system call tests. */
void test_blitter(void)
{
    static const char *const names[] = { "fill replace", "fill transp.", "fill XOR", "fill reverse" };

    noise = 0x2468ACE1;
    make_noise();
    for (u16 mode = 1; mode <= 4; mode++)
        check(names[mode - 1], fill_cases(0, mode, blit_fill, 24) &&
                               fill_cases(1, mode, blit_fill, 12) &&
                               fill_cases(2, mode, blit_fill, 12));
    check("copy apart", copy_all(APART));
    check("copy same lines", copy_all(SAME_LINES));
    check("copy overlap", copy_all(SAME_RASTER));
    check("copy 1 plane", copy_all(SPREAD));
    check("text", text_cases(0, blit_text, 1, 60) && text_cases(1, blit_text, 1, 60) &&
                  text_cases(2, blit_text, 1, 60));
    check("clock with fill", clock_survives());
#ifdef BENCH
    check("CPU baseline", fill_cases(0, 1, cpu_fill, 24) && fill_cases(0, 2, cpu_fill, 24) &&
                          fill_cases(0, 3, cpu_fill, 24) && fill_cases(0, 4, cpu_fill, 24));
    check("CPU text base", text_cases(0, cpu_text, 0, 40));
    check("CPU copy base", copy_cases(0, APART, cpu_copy, 1, 64) &&
                           copy_cases(0, SAME_RASTER, cpu_copy, 1, 64));
#endif
}
#endif
