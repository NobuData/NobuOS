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
/* never "g": an operand on the stack would be looked for beside the pushes */
#define IW(x) "id"((short)(x))
#define IL(x) "ir"((long)(x))

#define T_w(n, f)             TRAP(n, W(1), 2, IW(f))
#define T_ww(n, f, a)         TRAP(n, W(2) W(1), 4, IW(f), IW(a))
#define T_wl(n, f, a)         TRAP(n, L(2) W(1), 6, IW(f), IL(a))
#define T_wlw(n, f, a, b)     TRAP(n, W(3) L(2) W(1), 8, IW(f), IL(a), IW(b))
#define T_www(n, f, a, b)     TRAP(n, W(3) W(2) W(1), 6, IW(f), IW(a), IW(b))
#define T_wwl(n, f, a, b)     TRAP(n, L(3) W(2) W(1), 8, IW(f), IW(a), IL(b))
#define T_wllw(n, f, a, b, c) TRAP(n, W(4) L(3) L(2) W(1), 12, IW(f), IL(a), IL(b), IW(c))
#define T_wwwwl(n, f, a, b, c, d) \
    TRAP(n, L(5) W(4) W(3) W(2) W(1), 12, IW(f), IW(a), IW(b), IW(c), IL(d))

/* BIOS */
#define Bconstat(d)           T_ww(13, 1, d)
#define Bconin(d)             T_ww(13, 2, d)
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
#define Kbdvbase()            T_w(14, 34)
#define Ikbdin(b)             T_ww(14, 200, b)      /* NobuOS only */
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
#define Dsetdrv(d)            T_ww(1, 0x0E, d)
#define Dgetdrv()             T_w(1, 0x19)
#define Fsetdta(p)            T_wl(1, 0x1A, p)
#define Fgetdta()             T_w(1, 0x2F)
#define Dfree(p, d)           T_wlw(1, 0x36, p, d)
#define Dsetpath(p)           T_wl(1, 0x3B, p)
#define Tgetdate()            ((unsigned short)T_w(1, 0x2A))
#define Tsetdate(d)           ((short)T_ww(1, 0x2B, d))
#define Tgettime()            ((unsigned short)T_w(1, 0x2C))
#define Tsettime(t)           ((short)T_ww(1, 0x2D, t))
#define Settime(t)            T_wl(14, 22, t)
#define Gettime()             T_w(14, 23)
#define Dcreate(p)            T_wl(1, 0x39, p)
#define Ddelete(p)            T_wl(1, 0x3A, p)
#define Fcreate(p, a)         T_wlw(1, 0x3C, p, a)
#define Fdelete(p)            T_wl(1, 0x41, p)
#define Frename(o, n)         TRAP(1, L(4) L(3) W(2) W(1), 12, IW(0x56), IW(0), IL(o), IL(n))
#define Fopen(p, m)           T_wlw(1, 0x3D, p, m)
#define Fclose(h)             T_ww(1, 0x3E, h)
#define Fread(h, n, p)        TRAP(1, L(4) L(3) W(2) W(1), 12, IW(0x3F), IW(h), IL(n), IL(p))
#define Fwrite(h, n, p)       TRAP(1, L(4) L(3) W(2) W(1), 12, IW(0x40), IW(h), IL(n), IL(p))
#define Fseek(n, h, m)        TRAP(1, W(4) W(3) L(2) W(1), 10, IW(0x42), IL(n), IW(h), IW(m))
#define Fattrib(p, s, a)      TRAP(1, W(4) W(3) L(2) W(1), 10, IW(0x43), IL(p), IW(s), IW(a))
#define Fdup(h)               T_ww(1, 0x45, h)
#define Fforce(s, h)          T_www(1, 0x46, s, h)
#define Dgetpath(p, d)        T_wlw(1, 0x47, p, d)
#define Fsfirst(p, a)         T_wlw(1, 0x4E, p, a)
#define Fsnext()              T_w(1, 0x4F)
#define Fdatime(p, h, s)      TRAP(1, W(4) W(3) L(2) W(1), 10, IW(0x57), IL(p), IW(h), IW(s))
#define Rwabsl(f, p, n, r, d) \
    TRAP(13, L(6) W(5) "move.w #-1,-(sp)\n\t" W(4) L(3) W(2) W(1), 18, IW(4), IW(f), IL(p), IW(n), IW(d), IL(r))
#define Dmaread(r, n, p, d)  TRAP(14, W(5) L(4) W(3) L(2) W(1), 14, IW(42), IL(r), IW(n), IL(p), IW(d))
#define Dmawrite(r, n, p, d) TRAP(14, W(5) L(4) W(3) L(2) W(1), 14, IW(43), IL(r), IW(n), IL(p), IW(d))
#define Rwabs(f, p, n, r, d)  TRAP(13, W(6) W(5) W(4) L(3) W(2) W(1), 14, IW(4), IW(f), IL(p), IW(n), IW(r), IW(d))
#define Getbpb(d)             T_ww(13, 7, d)
#define Mediach(d)            T_ww(13, 9, d)
#define Floprd(p, d, s, t, h, n) \
    TRAP(14, W(7) W(6) W(5) W(4) W(3) "clr.l -(sp)\n\t" L(2) W(1), 20, IW(8), IL(p), IW(d), IW(s), IW(t), IW(h), IW(n))
#define Flopwr(p, d, s, t, h, n) \
    TRAP(14, W(7) W(6) W(5) W(4) W(3) "clr.l -(sp)\n\t" L(2) W(1), 20, IW(9), IL(p), IW(d), IW(s), IW(t), IW(h), IW(n))
#define Flopver(p, d, s, t, h, n) \
    TRAP(14, W(7) W(6) W(5) W(4) W(3) "clr.l -(sp)\n\t" L(2) W(1), 20, IW(19), IL(p), IW(d), IW(s), IW(t), IW(h), IW(n))
#define Flopfmt(p, o, d, n, t, h, i, v) \
    TRAP(14, W(9) "move.l #0x87654321,-(sp)\n\t" W(8) W(7) W(6) W(5) W(4) L(3) L(2) W(1), 26, \
         IW(10), IL(p), IL(o), IW(d), IW(n), IW(t), IW(h), IW(i), IW(v))
#define Protobt(p, s, k, x)   TRAP(14, W(5) W(4) L(3) L(2) W(1), 14, IW(18), IL(p), IL(s), IW(k), IW(x))
#define Kbrate(d, r)          ((unsigned short)TRAP(14, W(3) W(2) W(1), 6, IW(35), IW(d), IW(r)))
#define Floprate(d, r)        ((short)T_www(14, 41, d, r))
#define Malloc(n)             T_wl(1, 0x48, n)
#define Mfree(p)              T_wl(1, 0x49, p)
#define Mshrink(p, n)         TRAP(1, L(3) L(2) W(4) W(1), 12, IW(0x4A), IL(p), IL(n), IW(0))
#define Pexec(m, f, c, e)     TRAP(1, L(5) L(4) L(3) W(2) W(1), 16, IW(0x4B), IW(m), IL(f), IL(c), IL(e))
#define Pterm(r)              T_ww(1, 0x4C, r)
#define Cconis()              T_w(1, 11)
#define Crawcin()             T_w(1, 7)
#define Sversion()            ((unsigned short)T_w(1, 0x30))

#endif
