/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/* NobuOS tests - what the drawing tests share; see blit.c. */
#ifndef DRAW_H
#define DRAW_H

#define DRAWN    0x20000UL
#define EXPECTED 0x28000UL
#define NOISE    0x30000UL

#include "room.h"

extern const u16 screen_w[], screen_h[], screen_line[];     /* by resolution */
extern u16 rnd(void);
extern u16 below(u16 n);                /* 0 to n-1 */
extern void start_from_noise(void);     /* fills DRAWN and EXPECTED */
extern int same(void);                  /* compares them */

/* vdi.c: a slow model of the VDI, drawing into EXPECTED */
extern u16 rez, planes;                 /* the format that is tested */
extern short clip[4];                   /* corners of what may change */
extern u16 color_of(u16 pen);
extern void pixel(short x, short y, int on, u16 mode, u16 color, u16 back);
extern u16 slow_line(const short *p, u16 dashes, u16 at, u16 mode, u16 color, int open);

#endif
