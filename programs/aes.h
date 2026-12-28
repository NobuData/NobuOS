/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * The AES from C: fill in aes_in and aes_from, then aes(call).  The answers are in
 * aes_out afterwards; the first one is also returned.
 */
#ifndef AES_H
#define AES_H

static short aes_control[5], aes_global[15], aes_in[16], aes_out[8];
static void *aes_from[4], *aes_to[2];

static __attribute__((noinline)) short aes(short call)
{
    static void *const block[6] = { aes_control, aes_global, aes_in, aes_out, aes_from, aes_to };
    register long d0 __asm__("d0") = 200;
    register const void *d1 __asm__("d1") = block;

    aes_control[0] = call;
    aes_control[1] = 16;
    aes_control[2] = 7;
    aes_control[3] = aes_control[4] = 1;
    aes_out[0] = -99;                       /* stays if there is no AES */
    __asm__ volatile("trap #2" : "+d"(d0) : "d"(d1) : "a0", "a1", "d2", "a2", "cc", "memory");
    return aes_out[0];
}

enum { MU_KEYBD = 1, MU_BUTTON = 2, MU_M1 = 4, MU_M2 = 8, MU_MESAG = 0x10, MU_TIMER = 0x20 };

static inline void aes_set(short i, short a, short b, short c, short d, short e)
{
    aes_in[i] = a;
    aes_in[i + 1] = b;
    aes_in[i + 2] = c;
    aes_in[i + 3] = d;
    aes_in[i + 4] = e;
}

/* The shape of the mouse: 0 to 7, or 256 to hide and 257 to show it */
static inline short graf_mouse(short shape)
{
    aes_in[0] = shape;
    aes_from[0] = 0;
    return aes(78);
}

#endif
