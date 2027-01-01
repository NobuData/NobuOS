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

u16 rez, planes;
short clip[4];                   /* what is allowed to change */
static const u8 pen16[] = { 0, 15, 1, 2, 4, 6, 3, 5, 7, 8, 9, 10, 12, 14, 11, 13 };
static const u8 pen4[] = { 0, 3, 1, 2 };

/* The hardware color of a pen; pens there are not act as 1. */
u16 color_of(u16 pen)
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
void pixel(short x, short y, int on, u16 mode, u16 color, u16 back)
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
        short letters[100];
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

/*
 * The pixels nearest to the line, worked out from its left or upper end, and
 * drawn starting with dash `at`.  Returns the dash after it.
 */
u16 slow_line(const short *p, u16 dashes, u16 at, u16 mode, u16 color, int open)
{
    long dx = (long)p[2] - p[0], dy = (long)p[3] - p[1];
    u16 across = dx < 0 ? -dx : dx, down = dy < 0 ? -dy : dy, steep = down > across;
    u16 n = steep ? down : across, m = steep ? across : down;
    int back = steep ? dy < 0 : dx < 0;
    short x = back ? p[2] : p[0], y = back ? p[3] : p[1];
    short to = steep ? (back ? -dx : dx) < 0 ? -1 : 1 : (back ? -dy : dy) < 0 ? -1 : 1;
    long error = n;                         /* 2 * i * m + n, less 2 * n a place */

    for (u16 i = 0;; i++) {
        u16 step = back ? n - i : i;

        if (!open || step != n)
            pixel(x, y, dashes >> (15 - ((at + step) & 15)) & 1, mode, color, 0);
        if (i == n)
            break;
        error += 2UL * m;
        if (n && error >= 2L * n) {
            error -= 2L * n;
            if (steep)
                x += to;
            else
                y += to;
        }
        if (steep)
            y++;
        else
            x++;
    }
    return at + n;
}

static int lines(u16 cases)
{
    static const u16 types[] = { 0xFFFF, 0xFFF0, 0xC0C0, 0xFF18, 0xFF00, 0xF191 };

    for (u16 n = 0; n < cases; n++) {
        u16 count = n & 3 ? 2 : 3 + below(4), type = n & 1 ? 1 : 1 + below(7), color = below(20);
        u16 mode = 1 + below(4), user = rnd(), at = 0;
        static short p[16];
        int closed;

        random_clip();
        vdi1(113, user);
        if (vdi1(15, type) != (short)type)
            return 0;
        vdi1(17, color);
        vdi1(32, mode);
        for (u16 i = 0; i < count; i++) {
            u16 far = n % 11 == 3 ? 8 : 1;  /* mostly near the screen, sometimes far away */

            p[2 * i] = around(screen_w[rez]) * (short)far;
            p[2 * i + 1] = around(screen_h[rez]) * (short)far;
        }
        switch (n % 10) {                   /* the special ones */
        case 1: p[3] = p[1]; break;
        case 2: p[2] = p[0]; break;
        case 4: p[3] = p[1] + (short)below(9) - 4; break;           /* shallow */
        case 5: p[2] = p[0] + (short)below(9) - 4; break;
        case 6: p[2] = p[0] + 40; p[3] = p[1] + (rnd() & 1 ? 40 : -40); break;
        case 7: p[2] = p[0] + (short)below(5) - 2; p[3] = p[1] + (short)below(5) - 2; break;
        case 8: p[2 * count - 2] = p[0]; p[2 * count - 1] = p[1]; break;    /* closed */
        }
        for (u16 i = 0; i < 2 * count; i++)
            ptsin[i] = p[i];
        start_from_noise();
        vdi(6, count, 0);
        closed = count > 2 && p[2 * count - 2] == p[0] && p[2 * count - 1] == p[1];
        color = color_of(color);
        for (u16 i = 0; i < count - 1; i++)
            at = slow_line(p + 2 * i, type == 7 ? user : types[type - 1], at, mode, color,
                           mode == 3 && (i < count - 2 || closed));
        if (!same())
            return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------ shapes --- */

/* The attributes of a filled shape, at random.  -> the pattern, and what the model needs */
static const u16 *fill_at_random(u16 n, u16 *user, u16 *inside, u16 *mode, u16 *color, u16 *edge)
{
    extern const u16 patterns[24][16], hatches[12][16];
    u16 style;

    *inside = n % 5;
    *color = below(20);
    *mode = 1 + below(4);
    *edge = rnd() & 1;
    style = 1 + below(*inside == 3 ? 12 : 24);
    for (u16 i = 0; i < 16; i++)
        user[i] = intin[i] = rnd();
    vdi(112, 0, 16);
    vdi1(23, *inside);
    vdi1(24, style);
    vdi1(25, *color);
    vdi1(32, *mode);
    vdi1(104, *edge);
    *color = color_of(*color);
    return *inside == 2 ? patterns[style - 1] : *inside == 3 ? hatches[style - 1] : user;
}

/* 16 bits times 16 bits in 32: one instruction, and no other multiplication is there */
static u32 mulu(u16 a, u16 b)
{
    u32 r = a;

    __asm__("mulu.w %1,%0" : "+d"(r) : "d"(b));
    return r;
}

static long muls(short a, short b)
{
    long r = a;

    __asm__("muls.w %1,%0" : "+d"(r) : "d"(b));
    return r;
}

/* The largest t with t * by <= n, for by > 0: a division that rounds down, without one */
static short divided(long n, u16 by)
{
    short low = -2048, high = 2048;         /* low * by <= n < high * by */

    while (high - low > 1) {
        short middle = (low + high) >> 1;

        if (2 * muls(middle, by >> 1) + (by & 1 ? middle : 0) <= n)
            low = middle;
        else
            high = middle;
    }
    return low;
}

/* A filled area as the model sees it: from crossing to crossing in every row, then the outline */
static void slow_area(const short *p, u16 count, u16 inside, const u16 *pattern, u16 mode, u16 color, u16 edge)
{
    short top = p[1], bottom = p[1];

    for (u16 i = 0; i < count; i++) {
        top = lower(top, p[2 * i + 1]);
        bottom = higher(bottom, p[2 * i + 1]);
    }
    for (short y = higher(top, clip[1]); y < bottom && y <= clip[3]; y++) {
        short xs[32], found = 0;

        for (u16 i = 0; i < count; i++) {
            u16 j = i + 1 == count ? 0 : i + 1;
            short x1 = p[2 * i], y1 = p[2 * i + 1], x2 = p[2 * j], y2 = p[2 * j + 1], x, at;

            if (y1 > y2) {
                x1 = p[2 * j]; y1 = p[2 * j + 1]; x2 = p[2 * i]; y2 = p[2 * i + 1];
            }
            if (y < y1 || y >= y2 || found == 32)
                continue;
            x = x1 + divided(muls(y - y1, 2 * (x2 - x1)) + (y2 - y1), 2 * (y2 - y1));
            for (at = found++; at > 0 && xs[at - 1] > x; at--)
                xs[at] = xs[at - 1];
            xs[at] = x;
        }
        for (short i = 0; i + 1 < found; i += 2)
            for (short x = higher(xs[i], clip[0]); x <= xs[i + 1] && x <= clip[2]; x++)
                pixel(x, y, inside == 1 || (inside > 1 && pattern[y & 15] >> (15 - (x & 15)) & 1), mode, color, 0);
    }
    if (edge && mode != 4)
        for (u16 i = 0; i < count; i++) {
            u16 j = i + 1 == count ? 0 : i + 1;
            short side[4] = { p[2 * i], p[2 * i + 1], p[2 * j], p[2 * j + 1] };

            slow_line(side, 0xFFFF, 0, mode, color, mode == 3);
        }
}

/* v_fillarea */
static int areas(u16 cases)
{
    for (u16 n = 0; n < cases; n++) {
        u16 count = n % 13 == 5 ? 1 + below(2) : 3 + below(5), inside, mode, color, edge, user[16];
        short p[16];
        const u16 *pattern;

        random_clip();
        pattern = fill_at_random(n, user, &inside, &mode, &color, &edge);
        for (u16 i = 0; i < count; i++) {
            p[2 * i] = around(screen_w[rez]);
            p[2 * i + 1] = around(screen_h[rez]);
        }
        switch (n % 9) {                    /* the special ones */
        case 1: p[3] = p[1]; break;                                 /* a level side */
        case 2: p[2] = p[0]; break;
        case 3: p[2] = p[0]; p[3] = p[1]; break;                    /* the same corner twice */
        case 4: p[5] = p[1]; p[3] = p[1] + 1; break;
        case 7:                                                     /* far above and below */
            p[1] -= 15000;
            p[3] += 15000;
            vdi1(104, edge = 0);            /* v_pline has lines as long as that */
            break;
        case 8:
            p[1] -= 7000;
            p[3] += 7000;
            break;
        case 6:                                                     /* small */
            for (u16 i = 1; i < count; i++) {
                p[2 * i] = p[0] + (short)below(30) - 15;
                p[2 * i + 1] = p[1] + (short)below(30) - 15;
            }
            break;
        }
        for (u16 i = 0; i < 2 * count; i++)
            ptsin[i] = p[i];
        start_from_noise();
        vdi(9, count, 0);
        slow_area(p, count, inside, pattern, mode, color, edge);
        if (!same())
            return 0;
    }
    return 1;
}

/* 64 bits, which the ellipse needs: a * b + c * d, and whether that is at most e * f */
static void add_product(u32 *sum, u32 a, u32 b)
{
    u32 low = mulu(a, b), one = mulu(a >> 16, b), two = mulu(a, b >> 16);
    u32 high = mulu(a >> 16, b >> 16), middle = one + two, was = sum[1];

    if (middle < one)
        high += 0x10000;
    high += middle >> 16;
    middle <<= 16;
    low += middle;
    if (low < middle)
        high++;
    sum[1] += low;
    sum[0] += high + (sum[1] < was);
}

/* Does the ellipse reach pixel w in row dy?  The middle of the pixel must be inside the
   ellipse that is half a pixel larger all around: (2w / A)^2 + (2dy / B)^2 <= 1. */
static int reaches(u16 a, u16 b, u16 w, u16 dy)
{
    u32 left[2] = { 0, 0 }, right[2] = { 0, 0 };
    u16 across = 2 * a + 1, down = 2 * b + 1;

    add_product(left, mulu(down, down), mulu(2 * w, 2 * w));
    add_product(left, mulu(across, across), mulu(2 * dy, 2 * dy));
    add_product(right, mulu(across, across), mulu(down, down));
    return left[0] < right[0] || (left[0] == right[0] && left[1] <= right[1]);
}

enum { MOST_ROUND = 300 };
struct round { short xl, xr, yt, yb, b; short far[MOST_ROUND + 1]; };

static int in_round(const struct round *r, short x, short y)
{
    short dy = y < r->yt ? r->yt - y : y > r->yb ? y - r->yb : 0, dx = x < r->xl ? r->xl - x : x > r->xr ? x - r->xr : 0;

    return dy <= r->b && dx <= r->far[dy];
}

/* A round shape as the model sees it; r has the rectangle in its middle.  Every pixel is
   asked whether it is in the shape, and whether a neighbor is not.  -> 0: the model is wrong */
static int slow_round(struct round *r, u16 a, u16 b, int outline, u16 inside, const u16 *pattern, u16 mode, u16 color, u16 edge)
{
    r->b = b;
    for (u16 dy = 0, w = a + 1; dy <= b; dy++) {
        while (w && !reaches(a, b, w, dy))
            w--;
        r->far[dy] = w;
        if ((dy == 0 && w != a) || !reaches(a, b, 0, dy) || reaches(a, b, 0, b + 1))
            return 0;                       /* as wide and as high as it says */
    }
    for (short y = higher(r->yt - (short)b, clip[1]); y <= r->yb + (short)b && y <= clip[3]; y++)
        for (short x = higher(r->xl - (short)a, clip[0]); x <= r->xr + (short)a && x <= clip[2]; x++) {
            int rim;

            if (!in_round(r, x, y))
                continue;
            rim = !in_round(r, x - 1, y) || !in_round(r, x + 1, y) || !in_round(r, x, y - 1) || !in_round(r, x, y + 1);
            if (outline) {
                if (rim)
                    pixel(x, y, 1, mode, color, 0);
            } else if (edge && rim) {
                if (mode != 4)
                    pixel(x, y, 1, mode, color, 0);
            } else {
                pixel(x, y, inside == 1 || (inside > 1 && pattern[y & 15] >> (15 - (x & 15)) & 1), mode, color, 0);
            }
        }
    return 1;
}

/* Circles, ellipses and boxes with round corners */
static int rounds(u16 cases)
{
    static const u16 width[] = { 338, 169, 372 };

    for (u16 n = 0; n < cases; n++) {
        u16 kind = n % 4, inside, mode, color, edge, user[16], a, b;
        short x1 = around(screen_w[rez]), y1 = around(screen_h[rez]), x2 = x1, y2 = y1;
        const u16 *pattern;
        struct round r;

        random_clip();
        pattern = fill_at_random(n, user, &inside, &mode, &color, &edge);
        a = n % 7 == 3 ? below(MOST_ROUND + 1) : below(40);
        b = n % 11 == 5 ? below(MOST_ROUND + 1) : below(40);
        if (n % 5 == 2) {                   /* thin and high, where both sides are one pixel: once is enough */
            a = below(3);
            b = 3 + below(37);
            vdi1(32, mode = 3);
            vdi1(104, edge = 1);
        }
        start_from_noise();
        if (kind == 0) {                    /* a circle is as high as it looks wide */
            b = 0;
            while (mulu(b + 1, 372) <= mulu(a, width[rez]) + 186)
                b++;
            ptsin[0] = x1; ptsin[1] = y1; ptsin[2] = ptsin[3] = ptsin[5] = 0;
            ptsin[4] = rnd() & 1 ? a : -a;
            contrl[5] = 4;
            vdi(11, 3, 0);
        } else if (kind == 1) {
            corners(x1, y1, a, rnd() & 1 ? b : -b);
            contrl[5] = 5;
            vdi(11, 2, 0);
        } else {
            x2 = n & 8 ? around(screen_w[rez]) : x1 + (short)below(80) - 40;
            y2 = n % 7 < 2 ? y1 + (n % 7) : y1 + (short)below(60) - 30;
            corners(x1, y1, x2, y2);
            if (kind == 2) {
                color = below(20);
                vdi1(17, color);
                color = color_of(color);
            }
            contrl[5] = kind == 2 ? 8 : 9;
            vdi(11, 2, 0);
            if (x1 > x2) { short t = x1; x1 = x2; x2 = t; }
            if (y1 > y2) { short t = y1; y1 = y2; y2 = t; }
            a = lower(rez ? 10 : 5, (x2 - x1) >> 1);
            b = lower(rez == 2 ? 10 : 5, (y2 - y1) >> 1);
        }
        r.xl = r.xr = x1;                   /* round the middle, or in the corners of the box */
        r.yt = r.yb = y1;
        if (kind > 1) {
            r.xl = x1 + a; r.xr = x2 - a; r.yt = y1 + b; r.yb = y2 - b;
        }
        if (!slow_round(&r, a, b, kind == 2, inside, pattern, mode, color, edge))
            return 0;                       /* the model itself */
        if (!same())
            return 0;

        /* v_get_pixel sees what is there */
        for (u16 i = 0; i < 4; i++) {
            short x = around(screen_w[rez]), y = around(screen_h[rez]), bits = 0;

            ptsin[0] = x;
            ptsin[1] = y;
            vdi(105, 1, 0);
            if (x >= 0 && y >= 0 && x < (short)screen_w[rez] && y < (short)screen_h[rez])
                for (u16 q = 0; q < planes; q++)
                    bits |= (word_at(DRAWN, x, y)[q] >> (15 - (x & 15)) & 1) << q;
            if (contrl[4] != 2 || intout[0] != bits || color_of(intout[1]) != (u16)bits || (!bits && intout[1]))
                return 0;
        }
    }
    return 1;
}

/* The sine of any angle in tenths of a degree, 32767 for one */
static short sine(short angle)
{
    extern const short sines[901];
    short minus = 0, value;

    while (angle < 0)
        angle += 3600;
    while (angle >= 3600)
        angle -= 3600;
    if (angle >= 1800) {
        angle -= 1800;
        minus = 1;
    }
    value = sines[angle > 900 ? 1800 - angle : angle];
    return minus ? -value : value;
}

/* Arcs are lines through points on the ellipse, pies are filled areas with them and the
   middle.  The table of sines is the ROM's, so it is looked at first. */
static int arcs(u16 cases)
{
    static const u16 types[] = { 0xFFFF, 0xFFF0, 0xC0C0, 0xFF18, 0xFF00, 0xF191 };
    static const u16 width[] = { 338, 169, 372 };
    static const short known[] = { 0, 0, 100, 5690, 450, 23170, 600, 28377, 900, 32767, 1, 57, 899, 32767 };

    for (u16 i = 0; i < 14; i += 2)
        if (sine(known[i]) != known[i + 1] || sine(known[i] + 1800) != -known[i + 1] || sine(1800 - known[i]) != known[i + 1] ||
            sine(-known[i]) != -known[i + 1])
            return 0;
    for (short i = 1; i <= 900; i++)
        if (sine(i) < sine(i - 1))
            return 0;

    for (u16 n = 0; n < cases; n++) {
        u16 kind = n % 4, pie = kind & 1, inside, mode, color, edge, user[16], a = below(n % 6 == 4 ? 300 : 60), b = below(60);
        u16 type = 1 + below(7), dashes = rnd(), at = 0, steps, most, count = 0;
        short x = around(screen_w[rez]), y = around(screen_h[rez]), from = (short)below(3600), to = (short)below(3600), far;
        short p[2 * 122];
        const u16 *pattern;
        int closed;

        switch (n % 7) {                    /* the special ones */
        case 1: to = from; break;                                   /* all the way round */
        case 2: from = 0; to = 3600; break;
        case 3: from -= 7200; to += 7200; break;
        case 4: to = from + 1; break;                               /* next to nothing */
        case 5: from = 900 * (short)below(4); to = 900 * (short)below(5); break;
        }
        random_clip();
        pattern = fill_at_random(n, user, &inside, &mode, &color, &edge);
        if (!pie) {
            color = below(20);
            vdi1(113, dashes);
            vdi1(15, type);
            vdi1(17, color);
            color = color_of(color);
        }
        start_from_noise();
        intin[0] = from;
        intin[1] = to;
        if (kind < 2) {                     /* of a circle */
            b = 0;
            while (mulu(b + 1, 372) <= mulu(a, width[rez]) + 186)
                b++;
            ptsin[0] = x; ptsin[1] = y; ptsin[2] = ptsin[3] = ptsin[4] = ptsin[5] = ptsin[7] = 0;
            ptsin[6] = a;
            contrl[5] = 2 + pie;
            vdi(11, 4, 2);
        } else {
            corners(x, y, a, b);
            contrl[5] = 6 + pie;
            vdi(11, 2, 2);
        }

        while (from < 0) from += 3600;
        while (from >= 3600) from -= 3600;
        while (to < 0) to += 3600;
        while (to >= 3600) to -= 3600;
        far = to - from;
        if (far <= 0)
            far += 3600;
        most = lower(120, 16 + (higher(a, b) >> 1));
        for (steps = 1; mulu(steps, 3600) < mulu(most, far); steps++)
            ;
        if (pie) {
            p[0] = x;
            p[1] = y;
            count = 1;
        }
        for (u16 i = 0; i <= steps; i++, count++) {
            u32 part = mulu(i, far);
            short angle;

            __asm__("divu.w %1,%0" : "+d"(part) : "d"(steps));
            angle = from + (short)part;
            p[2 * count] = x + (short)((muls(a, sine(angle + 900)) + 16384) >> 15);
            p[2 * count + 1] = y - (short)((muls(b, sine(angle)) + 16384) >> 15);
        }
        if (pie) {
            slow_area(p, count, inside, pattern, mode, color, edge);
        } else {
            closed = count > 2 && p[2 * count - 2] == p[0] && p[2 * count - 1] == p[1];
            for (u16 i = 0; i + 1 < count; i++)
                at = slow_line(p + 2 * i, type == 7 ? dashes : types[type - 1], at, mode, color,
                               mode == 3 && (i + 2 < count || closed));
        }
        if (!same())
            return 0;
    }
    return 1;
}

/* n / by to the nearest, for by > 0 */
static short nearest(long n, u16 by)
{
    u32 part = (n < 0 ? -n : n) + (by >> 1);

    __asm__("divu.w %1,%0" : "+d"(part) : "d"(by));
    return n < 0 ? -(short)part : (short)part;
}

/* The rows a circle of that many columns has, and the columns for rows */
static u16 rows_for(u16 columns)
{
    static const u16 width[] = { 338, 169, 372 };

    return nearest(mulu(columns, width[rez]), 372);
}

static u16 columns_for(u16 rows)
{
    static const u16 width[] = { 338, 169, 372 };

    return nearest(mulu(rows, 372), width[rez]);
}

/* The way a wide line goes, as the ROM works it out: from numbers below 128, with pixels
   that are 10 by 11, 5 by 11 or 1 by 1 */
struct way { short x, y; u16 length, down; };

static int way_of(const short *p, struct way *w)
{
    static const short across[] = { 10, 5, 1 }, high[] = { 11, 11, 1 };
    short dx = p[2] - p[0], dy = p[3] - p[1];
    u32 square;
    u16 root = 0;

    while (dx >= 128 || dx <= -128 || dy >= 128 || dy <= -128) {
        dx >>= 1;
        dy >>= 1;
    }
    w->x = dx * across[rez];
    w->y = dy * high[rez];
    square = muls(w->x, w->x) + muls(w->y, w->y);
    if (!square)
        return 0;
    while (mulu(root + 1, root + 1) <= square)
        root++;
    w->length = root;
    w->down = mulu(root, high[rez]);
    return 1;
}

/* `far` pixels, counted across, the way vx vy */
static void go(const struct way *w, short vx, short vy, short far, short *x, short *y)
{
    static const short across[] = { 10, 5, 1 };

    *x = nearest(muls(vx, far), w->length);
    *y = nearest(muls(vy * across[rez], far), w->down);
}

static void slow_dot(short x, short y, u16 half, u16 mode, u16 color)
{
    struct round r;

    r.xl = r.xr = x;
    r.yt = r.yb = y;
    slow_round(&r, half, rows_for(half), 0, 1, 0, mode, color, 1);
}

static void slow_arrow(const short *from_to, u16 width, u16 mode, u16 color)
{
    struct way w;
    short p[6], ax, ay, bx, by;

    if (!way_of(from_to, &w))
        return;
    go(&w, w.x, w.y, 4 * width + 4, &ax, &ay);
    go(&w, -w.y, w.x, width + 2, &bx, &by);
    p[0] = from_to[2];
    p[1] = from_to[3];
    p[2] = from_to[2] - ax + bx;
    p[3] = from_to[3] - ay + by;
    p[4] = from_to[2] - ax - bx;
    p[5] = from_to[3] - ay - by;
    slow_area(p, 3, 1, 0, mode, color, 1);
}

/* v_pline with vsl_width and vsl_ends: filled areas, circles where parts meet, and ends */
static int wides(u16 cases)
{
    static const u16 types[] = { 0xFFFF, 0xFFF0, 0xC0C0, 0xFF18, 0xFF00, 0xF191 };

    for (u16 n = 0; n < cases; n++) {
        u16 count = 2 + below(3), type = 1 + below(7), color = below(20), mode = 1 + below(4), dashes = rnd(), at = 0;
        static const u16 edges[] = { 129, 128, 200, 0, 126, 2, 127 };
        u16 asked = n % 5 == 0 ? 1 : n % 5 == 1 ? edges[(n / 5) % 7] : n % 5 == 2 ? 1 + below(130) : 2 + below(20), width, half, first = below(4), last = below(4);
        short p[8];
        int closed;

        random_clip();
        width = asked < 1 ? 1 : asked > 127 ? 127 : ((asked - 1) & ~1) + 1;
        half = width >> 1;
        ptsin[0] = asked;
        ptsin[1] = 0;
        vdi(16, 1, 0);
        if (ptsout[0] != (short)width)
            return 0;
        intin[0] = first;
        intin[1] = last;
        vdi(108, 0, 2);
        vdi(35, 0, 0);
        first = first > 2 ? 0 : first;
        last = last > 2 ? 0 : last;
        if (ptsout[0] != (short)width || intout[3] != (short)first || intout[4] != (short)last)
            return 0;
        vdi1(113, dashes);
        vdi1(15, type);
        vdi1(17, color);
        vdi1(32, mode);
        for (u16 i = 0; i < count; i++) {
            p[2 * i] = around(screen_w[rez]);
            p[2 * i + 1] = around(screen_h[rez]);
        }
        switch (n % 9) {                    /* the special ones */
        case 1: p[3] = p[1]; break;
        case 2: p[2] = p[0]; break;
        case 3: p[2] = p[0]; p[3] = p[1]; break;                    /* no way to go */
        case 4: p[2] = p[0] + (short)below(12) - 6; p[3] = p[1] + (short)below(12) - 6; break;     /* shorter than an arrow */
        case 5: p[2 * count - 2] = p[2 * count - 4]; p[2 * count - 1] = p[2 * count - 3]; break;
        case 6: p[2] = p[0] + 300; p[3] = p[1] + 7; break;
        }
        for (u16 i = 0; i < 2 * count; i++)
            ptsin[i] = p[i];
        vdi1(23, n & 3);                    /* a wide line is a filled area, and leaves these alone */
        vdi1(25, n >> 2 & 1);
        vdi1(104, n >> 3 & 1);
        start_from_noise();
        vdi(6, count, 0);
        color = color_of(color);
        vdi(37, 0, 0);
        if (intout[0] != (short)(n & 3) || intout[1] != (short)(n >> 2 & 1) || intout[4] != (short)(n >> 3 & 1))
            return 0;
        for (u16 i = 0; i < 2 * count; i++)
            ptsin[i] = p[i];

        if (width == 1) {
            closed = count > 2 && p[2 * count - 2] == p[0] && p[2 * count - 1] == p[1];
            for (u16 i = 0; i + 1 < count; i++)
                at = slow_line(p + 2 * i, type == 7 ? dashes : types[type - 1], at, mode, color,
                               mode == 3 && (i + 2 < count || closed));
        } else {
            for (u16 i = 0; i + 1 < count; i++) {
                short part[4] = { p[2 * i], p[2 * i + 1], p[2 * i + 2], p[2 * i + 3] }, q[8], x, y, left;
                struct way w;

                if (i)
                    slow_dot(part[0], part[1], half, mode, color);
                if (!way_of(part, &w))
                    continue;
                if (i == 0 && first == 1) {
                    go(&w, w.x, w.y, 4 * width + 4, &x, &y);
                    part[0] += x;
                    part[1] += y;
                }
                if (i + 2 == count && last == 1) {
                    go(&w, w.x, w.y, 4 * width + 4, &x, &y);
                    part[2] -= x;
                    part[3] -= y;
                }
                if ((w.x < 0 ? -w.x : w.x) >= (w.y < 0 ? -w.y : w.y))
                    left = part[2] - part[0], x = w.x;
                else
                    left = part[3] - part[1], x = w.y;
                if (!left || (left ^ x) < 0 || !way_of(part, &w))
                    continue;               /* the arrows have taken all of it */
                go(&w, -w.y, w.x, half, &x, &y);
                q[0] = part[0] + x; q[1] = part[1] + y;
                q[2] = part[2] + x; q[3] = part[3] + y;
                q[4] = part[2] - x; q[5] = part[3] - y;
                q[6] = part[0] - x; q[7] = part[1] - y;
                slow_area(q, 4, 1, 0, mode, color, 1);
            }
        }
        for (u16 end = 0; end < 2; end++) {
            u16 kind = end ? last : first, i = end ? count - 2 : 0;
            short to[4] = { p[2 * i], p[2 * i + 1], p[2 * i + 2], p[2 * i + 3] };

            if (!end) {
                to[0] = p[2]; to[1] = p[3]; to[2] = p[0]; to[3] = p[1];
            }
            if (kind == 1)
                slow_arrow(to, width, mode, color);
            else if (kind == 2 && half)
                slow_dot(to[2], to[3], half, mode, color);
        }
        if (!same())
            return 0;
    }
    ptsin[0] = ptsin[1] = 0;                /* what is filled afterwards has the color of fills */
    ptsin[2] = screen_w[rez] - 1;
    ptsin[3] = screen_h[rez] - 1;
    intin[0] = 1;
    vdi(129, 2, 1);
    vdi1(32, 1);
    vdi1(23, 1);
    vdi1(25, 0);
    vdi1(17, 1);
    ptsin[0] = 5;
    ptsin[1] = 0;
    vdi(16, 1, 0);
    ptsin[0] = 50; ptsin[1] = 50; ptsin[2] = 90; ptsin[3] = 60;
    vdi(6, 2, 0);
    ptsin[0] = ptsin[1] = 2; ptsin[2] = ptsin[3] = 3;
    vdi(114, 2, 0);
    ptsin[0] = ptsin[1] = 2;
    vdi(105, 1, 0);
    if (intout[0] || intout[1])
        return 0;
    ptsin[0] = 70; ptsin[1] = 55;           /* and the line is there */
    vdi(105, 1, 0);
    if (intout[1] != 1)
        return 0;
    ptsin[0] = 1;                           /* as it was */
    vdi(16, 1, 0);
    intin[0] = intin[1] = 0;
    vdi(108, 0, 2);
    return 1;
}

/* v_pmarker and what sets it up */
static int markers(u16 cases)
{
    static const signed char shapes[6][18] = {
        { 0, 0, 0, 0, 0, 99 },
        { 0, -4, 0, 4, 0, 0, -4, 0, 4, 99 },
        { 0, -4, 0, 4, 0, 0, -4, 0, 4, -3, -3, 3, 3, -3, 3, 3, -3, 99 },
        { 1, -4, -4, 4, -4, 4, -4, 4, 4, 4, 4, -4, 4, -4, 4, -4, -4, 99 },
        { 0, -4, -4, 4, 4, -4, 4, 4, -4, 99 },
        { 1, 0, -4, 4, 0, 4, 0, 0, 4, 0, 4, -4, 0, -4, 0, 0, -4, 99 },
    };

    for (u16 n = 0; n < cases; n++) {
        u16 count = 1 + below(4), type = n % 8 == 7 ? 7 + below(3) : 1 + n % 6, color = below(20), mode = 1 + below(4);
        short asked = n % 5 == 0 ? 11 : n % 5 == 1 ? 150 + (short)below(100) : (short)below(70) - 4, rows, columns, p[8];

        random_clip();
        if (vdi1(18, type) != (short)(type > 6 ? 3 : type))
            return 0;
        type = type > 6 ? 3 : type;
        rows = ((asked < 1 ? 1 : asked > 199 ? 199 : asked) - 1) >> 1;
        columns = columns_for(rows);
        ptsin[0] = 0;
        ptsin[1] = asked;
        vdi(19, 1, 0);
        if (ptsout[0] != 2 * columns + 1 || ptsout[1] != 2 * rows + 1)
            return 0;
        vdi1(20, color);
        vdi1(32, mode);
        vdi(36, 0, 0);
        if (intout[0] != (short)type || intout[1] != (short)(color < (16 >> (rez * 2 + (rez == 2 ? -1 : 0))) ? color : 1) || intout[2] != (short)mode ||
            ptsout[0] != 2 * columns + 1 || ptsout[1] != 2 * rows + 1)
            return 0;
        for (u16 i = 0; i < 2 * count; i += 2) {
            p[i] = ptsin[i] = around(screen_w[rez]);
            p[i + 1] = ptsin[i + 1] = around(screen_h[rez]);
        }
        start_from_noise();
        vdi(7, count, 0);
        color = color_of(color);
        for (u16 i = 0; i < count; i++)
            for (const signed char *s = shapes[type - 1] + 1; *s != 99; s += 4) {
                short side[4];

                for (u16 k = 0; k < 4; k++) {
                    short far = s[k] < 0 ? -s[k] : s[k], pixels = (mulu(far, k & 1 ? rows : columns) + 2) >> 2;

                    side[k] = p[2 * i + (k & 1)] + (s[k] < 0 ? -pixels : pixels);
                }
                slow_line(side, 0xFFFF, 0, mode, color, mode == 3 && shapes[type - 1][0]);
            }
        if (!same())
            return 0;
    }
    return 1;
}

/* Two maps of the screen with a bit for each pixel, above the pictures: what may be filled,
   and what is */
#define MAY WORK_A
#define IN  WORK_B

static int bit_of(u32 map, short x, short y)
{
    return ((const u8 *)map)[times(y, 80) + (x >> 3)] >> (7 - (x & 7)) & 1;
}

static void set_bit(u32 map, short x, short y)
{
    ((u8 *)map)[times(y, 80) + (x >> 3)] |= 0x80 >> (x & 7);
}

/* A pixel of both pictures */
static void both(short x, short y, u16 color)
{
    u16 bit = 0x8000 >> (x & 15), *a = word_at(DRAWN, x, y), *b = word_at(EXPECTED, x, y);

    for (u16 p = 0; p < planes; p++)
        if (color >> p & 1) {
            a[p] |= bit;
            b[p] |= bit;
        } else {
            a[p] &= ~bit;
            b[p] &= ~bit;
        }
}

static u16 color_at(short x, short y)
{
    u16 bit = 0x8000 >> (x & 15), *w = word_at(EXPECTED, x, y), color = 0;

    for (u16 p = 0; p < planes; p++)
        if (w[p] & bit)
            color |= 1 << p;
    return color;
}

/* v_contourfill as the model sees it: the pixels that may be filled are marked, then the
   ones that touch a filled one join it, down the screen and up again, until none does. */
static void slow_contour(short sx, short sy, short edge, u16 inside, const u16 *pattern, u16 mode, u16 color)
{
    u16 target;
    int changed;

    if (sx < clip[0] || sy < clip[1] || sx > clip[2] || sy > clip[3])
        return;
    target = edge < 0 ? color_at(sx, sy) : color_of(edge);
    for (short y = clip[1]; y <= clip[3]; y++) {
        for (u16 i = 0; i < 80; i++)
            ((u8 *)MAY)[times(y, 80) + i] = ((u8 *)IN)[times(y, 80) + i] = 0;
        for (short x = clip[0]; x <= clip[2]; x++)
            if ((color_at(x, y) == target) == (edge < 0))
                set_bit(MAY, x, y);
    }
    if (!bit_of(MAY, sx, sy))
        return;
    set_bit(IN, sx, sy);
    do {
        changed = 0;
        for (short y = clip[1]; y <= clip[3]; y++)
            for (short x = clip[0]; x <= clip[2]; x++)
                if (bit_of(MAY, x, y) && !bit_of(IN, x, y) &&
                    ((x > clip[0] && bit_of(IN, x - 1, y)) || (y > clip[1] && bit_of(IN, x, y - 1)))) {
                    set_bit(IN, x, y);
                    changed = 1;
                }
        for (short y = clip[3]; y >= clip[1]; y--)
            for (short x = clip[2]; x >= clip[0]; x--)
                if (bit_of(MAY, x, y) && !bit_of(IN, x, y) &&
                    ((x < clip[2] && bit_of(IN, x + 1, y)) || (y < clip[3] && bit_of(IN, x, y + 1)))) {
                    set_bit(IN, x, y);
                    changed = 1;
                }
    } while (changed);
    for (short y = clip[1]; y <= clip[3]; y++)
        for (short x = clip[0]; x <= clip[2]; x++)
            if (bit_of(IN, x, y))
                pixel(x, y, inside == 1 || (inside > 1 && pattern[y & 15] >> (15 - (x & 15)) & 1), mode, color, 0);
}

static void clip_to(short x1, short y1, short x2, short y2)
{
    corners(x1, y1, x2, y2);
    clip[0] = x1; clip[1] = y1; clip[2] = x2; clip[3] = y2;
    intin[0] = 1;
    vdi(129, 2, 1);
}

static void contour(short x, short y, short edge)
{
    ptsin[0] = x;
    ptsin[1] = y;
    intin[0] = edge;
    vdi(103, 1, 1);
}

/* v_contourfill: in noise, in rooms with walls, in a comb that has more teeth than there
   is room for seeds, and among scattered pixels */
static int contours(u16 cases)
{
    extern const u16 patterns[24][16], hatches[12][16];
    u16 user[16], pens = rez == 0 ? 16 : rez == 1 ? 4 : 2, large = rez == 0 ? 200 : 100;
    long room = Malloc(34000L), all;
    int ok;

    Mfree(room);
    if (room <= 0 || room + 34000L > (long)DRAWN)
        return 0;                           /* the mask would be where the pictures are */

    for (u16 n = 0; n < cases; n++) {
        u16 inside = n % 5, style = 1 + below(inside == 3 ? 12 : 24), color = below(20), mode = 1 + below(4);
        u16 scene = ((n >> 3) + n) & 3, pa = below(pens), pb = (u16)(pa + 1 + below(pens - 1)) % pens;
        u16 a = color_of(pa), b = color_of(pb), w = 8 + below(120), h = 4 + below(70);
        short x1 = below(screen_w[rez] - w), y1 = below(screen_h[rez] - h), x2 = x1 + w - 1, y2 = y1 + h - 1;
        short sx, sy, edge, middle;

        if ((n & 7) == 7) {                 /* as wide as the screen, and once too large for the 8 KB */
            x1 = 0;
            x2 = screen_w[rez] - 1;
            y1 = n == 15 ? 0 : below(screen_h[rez] - 24);
            y2 = y1 + (n == 15 ? large : 8 + below(16)) - 1;
        }
        clip_to(x1, y1, x2, y2);
        middle = y1 + ((y2 - y1) >> 1);
        start_from_noise();
        if (scene)
            for (short y = y1; y <= y2; y++)
                for (short x = x1; x <= x2; x++)
                    both(x, y, scene == 1 ? a : scene == 2 ? (y == middle || !((x - x1) & 1) ? a : b) : rnd() & 3 ? a : b);
        if (scene == 1) {
            for (u16 i = 0; i < 5; i++) {   /* walls */
                short l = x1 + below(x2 - x1), t = y1 + below(y2 - y1), r = l + below(x2 - l + 1), u = t + below(y2 - t + 1);

                for (short x = l; x <= r; x++) {
                    both(x, t, b);
                    both(x, u, b);
                }
                for (short y = t; y <= u; y++) {
                    both(l, y, b);
                    both(r, y, b);
                }
            }
            for (u16 i = 0; i < 30; i++)
                both(x1 + below(x2 - x1 + 1), y1 + below(y2 - y1 + 1), color_of(below(pens)));
        }
        sx = x1 + below(x2 - x1 + 1);
        sy = scene == 2 ? middle : y1 + below(y2 - y1 + 1);
        if (n % 6 == 5)                     /* not in the clipping rectangle, on each side: nothing */
            switch (n / 6 & 3) {
            case 0: sx = x1 - 1; break;
            case 1: sx = x2 + 1; break;
            case 2: sy = y1 - 1; break;
            case 3: sy = y2 + 1; break;
            }
        edge = n & 4 ? -1 : scene ? pb : below(pens + 2);

        for (u16 i = 0; i < 16; i++)
            user[i] = intin[i] = rnd();
        vdi(112, 0, 16);
        vdi1(23, inside);
        vdi1(24, style);
        vdi1(25, color);
        vdi1(32, mode);
        vdi1(104, rnd() & 1);
        contour(sx, sy, edge);
        slow_contour(sx, sy, edge, inside, inside == 2 ? patterns[style - 1] : inside == 3 ? hatches[style - 1] : user,
                     mode, color_of(color));
        if (!same())
            return 0;
    }

    /* Stairs at the right edge of the screen: every row ends with 16 pixels that may be
       filled, begins somewhere else than the row above it, and is reached only from there. */
    clip_to(0, 20, screen_w[rez] - 1, 31);
    start_from_noise();
    for (short y = 20; y < 32; y++)
        for (short x = 0; x < (short)screen_w[rez]; x++)
            both(x, y, x < (short)screen_w[rez] - 20 - 10 * (y - 20) ? color_of(1) : 0);
    vdi1(23, 1);
    vdi1(25, 1);
    vdi1(32, 3);
    contour(screen_w[rez] - 5, 20, 1);
    slow_contour(screen_w[rez] - 5, 20, 1, 1, 0, 3, color_of(1));
    if (!same())
        return 0;

    /* A program that has all the memory: a small rectangle is still filled, a large one is not */
    all = Malloc(-1L);
    room = Malloc(all);
    vdi1(23, 1);
    vdi1(25, 1);
    vdi1(32, 3);
    clip_to(0, 0, screen_w[rez] - 1, large - 1);
    start_from_noise();
    contour(10, 10, -1);
    ok = same();
    clip_to(30, 20, 120, 70);
    contour(40, 30, 0);
    slow_contour(40, 30, 0, 1, 0, 3, color_of(1));
    ok &= same();
    Mfree(room);
    clip_to(0, 0, screen_w[rez] - 1, large - 1);
    contour(10, 10, 0);                     /* and with memory, the large one too */
    slow_contour(10, 10, 0, 1, 0, 3, color_of(1));
    return ok && same();
}

/* a / b rounded down, and what is left over, which is not below 0; for b > 0 */
static short shared(short a, short b, short *left)
{
    long wide_one = a;

    __asm__("divs.w %1,%0" : "+d"(wide_one) : "d"(b));
    *left = wide_one >> 16;
    if (*left < 0) {
        *left += b;
        return (short)wide_one - 1;
    }
    return (short)wide_one;
}

/* The picture of a text, a byte for each pixel, 1024 in a row; and one more to outline it */
#define CELLS WORK_A
#define RINGS WORK_B

static u8 *cell(u32 map, short u, short v)
{
    return (u8 *)map + ((u32)(u16)v << 10) + u;
}

/* Text in the three fonts, with effects, in four directions, and spread out */
static int styled(u16 cases)
{
    extern const u8 font6x6[];
    static const u8 tops[3] = { 4, 6, 13 }, rows[3] = { 6, 8, 16 }, columns[3] = { 6, 8, 8 };
    static const u8 up[3][6] = { { 4, 1, 0, 5, 5, 0 }, { 6, 2, 0, 7, 7, 0 }, { 13, 5, 2, 15, 15, 0 } };
    short letters[130];

    for (u16 n = 0; n < cases; n++) {
        u16 f = n % 3, fx = n % 17 == 16 ? 12 | (rnd() & 3) : n % 4 == 0 ? 0 : n % 7 == 3 ? 1 << (n % 5) : rnd() & 31, turn = n % 5 < 2 ? 0 : below(4);
        u16 spread = (n & 3) == 3 || n % 9 == 8 || n % 13 == 12, count = n % 17 == 16 ? 1 : n % 6 != 5 ? 1 + below(24) : fx & 1 ? 112 + below(17) : 1 + below(110), color = below(20), mode = 1 + below(4);
        u16 h = below(3), v = below(6), by_words = n % 13 == 12 ? 0 : rnd() & 1, by_letters = n % 9 == 8 || n % 13 == 12 || (rnd() & 1);
        u16 adv = columns[f] + (fx & 1), ch = rows[f], out = fx >> 4 & 1, lean = fx & 4 ? (ch - 1) >> 1 : 0, length, wide, high;
        short x = around(screen_w[rez]), y = around(screen_h[rez]), to = n % 13 == 12 && count > 1 ? adv + below(count - 1) : n % 9 == 8 ? 970 + below(60) : 1 + below(300);
        short more = 0, first = 0, how = 0, at = 0, angle = turn * 900 + (short)below(900) - 450, du, dv;
        const u8 *font = f == 0 ? font6x6 : f == 1 ? font8x8 : font8x16;

        random_clip();
        if (n & 1) {
            if (vdi1(107, 8 + f + (f == 2 ? below(9) : 0)) != (short)(8 + f))
                return 0;
        } else {
            ptsin[0] = 0;
            ptsin[1] = tops[f] + (f == 0 ? 1 : f == 1 ? below(7) : below(30));
            vdi(12, 1, 0);
        }
        if (ptsout[0] != columns[f] - 1 || ptsout[1] != tops[f] || ptsout[2] != columns[f] || ptsout[3] != ch)
            return 0;
        if (vdi1(106, fx | (rnd() & 0xFFE0)) != (short)fx || vdi1(13, n % 11 == 10 ? angle + 3600 : angle) != (short)(turn * 900))
            return 0;
        vdi1(22, color);
        vdi1(32, mode);
        intin[0] = h;
        intin[1] = v;
        vdi(39, 0, 2);
        vdi(38, 0, 0);
        if (intout[2] != (short)(turn * 900) || ptsout[2] != columns[f] || ptsout[3] != ch)
            return 0;
        for (u16 i = 0; i < count; i++)
            letters[i] = n % 5 == 4 ? rnd() : below(4) ? 32 + below(96) : 32;
        for (u16 i = 0; i < count; i++)
            intin[i] = letters[i];
        vdi(116, 0, count);                 /* vqt_extent */
        wide = times(count, adv) + lean + 2 * out;
        high = ch + 2 * out;
        {
            static const u8 corner[4][8] = { { 0, 0, 1, 0, 1, 2, 0, 2 }, { 2, 0, 2, 1, 0, 1, 0, 0 },
                                             { 1, 2, 0, 2, 0, 0, 1, 0 }, { 0, 1, 0, 0, 2, 0, 2, 1 } };

            for (u16 i = 0; i < 8; i++)
                if (ptsout[i] != (short)(corner[turn][i] == 0 ? 0 : corner[turn][i] == 1 ? wide : high))
                    return 0;
        }

        start_from_noise();
        if (spread) {
            intin[0] = by_words;
            intin[1] = by_letters;
            for (u16 i = 0; i < count; i++)
                intin[2 + i] = letters[i];
            ptsin[0] = x;
            ptsin[1] = y;
            ptsin[2] = to;
            ptsin[3] = 0;
            contrl[5] = 10;
            vdi(11, 2, count + 2);          /* v_justified */
        } else {
            ptsin[0] = x;
            ptsin[1] = y;
            vdi(8, 1, count);
        }

        /* The model */
        if (count > (u16)nearest(1000 - (adv >> 1), adv))       /* 1000 / adv, rounded down */
            count = nearest(1000 - (adv >> 1), adv);
        length = times(count, adv);
        if (spread && to <= 1000) {
            short places = 0;

            if (by_words)
                for (u16 i = 0; i < count; i++)
                    places += letters[i] == 32;
            how = places ? 1 : 0;
            if (!how && by_letters && count > 1) {
                places = count - 1;
                how = 2;
            }
            if (how) {
                more = shared(to - (short)length, places, &first);
                if ((short)adv + more < (how == 2))
                    how = more = first = 0;
                else
                    length = to;
            }
        }
        wide = length + lean + 2 * out;
        for (u16 r = 0; r < high; r++)
            for (u16 c = 0; c < wide; c++)
                *cell(CELLS, c, r) = 0;
        for (u16 i = 0; i < count; i++) {
            u16 c = letters[i];
            const u8 *glyph = font + times(c >= 32 && c < 128 ? c - 32 : 0, ch);

            for (u16 r = 0; r < ch; r++)
                for (u16 k = 0; k < 9; k++) {
                    int on = k < 8 && glyph[r] >> (7 - k) & 1;

                    if ((fx & 1) && k > 0 && glyph[r] >> (8 - k) & 1)
                        on = 1;
                    if ((fx & 2) && ((at + k + r) & 1))
                        on = 0;
                    if (on)
                        *cell(CELLS, out + at + k + (fx & 4 ? (ch - 1 - r) >> 1 : 0), out + r) = 1;
                }
            at += adv;
            if (how == 2 || (how == 1 && letters[i] == 32)) {
                at += more;
                if (first) {
                    first--;
                    at++;
                }
            }
        }
        if (fx & 8)
            for (u16 c = 0; c < length; c++)
                *cell(CELLS, out + c, out + ch - 1) = 1;
        if (out) {
            for (short r = 0; r < (short)high; r++)
                for (short c = 0; c < (short)wide; c++) {
                    int near = 0;

                    for (short j = -1; j <= 1; j++)
                        for (short i = -1; i <= 1; i++)
                            if (r + j >= 0 && r + j < (short)high && c + i >= 0 && c + i < (short)wide)
                                near |= *cell(CELLS, c + i, r + j);
                    *cell(RINGS, c, r) = near && !*cell(CELLS, c, r);
                }
            for (u16 r = 0; r < high; r++)
                for (u16 c = 0; c < wide; c++)
                    *cell(CELLS, c, r) = *cell(RINGS, c, r);
        }
        du = -(short)(out + (h == 0 ? 0 : h == 1 ? length >> 1 : length));
        dv = -(short)(up[f][v] + out);
        color = color_of(color);
        for (short r = 0; r < (short)high; r++)
            for (short c = 0; c < (short)wide; c++) {
                short a = du + c, b = dv + r;

                pixel(turn == 0 ? x + a : turn == 1 ? x + b : turn == 2 ? x - a : x - b,
                      turn == 0 ? y + b : turn == 1 ? y - a : turn == 2 ? y - b : y + a,
                      *cell(CELLS, c, r), mode, color, 0);
            }
        if (!same())
            return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------- mouse --- */

/* As if the controller had sent it: 1 = right button, 2 = left */
static void packet(u16 buttons, short dx, short dy)
{
#ifndef PROGRAM
    keyboard_byte(0xF8 | buttons);
    keyboard_byte(dx & 255);
    keyboard_byte(dy & 255);
#else
    /* A program hands it to the vector Kbdvbase gives out, as the interrupt would. */
    static u8 bytes[4];
    u32 vector = *(u32 *)(Kbdvbase() + 16);

    bytes[0] = 0xF8 | buttons;
    bytes[1] = dx;
    bytes[2] = dy;
    register u8 *a0 __asm__("a0") = bytes;
    register u32 a1 __asm__("a1") = vector;

    __asm__ volatile("movem.l d2-d7/a2-a6,-(sp)\n\tmove.w sr,-(sp)\n\tori.w #0x0700,sr\n\t"
                     "move.l a0,-(sp)\n\tjsr (a1)\n\taddq.l #4,sp\n\t"
                     "move.w (sp)+,sr\n\tmovem.l (sp)+,d2-d7/a2-a6"
                     : "+a"(a0), "+a"(a1) : : "d0", "d1", "cc", "memory");
#endif
}

static void frames(u16 n)
{
    volatile u32 *count = &REG32(0x466);
    u32 end = *count + n;

    while (*count < end)
        ;
}

/* The noise with a pointer on it */
static void expect_pointer(const short *form, short x, short y, int visible)
{
    const u32 *from = (const u32 *)NOISE;

    for (u16 i = 0; i < 8000; i++)
        ((u32 *)EXPECTED)[i] = from[i];
    for (u16 row = 0; visible && row < 16; row++)
        for (u16 col = 0; col < 16; col++) {
            u16 bit = 0x8000 >> col;
            int data = (form[21 + row] & bit) != 0;

            if (data || form[5 + row] & bit)
                pixel(x - form[0] + col, y - form[1] + row, 1, 1, color_of(data ? form[4] : form[3]), 0);
        }
}

static int pointer(void)
{
    short form[37], x, y;

    vdi1(129, 0);
    clip[0] = clip[1] = 0;
    clip[2] = screen_w[rez] - 1;
    clip[3] = screen_h[rez] - 1;
    vdi(124, 0, 0);
    x = ptsout[0];
    y = ptsout[1];
#ifndef PROGRAM
    if (x != clip[2] >> 1 || y != clip[3] >> 1 || intout[0])    /* as the system starts */
        return 0;
#else
    vdi1(122, 0);                           /* whatever was before: hidden once */
    vdi(123, 0, 0);
#endif
    for (u16 n = 0; n < 60; n++) {
        u16 hides = 1 + (n & 1);

        if (n % 6 == 0) {                   /* another shape, half of them black on white */
            for (u16 i = 0; i < 37; i++)
                form[i] = rnd();
            form[0] = below(16);
            form[1] = below(16);
            form[2] = 1;
            form[3] = n % 12 ? below(16) : 0;
            form[4] = n % 12 ? below(16) : 1;
            if (n == 6) {                   /* black on white in planes 0 and 1 only */
                form[3] = 12;
                form[4] = 6;
            }
            for (u16 i = 0; i < 37; i++)
                intin[i] = form[i];
            vdi(111, 0, 37);
        }
        start_from_noise();
        for (u16 i = 1; i < hides; i++)
            vdi(123, 0, 0);
        for (u16 i = 1; i < hides; i++)
            vdi1(122, 1);
        expect_pointer(form, x, y, 0);
        if (!same())                        /* still hidden once */
            return 0;
        vdi1(122, n & 2 ? 0 : 1);
        for (u16 step = 0; step < 3; step++) {
            short dx = (short)below(255) - 127, dy = (short)below(255) - 127;

            expect_pointer(form, x, y, 1);
            if (!same())
                return 0;
            packet(0, dx, dy);
            x = lower(higher(x + dx, 0), clip[2]);
            y = lower(higher(y + dy, 0), clip[3]);
            frames(2);
        }
        vdi(124, 0, 0);
        if (ptsout[0] != x || ptsout[1] != y)
            return 0;
        vdi(123, 0, 0);
        expect_pointer(form, x, y, 0);
        if (!same())
            return 0;
    }
    return 1;
}

/* The three vectors.  The motion one sends the pointer to column 40. */
extern void button_hook(void), motion_hook(void), cursor_hook(void);
extern volatile u16 hook_buttons, hook_x, hook_y, hook_draws;
__asm__(".text\n.globl button_hook,motion_hook,cursor_hook\nbutton_hook: move.w d0,hook_buttons\n\trts\n"
        "motion_hook: move.w d0,hook_x\n\tmoveq #40,d0\n\trts\n"
        "cursor_hook: move.w d1,hook_y\n\taddq.w #1,hook_draws\n\trts\n"
        ".comm hook_buttons,2\n.comm hook_x,2\n.comm hook_y,2\n.comm hook_draws,2\n");

static u32 hook(u16 opcode, u32 address)
{
    contrl[7] = address >> 16;
    contrl[8] = address;
    vdi(opcode, 0, 0);
    return (u32)(u16)contrl[9] << 16 | (u16)contrl[10];
}

static int hooks(void)
{
    u32 b, m, c, t = REG32(0x400);
    short x, y;
    int ok;

    vdi(124, 0, 0);
    x = ptsout[0];
    y = ptsout[1];
    b = hook(125, (u32)button_hook);
    m = hook(126, (u32)motion_hook);
    c = hook(127, (u32)cursor_hook);
    hook_draws = 0;
    packet(2, x > 100 ? -3 : 3, 0);
    x += x > 100 ? -3 : 3;
    vdi(124, 0, 0);
    ok = hook_buttons == 1 && hook_x == (u16)x && hook_y == (u16)y && hook_draws == 1 &&
         intout[0] == 1 && ptsout[0] == 40 && ptsout[1] == y && contrl[2] == 1 && contrl[4] == 1;
    packet(1, 0, 0);
    vdi(124, 0, 0);
    ok &= intout[0] == 2 && hook_draws == 1;
    packet(0, 0, 0);
    ok &= hook(125, b) == (u32)button_hook && hook(126, m) == (u32)motion_hook && hook(127, c) == (u32)cursor_hook;
    ok &= hook(118, (u32)button_hook) == t && intout[0] == 20 && hook(118, t) == (u32)button_hook;
    return ok;
}

/* One plane, or as many as the screen, in memory */
#define stored ((u16 *)WORK_A)
#define before ((u16 *)(WORK_A + 0x1000))       /* as it was */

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
static u16 passed[15];
static void draw_all(short handle)
{
    contrl[6] = handle;
    passed[0] += rectangles(114, 100);
    passed[1] += rectangles(11, 100);
    passed[2] += texts(80);
    passed[6] += lines(330);
    passed[8] += areas(70);
    passed[9] += rounds(60);
    passed[10] += arcs(60);
    passed[11] += wides(70);
    passed[12] += markers(50);
    passed[13] += contours(32);
    passed[14] += styled(90);
    passed[7] += pointer();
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
#ifdef PROGRAM
    u16 colors[16];
#endif

#ifndef PROGRAM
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
#define ALL 3
#else
    /* a program draws on the screen, in the resolution it was started in */
    rez = shift;
    planes = 4 >> rez;
    first = open_vdi(100);
    draw_all(first);
    vdi(101, 0, 0);
    for (u16 i = 0; i < 16; i++)
        colors[i] = (*(volatile u16 *)(0xFFFF8240UL + 2 * i));
#define ALL 1
#endif
    check("vr_recfl", passed[0] == ALL);
    check("v_bar", passed[1] == ALL);
    check("v_gtext", passed[2] == ALL);
    check("v_pline", passed[6] == ALL);
    check("v_fillarea", passed[8] == ALL);
    check("v_circle v_ellipse v_rbox v_rfbox v_get_pixel", passed[9] == ALL);
    check("v_arc v_pieslice v_ellarc v_ellpie", passed[10] == ALL);
    check("vsl_width vsl_ends, wide lines", passed[11] == ALL);
    check("v_pmarker vsm_type _height _color vqm_attributes", passed[12] == ALL);
    check("v_contourfill", passed[13] == ALL);
    check("text: sizes, effects, directions, v_justified", passed[14] == ALL);
    check("mouse pointer", passed[7] == ALL);
    check("vro_cpyfm", passed[3] == ALL);
    check("vrt_cpyfm", passed[4] == ALL);
    check("v_clrwk", passed[5] == ALL);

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
    check("mouse vectors", hooks());
    vdi(128, 0, 0);
    check("vq_key_s", intout[0] == 0 && contrl[4] == 1);
    vdi1(102, 1);
    check("vq_extnd", intout[4] == (short)planes && intout[19] == 0 && ptsout[2] == (short)screen_w[rez] - 1);
    ptsin[0] = 0;
    ptsin[1] = rez == 2 ? 13 : 6;
    vdi(12, 1, 0);
    ok = contrl[2] == 2 && ptsout[2] == 8 && ptsout[3] == (rez == 2 ? 16 : 8);
    vdi(116, 0, 5);
    check("text sizes", ok && ptsout[4] == 40 && ptsout[5] == ptsout[7] && ptsout[5] == (rez == 2 ? 16 : 8));

    ok = vdi1(13, 900) == 900 && vdi1(13, 1340) == 900 && vdi1(13, -460) == 2700 && vdi1(13, 0) == 0;
    ok &= vdi1(106, 0x3F) == 31 && vdi1(106, 0) == 0 && vdi1(21, 5) == 1;
    ok &= vdi1(107, 10) == 10 && contrl[2] == 2 && contrl[4] == 1 && ptsout[2] == 8 && ptsout[3] == 16;
    ok &= vdi1(107, 9) == 9 && ptsout[3] == 8 && vdi1(107, 8) == 8 && ptsout[2] == 6 && ptsout[3] == 6;
    ok &= vdi1(107, 3) == 8 && vdi1(107, 99) == 10 && vdi1(107, rez == 2 ? 10 : 9) == (rez == 2 ? 10 : 9);
    check("three fonts, effects, four directions", ok);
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
    intin[0] = 1;
    intin[1] = 2;
    vdi(108, 0, 2);
    vdi1(15, 4);
    vdi1(17, 1);
    ptsin[0] = 7;
    vdi(16, 1, 0);
    ok = ptsout[0] == 7 && contrl[2] == 1;
    vdi(35, 0, 0);
    ok &= intout[0] == 4 && intout[1] == 1 && intout[2] == 3 && intout[3] == 1 && intout[4] == 2 && ptsout[0] == 7;
    check("line attributes", ok && contrl[2] == 1 && contrl[4] == 5 && vdi1(15, 8) == 1);
    ptsin[0] = 1;                           /* thin and plain again */
    vdi(16, 1, 0);
    intin[0] = intin[1] = 0;
    vdi(108, 0, 2);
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
#ifndef PROGRAM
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
#else
    /* the screen workstation belongs to the desktop the program was started from */
    for (u16 i = 0; i < 16; i++)
        (*(volatile u16 *)(0xFFFF8240UL + 2 * i)) = colors[i];
    (void)screen;
#endif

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
#ifndef PROGRAM
    contrl[6] = first;
    unimplemented[0] = 0;
    vdi(200, 0, 0);
    vdi(110, 0, 0);
    check("missing VDI call", unimplemented[0] == 2 && unimplemented[1] == 2 && unimplemented[2] == 110);
#endif
    contrl[6] = first;
    vdi(101, 0, 0);
}
