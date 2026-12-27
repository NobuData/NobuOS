/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * The VDI from C: fill in the arrays, then vdi(opcode, points, words).  The
 * answers are in the same arrays afterwards.
 */
#ifndef VDI_H
#define VDI_H

static short contrl[12], intin[132], ptsin[16], intout[132], ptsout[24];

/* A picture in memory; address 0 is the screen. */
struct raster {
    void *address;
    short w, h, words, standard, planes, r1, r2, r3;
};

static __attribute__((noinline)) void vdi(short opcode, short points, short words)
{
    static void *const block[5] = { contrl, intin, ptsin, intout, ptsout };
    register long d0 __asm__("d0") = 115;
    register const void *d1 __asm__("d1") = block;

    contrl[0] = opcode;
    contrl[1] = points;
    contrl[3] = words;
    __asm__ volatile("trap #2" : "+d"(d0) : "d"(d1) : "a0", "a1", "d2", "a2", "cc", "memory");
}

/* A call with one word, for the attributes */
static inline short vdi1(short opcode, short value)
{
    intin[0] = value;
    vdi(opcode, 0, 1);
    return intout[0];
}

/* Set the four coordinates that most calls start with. */
static inline void corners(short x1, short y1, short x2, short y2)
{
    ptsin[0] = x1;
    ptsin[1] = y1;
    ptsin[2] = x2;
    ptsin[3] = y2;
}

static inline void set_raster(short at, const struct raster *r)
{
    contrl[at] = (long)r >> 16;
    contrl[at + 1] = (long)r;
}

/* Open a workstation with plain attributes; 0 if that fails. */
static inline short open_vdi(short opcode)
{
    for (short i = 0; i < 10; i++)
        intin[i] = 1;
    intin[10] = 2;
    vdi(opcode, 0, 11);
    return contrl[6];
}

#endif
