| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - Blitter drawing
|
| The Blitter fills one bitplane per pass.  Everything the planes share is set
| up once; each pass then changes only the operation, the address, the line
| count and the go bit.

        .include "src/hw.inc"
        .text
        .globl  blit_fill

        .equ    BLT,        0xFFFF8A00      | 16 halftone words
        .equ    B_SRC,      0x20            | source increments and address
        .equ    B_MASK1,    0x28
        .equ    B_MASK2,    0x2A
        .equ    B_MASK3,    0x2C
        .equ    B_DXINC,    0x2E
        .equ    B_DYINC,    0x30
        .equ    B_DST,      0x32
        .equ    B_XCNT,     0x36
        .equ    B_YCNT,     0x38
        .equ    B_HOP,      0x3A            | 0 = all ones, 1 = halftone
        .equ    B_OP,       0x3B
        .equ    B_CTL,      0x3C            | b7 busy, b6 hog, b3-0 halftone line
        .equ    B_SKEW,     0x3D

| void blit_fill(const struct fill *f)
| struct fill { short x1, y1, x2, y2, colour, mode; const short *pattern; }
|
| Fill a rectangle, corners included, on the screen at _v_bas_ad in the mode
| sshiftmd names.  The rectangle must already be clipped to the screen.
| mode     1 replace, 2 transparent, 3 XOR, 4 reverse transparent
| pattern  16 words lined up with the screen, or 0 for solid
blit_fill:
        move.l  4(sp),a0
        movem.l d2-d7/a2-a3,-(sp)
        lea     BLT.w,a1
        movem.w (a0)+,d0-d5         | x1 y1 x2 y2 colour mode

        | Pattern
        moveq   #0,d7               | HOP: ones
        move.l  (a0),d6
        beq.s   1f
        move.l  d6,a0
        move.l  a1,a2
        .rept   8
        move.l  (a0)+,(a2)+
        .endr
        moveq   #1,d7               | HOP: halftone
1:      move.b  d7,B_HOP(a1)
        clr.b   B_SKEW(a1)

        | Lines
        sub.w   d1,d3
        addq.w  #1,d3               | d3 = height
        moveq   #15,d6
        and.w   d1,d6               | first halftone line

        | Address and geometry: a word of every plane, then the next 16 pixels
        moveq   #0,d7
        move.b  sshiftmd.w,d7
        add.w   d7,d7
        add.w   d7,d7
        lea     tables(pc),a0
        lea     modes-tables(a0,d7.w),a2
        move.l  _v_bas_ad.w,a3
        move.w  (a2)+,d7            | bytes per line
        mulu    d7,d1
        adda.l  d1,a3
        move.w  d7,-(sp)            | keep for the line increment
        move.w  (a2),d7             | d7 = planes
        move.w  d0,d1
        lsr.w   #4,d1               | first word column
        move.w  d2,-(sp)
        lsr.w   #4,d2
        sub.w   d1,d2               | d2 = columns - 1
        mulu    d7,d1
        add.w   d1,d1
        adda.w  d1,a3               | a3 = first word of plane 0

        | Edge masks
        moveq   #15,d1
        and.w   d1,d0
        add.w   d0,d0
        move.w  left-tables(a0,d0.w),d0
        and.w   (sp)+,d1
        add.w   d1,d1
        move.w  right-tables(a0,d1.w),d1
        tst.w   d2
        bne.s   2f
        and.w   d1,d0               | one column: both edges in one word
2:      move.w  d0,B_MASK1(a1)
        move.w  #-1,B_MASK2(a1)
        move.w  d1,B_MASK3(a1)

        | Increments.  The y increment is added instead of the x increment
        | after a line's last word.
        move.w  d7,d0
        add.w   d0,d0
        move.w  d0,B_DXINC(a1)
        mulu    d2,d0               | bytes from first to last word
        move.w  (sp)+,d1
        sub.w   d0,d1
        move.w  d1,B_DYINC(a1)
        addq.w  #1,d2
        move.w  d2,B_XCNT(a1)

        | The operation for a set and a clear colour bit
        add.w   d5,d5
        lea     ops-tables-2(a0,d5.w),a2

        | The Blitter always owns the bus while it runs (hog mode).  Taking
        | turns with the CPU, the usual advice, makes large fills 15% slower.
        | Instead, a long pass is cut into slices, and interrupts are served
        | between them.
        ori.w   #0xC0,d6
        move.w  d2,d5               | words per line
        mulu    d3,d2               | words per plane
        subq.w  #1,d7
        cmpi.l  #SLICE,d2
        bhi.s   5f
3:      moveq   #1,d0
        lsr.w   #1,d4
        bcs.s   4f
        moveq   #0,d0
4:      move.b  (a2,d0.w),B_OP(a1)
        move.l  a3,B_DST(a1)
        move.w  d3,B_YCNT(a1)
        move.b  d6,B_CTL(a1)        | the CPU stops here until it is done
        addq.l  #2,a3
        dbra    d7,3b
        movem.l (sp)+,d2-d7/a2-a3
        rts

5:      move.l  #SLICE,d2
        divu    d5,d2
        andi.w  #0xFFF0,d2          | lines per slice, 16 to 800, fewer than d3
6:      moveq   #1,d0
        lsr.w   #1,d4
        bcs.s   7f
        moveq   #0,d0
7:      move.b  (a2,d0.w),B_OP(a1)
        move.l  a3,B_DST(a1)
        move.w  d3,d0               | lines to go
        sub.w   d2,d0
        move.w  d2,B_YCNT(a1)
        move.b  d6,B_CTL(a1)
        | The address carries on by itself.  The control byte is written whole
        | each time: the hog bit does not survive the end of a pass, and after
        | a multiple of 16 lines the halftone is back where it started.
8:      cmp.w   d2,d0
        bls.s   9f
        move.w  d2,B_YCNT(a1)
        move.b  d6,B_CTL(a1)
        sub.w   d2,d0
        bra.s   8b
9:      move.w  d0,B_YCNT(a1)
        move.b  d6,B_CTL(a1)
        addq.l  #2,a3
        dbra    d7,6b
        movem.l (sp)+,d2-d7/a2-a3
        rts

        | Words per slice.  At worst 8 cycles each, so under a millisecond:
        | less than the time one keyboard byte takes to arrive.
        .equ    SLICE,800

tables:
| bytes per line, planes
modes:  .word   160,4, 160,2, 80,1

| {colour bit clear, colour bit set} for modes 1-4
ops:    .byte   0,3, 4,7, 6,6, 1,13

left:   .word   0xFFFF,0x7FFF,0x3FFF,0x1FFF,0x0FFF,0x07FF,0x03FF,0x01FF
        .word   0x00FF,0x007F,0x003F,0x001F,0x000F,0x0007,0x0003,0x0001
right:  .word   0x8000,0xC000,0xE000,0xF000,0xF800,0xFC00,0xFE00,0xFF00
        .word   0xFF80,0xFFC0,0xFFE0,0xFFF0,0xFFF8,0xFFFC,0xFFFE,0xFFFF
