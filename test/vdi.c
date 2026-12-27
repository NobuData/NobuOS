/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - the VDI, compared pixel by pixel with a slow model.
 *
 * Random calls, with rectangles, text and copies that hang over every edge of
 * a random clipping rectangle, in all three screen formats on any monitor.
 */
#include "../src/boot.h"
#include "draw.h"
#include "trap.h"
#include "../programs/vdi.h"

extern u16 unimplemented[3];

static u16 rez, planes;
static short clip[4];                   /* what is allowed to change */
static const u8 pen16[] = { 0, 15, 1, 2, 4, 6, 3, 5, 7, 8, 9, 10, 12, 14, 11, 13 };
static const u8 pen4[] = { 0, 3, 1, 2 };

/* The hardware color of a pen; pens there are not act as 1. */
static u16 color_of(u16 pen)
{
    if (rez == 0)
        return pen16[pen < 16 ? pen : 1];
    if (rez == 1)
        return pen4[pen < 4 ? pen : 1];
    return pen < 2 ? pen : 1;
}

/* 16 bits are enough here, and all a 68000 can do in one instruction */
static u16 times(u16 a, u16 b) { return a * b; }

static u16 *word_at(u32 base, u16 x, u16 y)
{
    return (u16 *)(base + (u32)y * screen_line[rez]) + times(x >> 4, planes);
}

/* What the writing modes mean, one pixel at a time. */
static void pixel(short x, short y, int on, u16 mode, u16 color, u16 back)
{
    u16 *w, bit = 0x8000 >> (x & 15);

    if (x < clip[0] || y < clip[1] || x > clip[2] || y > clip[3])
        return;
    w = word_at(EXPECTED, x, y);
    for (u16 p = 0; p < planes; p++) {
        int c = color >> p & 1, b = back >> p & 1, old = (w[p] & bit) != 0, new = old;

        switch (mode) {
        case 1: new = on ? c : b; break;
        case 2: new = on ? c : old; break;
        case 3: new = old ^ on; break;
        case 4: new = on ? old : c; break;
        }
        w[p] = new ? w[p] | bit : w[p] & ~bit;
    }
}

/* A coordinate that may be up to 60 outside */
static short around(u16 size)
{
    return (short)below(size + 120) - 60;
}

static short lower(short a, short b) { return a < b ? a : b; }
static short higher(short a, short b) { return a > b ? a : b; }

/* Half of the time a random rectangle, given in any order, else the screen */
static void random_clip(void)
{
    corners(around(screen_w[rez]), around(screen_h[rez]), around(screen_w[rez]), around(screen_h[rez]));
    clip[0] = clip[1] = 0;
    clip[2] = screen_w[rez] - 1;
    clip[3] = screen_h[rez] - 1;
    intin[0] = rnd() & 1;
    if (intin[0]) {
        clip[0] = higher(0, lower(ptsin[0], ptsin[2]));
        clip[1] = higher(0, lower(ptsin[1], ptsin[3]));
        clip[2] = lower(clip[2], higher(ptsin[0], ptsin[2]));
        clip[3] = lower(clip[3], higher(ptsin[1], ptsin[3]));
    }
    vdi(129, 2, 1);
}

static int rectangles(u16 opcode, u16 cases)
{
    extern const u16 patterns[24][16], hatches[12][16];
    static u16 user[16];

    for (u16 n = 0; n < cases; n++) {
        u16 inside = n % 5, style, color = below(20), mode = 1 + below(4), edge = rnd() & 1;
        short x1, y1, x2, y2;
        const u16 *pattern;

        random_clip();
        x1 = around(screen_w[rez]);
        y1 = around(screen_h[rez]);
        x2 = n & 8 ? around(screen_w[rez]) : x1 + (short)below(80) - 40;
        y2 = n % 7 < 2 ? y1 + (n % 7) : y1 + (short)below(60) - 30;
        style = 1 + below(inside == 3 ? 12 : 24);
        for (u16 i = 0; i < 16; i++)
            user[i] = intin[i] = rnd();
        vdi(112, 0, 16);
        if (vdi1(23, inside) != (short)inside || vdi1(24, style) != (short)style)
            return 0;
        vdi1(25, color);
        vdi1(32, mode);
        vdi1(104, edge);
        pattern = inside == 2 ? patterns[style - 1] : inside == 3 ? hatches[style - 1] : user;
        color = color_of(color);

        start_from_noise();
        corners(x1, y1, x2, y2);
        contrl[5] = 1;
        vdi(opcode, 2, 0);
        for (short y = lower(y1, y2); y <= higher(y1, y2); y++)
            for (short x = lower(x1, x2); x <= higher(x1, x2); x++) {
                int on = inside == 1 || (inside > 1 && pattern[y & 15] >> (15 - (x & 15)) & 1);

                if (opcode == 11 && edge && (x == x1 || x == x2 || y == y1 || y == y2)) {
                    if (mode != 4)
                        pixel(x, y, 1, mode, color, 0);
                } else {
                    pixel(x, y, on, mode, color, 0);
                }
            }
        if (!same())
            return 0;
    }
    return 1;
}

static int texts(u16 cases)
{
    u16 high = rez == 2 ? 16 : 8;
    /* from the point given to the top line: base, half, ascent, bottom, descent, top */
    static const u8 up[2][6] = { { 6, 2, 0, 7, 7, 0 }, { 13, 5, 2, 15, 15, 0 } };

    for (u16 n = 0; n < cases; n++) {
        static short letters[100];
        u16 length = below(n & 3 ? 20 : 100), color = below(20), mode = 1 + (n & 3), h = below(3), v = below(6);
        short x = around(screen_w[rez]), y = around(screen_h[rez]), left, top;

        random_clip();
        vdi1(22, color);
        vdi1(32, mode);
        intin[0] = h;
        intin[1] = v;
        vdi(39, 0, 2);
        if (intout[0] != (short)h || intout[1] != (short)v)
            return 0;
        for (u16 i = 0; i < length; i++)
            letters[i] = intin[i] = n % 5 ? 32 + below(96) : rnd();
        start_from_noise();
        ptsin[0] = x;
        ptsin[1] = y;
        vdi(8, 1, length);
        color = color_of(color);
        left = x - (short)(length * 4 * h);
        top = y - up[rez == 2][v];
        for (u16 i = 0; i < length; i++) {
            u16 c = letters[i];
            const u8 *glyph = (rez == 2 ? font8x16 : font8x8) + (c >= 32 && c < 128 ? (c - 32) * high : 0);

            for (u16 row = 0; row < high; row++)
                for (u16 col = 0; col < 8; col++)
                    pixel(left + 8 * i + col, top + row, glyph[row] >> (7 - col) & 1, mode, color, 0);
        }
        if (!same())
            return 0;
    }
    return 1;
}

/* One plane, or as many as the screen, in memory */
#define stored ((u16 *)0x38000UL)
#define before ((u16 *)0x39000UL)       /* as it was */

static int copies(u16 opcode, u16 cases)
{
    for (u16 n = 0; n < cases; n++) {
        struct raster memory = { stored, 128, 0, 8, 0, 1, 0, 0, 0 }, screen = { 0 };
        int one = opcode == 121, from_memory = one || n % 3 == 0, to_memory = !one && n % 3 == 1;
        u16 across = 1 + below(100), down = 1 + below(40), op = n & 15, mode = 1 + (n & 3);
        u16 fore = below(20), back = below(20);
        short sx, sy, dx, dy;

        memory.planes = one ? 1 : planes;
        memory.h = one ? 256 : 64 << rez;
        for (u16 i = 0; i < 2048; i++)
            before[i] = stored[i] = rnd();
        random_clip();
        sx = from_memory ? below(128 - across) : below(screen_w[rez] - across);
        sy = from_memory ? below(memory.h - down) : below(screen_h[rez] - down);
        dx = to_memory ? (short)below(128 - across) : n % 3 == 2 ? sx + (short)below(61) - 30 : around(screen_w[rez]);
        dy = to_memory ? (short)below(memory.h - down) : n % 3 == 2 ? sy + (short)below(21) - 10 : around(screen_h[rez]);
        start_from_noise();
        corners(sx, sy, sx + across - 1, sy + down - 1);
        ptsin[4] = dx;
        ptsin[5] = dy;
        ptsin[6] = dx + across - 1;
        ptsin[7] = dy + down - 1;
        set_raster(7, from_memory ? &memory : &screen);
        set_raster(9, to_memory ? &memory : &screen);
        intin[0] = one ? mode : op;
        intin[1] = fore;
        intin[2] = back;
        vdi(opcode, 4, one ? 3 : 1);
        fore = color_of(fore);
        back = color_of(back);

        for (u16 y = 0; y < down; y++)
            for (u16 x = 0; x < across; x++) {
                u16 bit = 0x8000 >> ((sx + x) & 15), to = 0x8000 >> ((dx + x) & 15);
                const u16 *s = from_memory ? before + times((sy + y) * 8 + ((sx + x) >> 4), memory.planes)
                                           : word_at(NOISE, sx + x, sy + y);

                if (one) {
                    pixel(dx + x, dy + y, (*s & bit) != 0, mode, mode == 4 ? back : fore, back);
                    continue;
                }
                for (u16 p = 0; p < planes; p++) {
                    int in = (s[p] & bit) != 0, old;
                    u16 *d;

                    if (to_memory) {
                        d = stored + times((dy + y) * 8 + ((dx + x) >> 4), planes) + p;
                        old = (before[d - stored] & to) != 0;
                    } else {
                        if ((short)(dx + x) < clip[0] || (short)(dx + x) > clip[2] ||
                            (short)(dy + y) < clip[1] || (short)(dy + y) > clip[3])
                            break;
                        d = word_at(EXPECTED, dx + x, dy + y) + p;
                        old = (*d & to) != 0;
                    }
                    /* the operation number is its own truth table */
                    old = op >> (in ? old ? 0 : 1 : old ? 2 : 3) & 1;
                    if (to_memory) {
                        if (((*d & to) != 0) != old)
                            return 0;
                        *d = before[d - stored] & to ? *d | to : *d & ~to;  /* put it back */
                    } else {
                        *d = old ? *d | to : *d & ~to;
                    }
                }
            }
        for (u16 i = 0; i < 2048; i++)      /* nothing beside it has changed */
            if (stored[i] != before[i])
                return 0;
        if (!same())
            return 0;
    }
    return 1;
}

/* Everything drawn, in one format */
static u16 passed[6];
static void draw_all(short handle)
{
    contrl[6] = handle;
    passed[0] += rectangles(114, 100);
    passed[1] += rectangles(11, 100);
    passed[2] += texts(80);
    passed[3] += copies(109, 72);
    passed[4] += copies(121, 40);
    start_from_noise();
    vdi(3, 0, 0);
    for (u16 i = 0; i < 8000; i++)
        ((u32 *)EXPECTED)[i] = 0;
    passed[5] += same();
}

/* Called in supervisor mode, before the system call tests. */
void test_vdi(void)
{
    u32 screen = REG32(0x44E);
    u8 shift = REG8(0x44C);
    short first, second;
    int ok;

    for (rez = 0; rez < 3; rez++) {
        short handle;

        planes = 4 >> rez;
        REG32(0x44E) = DRAWN;
        REG8(0x44C) = rez;
        handle = open_vdi(100);
        draw_all(handle);
        vdi(101, 0, 0);
        REG32(0x44E) = screen;
        REG8(0x44C) = shift;
    }
    check("vr_recfl", passed[0] == 3);
    check("v_bar", passed[1] == 3);
    check("v_gtext", passed[2] == 3);
    check("vro_cpyfm", passed[3] == 3);
    check("vrt_cpyfm", passed[4] == 3);
    check("v_clrwk", passed[5] == 3);

    rez = shift;
    planes = 4 >> rez;
    first = open_vdi(100);
    ok = intout[0] == (short)screen_w[rez] - 1 && intout[1] == (short)screen_h[rez] - 1 && intout[13] == 1 << planes &&
         contrl[2] == 6 && contrl[4] == 45;
    second = open_vdi(100);
    check("v_opnvwk", ok && first > 0 && second > 0 && first != second);
    vdi1(25, 0);                            /* two workstations, two sets of attributes */
    contrl[6] = first;
    vdi1(25, 1);
    contrl[6] = second;
    vdi(37, 0, 0);
    ok = intout[1] == 0;
    contrl[6] = first;
    vdi(37, 0, 0);
    check("separate attributes", ok && intout[1] == 1 && contrl[4] == 5);
    vdi1(102, 1);
    check("vq_extnd", intout[4] == (short)planes && intout[19] == 0 && ptsout[2] == (short)screen_w[rez] - 1);
    vdi1(12, 0);
    ok = contrl[2] == 2 && ptsout[2] == 8 && ptsout[3] == (rez == 2 ? 16 : 8);
    vdi(116, 0, 5);
    check("text sizes", ok && ptsout[4] == 40 && ptsout[5] == ptsout[7] && ptsout[5] == (rez == 2 ? 16 : 8));

    ok = vdi1(13, 900) == 0 && vdi1(106, 31) == 0 && vdi1(21, 5) == 1;
    ok &= vdi1(107, 10) == (rez == 2 ? 10 : 9) && contrl[2] == 2 && contrl[4] == 1 && ptsout[2] == 8;
    check("one plain font", ok);
    ok = vdi1(117, 'A') == 'A' && ptsout[0] == 8 && contrl[2] == 3 && vdi1(117, 200) == -1;
    vdi(131, 0, 0);
    ok &= intout[0] == 32 && intout[1] == 127 && ptsout[0] == 8 && contrl[2] == 5 && contrl[4] == 2 &&
          ptsout[1] + ptsout[9] + 1 == (rez == 2 ? 16 : 8);
    check("vqt_width fontinfo", ok);
    vdi1(22, 1);
    vdi1(32, 3);
    intin[0] = 2;
    intin[1] = 4;
    vdi(39, 0, 2);
    vdi(38, 0, 0);
    ok = intout[0] == 1 && intout[1] == 1 && intout[2] == 0 && intout[3] == 2 && intout[4] == 4 && intout[5] == 3 &&
         ptsout[2] == 8 && contrl[2] == 2 && contrl[4] == 6;
    check("vqt_attributes", ok);
    ok = vdi1(32, 9) == 1 && vdi1(23, 7) == 0 && vdi1(25, 77) == 1 && vdi1(22, -3) == 1 && vdi1(104, 5) == 1;
    vdi1(23, 3);
    check("values out of range", ok && vdi1(24, 13) == 1 && vdi1(24, 12) == 12);

    intin[0] = 2;                           /* pen 2: a color and back again */
    intin[1] = 1000;
    intin[2] = 333;
    intin[3] = 0;
    vdi(14, 0, 4);
    intin[0] = 2;
    intin[1] = 1;
    vdi(26, 0, 2);
    ok = rez == 2 ? intout[0] == -1 : intout[1] == 1000 && intout[2] == 333 && intout[3] == 0;
    intin[1] = 0;
    vdi(26, 0, 2);
    check("vs_color vq_color", ok && (rez == 2 || (intout[1] == 1000 && intout[2] == 333)) && contrl[4] == 4);
    set_palette();

    /* the screen workstation: clear, and no cursor blinking on it */
    Cconws("\033E\033ecursor");
    second = open_vdi(1);
    ok = second > 0;
    for (u32 t = REG32(0x4BA); REG32(0x4BA) < t + 250;)
        for (u32 *p = (u32 *)screen; p < (u32 *)(screen + 32000); p++)
            ok &= *p == 0;
    check("v_opnwk", ok);

    vdi(2, 0, 0);                           /* v_clswk */
    intout[0] = 99;
    vdi1(25, 1);
    check("v_clswk", intout[0] == 99);

    /* closed or invented handles must do nothing */
    contrl[6] = second;
    vdi(101, 0, 0);
    contrl[6] = second;
    intout[0] = 99;
    vdi1(25, 1);
    ok = intout[0] == 99;
    contrl[6] = -1;
    vdi1(25, 1);
    check("closed handle", ok && intout[0] == 99);
    contrl[6] = first;
    unimplemented[0] = 0;
    vdi(200, 0, 0);
    vdi(6, 0, 0);
    check("missing VDI call", unimplemented[0] == 2 && unimplemented[1] == 2 && unimplemented[2] == 6);
    contrl[6] = first;
    vdi(101, 0, 0);
}
