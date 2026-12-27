/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/* NobuOS tests - what the drawing tests share; see blit.c. */
#ifndef DRAW_H
#define DRAW_H

#define DRAWN    0x20000UL
#define EXPECTED 0x28000UL
#define NOISE    0x30000UL

extern const u16 screen_w[], screen_h[], screen_line[];     /* by resolution */
extern u16 rnd(void);
extern u16 below(u16 n);                /* 0 to n-1 */
extern void start_from_noise(void);     /* fills DRAWN and EXPECTED */
extern int same(void);                  /* compares them */

#endif
