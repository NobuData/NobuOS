| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS tests - careful CPU text, to measure the Blitter against.
| Not part of the ROM.
|
| void cpu_text(const struct text *t)
| Four planes in low resolution, replace mode, and only at multiples of eight
| pixels, which is the CPU's best case: movep writes one row of a letter in all
| four planes with one instruction and nothing has to be shifted or masked.

        .include "src/hw.inc"
        .text
        .globl  cpu_text

cpu_text:
        move.l  4(sp),a0
        movem.l d2-d7/a2-a4,-(sp)
        movem.w (a0),d0-d2          | x y colour
        move.l  8(a0),a2
        move.w  12(a0),d7
        subq.w  #1,d7
        move.l  _v_bas_ad.w,a3
        mulu    #160,d1
        adda.l  d1,a3
        lsr.w   #3,d0
        move.w  d0,d1
        andi.w  #0xFFFE,d1
        lsl.w   #2,d1
        adda.w  d1,a3
        andi.w  #1,d0
        adda.w  d0,a3
        moveq   #0,d6               | colour as a byte mask per plane
        moveq   #3,d3
        moveq   #0,d4
4:      lsl.l   #8,d6
        btst    d4,d2
        beq.s   5f
        move.b  #0xFF,d6
5:      addq.w  #1,d4
        dbra    d3,4b
6:      moveq   #0,d0
        move.b  (a2)+,d0
        subi.w  #32,d0
        cmpi.w  #96,d0
        blo.s   7f
        moveq   #0,d0
7:      lsl.w   #3,d0
        lea     font8x8,a4
        adda.w  d0,a4
        .set    row,0
        .rept   8
        move.b  (a4)+,d0
        move.b  d0,d1
        lsl.w   #8,d1
        move.b  d0,d1
        move.w  d1,d0
        swap    d1
        move.w  d0,d1               | the row four times
        and.l   d6,d1
        movep.l d1,row(a3)
        .set    row,row+160
        .endr
        addq.l  #1,a3               | next byte column: 0,1 then +8
        move.w  a3,d0
        btst    #0,d0
        bne.s   8f
        addq.l  #6,a3
8:      dbra    d7,6b
        movem.l (sp)+,d2-d7/a2-a4
        rts
