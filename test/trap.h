/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - call the operating system the way a compiled program does.
 *
 * sys(trap, "format", args...) in calls.c would hide the stack layout, which
 * is what these tests are about, so each shape is spelled out: w = word,
 * l = long, pushed right to left.
 */
#ifndef TRAP_H
#define TRAP_H

#define CLOBBER "d1", "d2", "a0", "a1", "a2", "cc", "memory"
#define TRAP(n, pushes, size, ...) ({                                        \
    register long _r __asm__("d0");                                          \
    __asm__ volatile(pushes "trap #" #n "\n\tlea " #size "(sp),sp"           \
                     : "=d"(_r) : __VA_ARGS__ : CLOBBER);                    \
    _r; })
#define W(i) "move.w %" #i ",-(sp)\n\t"
#define L(i) "move.l %" #i ",-(sp)\n\t"
#define IW(x) "ig"((short)(x))
#define IL(x) "ig"((long)(x))

#define T_w(n, f)             TRAP(n, W(1), 2, IW(f))
#define T_ww(n, f, a)         TRAP(n, W(2) W(1), 4, IW(f), IW(a))
#define T_wl(n, f, a)         TRAP(n, L(2) W(1), 6, IW(f), IL(a))
#define T_www(n, f, a, b)     TRAP(n, W(3) W(2) W(1), 6, IW(f), IW(a), IW(b))
#define T_wwl(n, f, a, b)     TRAP(n, L(3) W(2) W(1), 8, IW(f), IW(a), IL(b))
#define T_wllw(n, f, a, b, c) TRAP(n, W(4) L(3) L(2) W(1), 12, IW(f), IL(a), IL(b), IW(c))
#define T_wwwwl(n, f, a, b, c, d) \
    TRAP(n, L(5) W(4) W(3) W(2) W(1), 12, IW(f), IW(a), IW(b), IW(c), IL(d))

/* BIOS */
#define Setexc(v, a)          T_wwl(13, 5, v, a)
#define Tickcal()             T_w(13, 6)
#define Drvmap()              T_w(13, 10)
/* XBIOS */
#define Physbase()            T_w(14, 2)
#define Logbase()             T_w(14, 3)
#define Getrez()              ((short)T_w(14, 4))
#define Setscreen(l, p, r)    T_wllw(14, 5, l, p, r)
#define Setpalette(p)         T_wl(14, 6, p)
#define Setcolor(i, c)        ((short)T_www(14, 7, i, c))
#define Mfpint(n, v)          T_wwl(14, 13, n, v)
#define Random()              T_w(14, 17)
#define Jdisint(n)            T_ww(14, 26, n)
#define Jenabint(n)           T_ww(14, 27, n)
#define Giaccess(d, r)        ((unsigned char)T_www(14, 28, d, r))
#define Offgibit(m)           T_ww(14, 29, m)
#define Ongibit(m)            T_ww(14, 30, m)
#define Xbtimer(t, c, d, v)   T_wwwwl(14, 31, t, c, d, v)
#define Vsync()               T_w(14, 37)
#define Supexec(f)            T_wl(14, 38, f)
#define Blitmode(m)           ((short)T_ww(14, 64, m))
/* GEMDOS */
#define Super(p)              T_wl(1, 0x20, p)
#define Cconws(s)             T_wl(1, 9, s)
#define Cconout(c)            T_ww(1, 2, c)
#define Cnecin()              T_w(1, 8)
#define Pterm0()              T_w(1, 0)
#define Ptermres(n, r)        TRAP(1, W(3) L(2) W(1), 8, IW(0x31), IL(n), IW(r))
#define Malloc(n)             T_wl(1, 0x48, n)
#define Mfree(p)              T_wl(1, 0x49, p)
#define Mshrink(p, n)         TRAP(1, L(3) L(2) W(4) W(1), 12, IW(0x4A), IL(p), IL(n), IW(0))
#define Pexec(m, f, c, e)     TRAP(1, L(5) L(4) L(3) W(2) W(1), 16, IW(0x4B), IW(m), IL(f), IL(c), IL(e))
#define Pterm(r)              T_ww(1, 0x4C, r)
#define Cconis()              T_w(1, 11)
#define Crawcin()             T_w(1, 7)
#define Sversion()            ((unsigned short)T_w(1, 0x30))

#endif
