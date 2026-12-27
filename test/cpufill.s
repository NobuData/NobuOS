| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS tests - a careful general CPU fill, to measure the Blitter against.
| Not part of the ROM.  Special cases can beat it: a whole-screen clear with
| fill_const (memtest.s) costs 2.2 cycles a byte, about the same as the Blitter.
|
| void cpu_fill(const struct fill *f)
| Low resolution only.  Solid replace uses movem; the other modes and
| patterns work a longword (two planes) at a time.

        .include "src/hw.inc"
        .text
        .globl  cpu_fill

cpu_fill:
        move.l  4(sp),a0
        movem.l d2-d7/a2-a6,-(sp)
        movem.w (a0)+,d0-d5         | x1 y1 x2 y2 colour mode
        move.l  (a0),a6             | pattern
        sub.w   d1,d3               | d3 = height - 1
        move.l  _v_bas_ad.w,a5
        moveq   #15,d7
        and.w   d1,d7
        add.w   d7,d7               | d7 = pattern offset
        mulu    #160,d1
        adda.l  d1,a5
        move.w  d0,d1
        andi.w  #0xFFF0,d1
        lsr.w   #1,d1
        adda.w  d1,a5               | a5 = first column
        move.w  d2,d6
        lsr.w   #4,d6
        move.w  d0,d1
        lsr.w   #4,d1
        sub.w   d1,d6               | d6 = columns - 1
        moveq   #15,d1
        and.w   d1,d0
        and.w   d1,d2
        moveq   #-1,d1
        lsr.w   d0,d1               | left mask
        moveq   #15,d0
        sub.w   d2,d0
        moveq   #-1,d2
        lsl.w   d0,d2               | right mask
        tst.w   d6
        bne.s   1f
        and.w   d2,d1
1:      move.w  d1,d0
        swap    d1
        move.w  d0,d1               | d1.l = left mask twice
        move.w  d2,d0
        swap    d2
        move.w  d0,d2               | d2.l = right mask twice

        | a2 = planes 0+1, a3 = planes 2+3 of the colour
        moveq   #3,d0
        and.w   d4,d0
        lsl.w   #2,d0
        lea     spread(pc),a4
        move.l  (a4,d0.w),a2
        andi.w  #12,d4
        move.l  (a4,d4.w),a3
        cmpi.w  #1,d5
        bne     general
        move.l  a6,d0
        bne     general

        | --- solid replace ---
        movem.l d1-d2,-(sp)         | (sp) left, 4(sp) right
        move.w  d6,-(sp)
        move.w  d3,-(sp)
        move.l  a2,d0
        move.l  a3,d1
        move.l  a2,d2
        move.l  a3,d3
        move.l  a2,d4
        move.l  a3,d5
        subq.w  #1,d6               | whole columns between the edges
        | jump into a run of 4-column movems, then finish with single columns
2:      move.l  a5,a0
        move.l  4(sp),d7            | left edge
        move.l  (a0),d6
        eor.l   d0,d6
        and.l   d7,d6
        eor.l   d6,(a0)+
        move.l  (a0),d6
        eor.l   d1,d6
        and.l   d7,d6
        eor.l   d6,(a0)+
        move.w  2(sp),d7
        beq.s   6f                  | one column
        subq.w  #1,d7
        move.w  d7,d6
        lsr.w   #2,d6
        beq.s   4f
        subq.w  #1,d6
        lea     32(a0),a0
3:      movem.l d0-d5/a2-a3,-(a0)
        lea     64(a0),a0
        dbra    d6,3b
        lea     -32(a0),a0
4:      andi.w  #3,d7
        beq.s   5f
        subq.w  #1,d7
14:     move.l  d0,(a0)+
        move.l  d1,(a0)+
        dbra    d7,14b
5:      move.l  8(sp),d7            | right edge
        move.l  (a0),d6
        eor.l   d0,d6
        and.l   d7,d6
        eor.l   d6,(a0)+
        move.l  (a0),d6
        eor.l   d1,d6
        and.l   d7,d6
        eor.l   d6,(a0)
6:      lea     160(a5),a5
        subq.w  #1,(sp)
        bpl.s   2b
        lea     12(sp),sp
        movem.l (sp)+,d2-d7/a2-a6
        rts

spread: .long   0,0xFFFF0000,0x0000FFFF,0xFFFFFFFF

        | --- patterns and XOR ---
        | new = old ^ ((old ^ colour) & what), where `what` is the pattern
        | under the edge mask.  XOR is old ^ what; replace first clears.
general:
        movem.l d1-d2,-(sp)
        move.w  d6,-(sp)
        move.w  d3,-(sp)
        move.w  d5,-(sp)
7:      moveq   #-1,d4
        move.l  a6,d0
        beq.s   8f
        move.w  (a6,d7.w),d4
        move.w  d4,d0
        swap    d4
        move.w  d0,d4               | this line's pattern twice
        addq.w  #2,d7
        andi.w  #31,d7
8:      move.l  a5,a0
        move.w  4(sp),d6
        move.l  6(sp),d5            | left mask
        cmpi.w  #3,(sp)
        beq.s   20f
        cmpi.w  #1,(sp)
        beq.s   30f
        cmpi.w  #4,(sp)
        bne.s   9f
        not.l   d4
9:      and.l   d4,d5
        move.l  a2,d2
        move.l  a3,d3
10:     move.l  (a0),d0
        eor.l   d2,d0
        and.l   d5,d0
        eor.l   d0,(a0)+
        move.l  (a0),d0
        eor.l   d3,d0
        and.l   d5,d0
        eor.l   d0,(a0)+
        move.l  d4,d5
        subq.w  #1,d6
        bmi.s   40f
        bne.s   10b
        and.l   10(sp),d5
        bra.s   10b
20:     and.l   d4,d5
21:     eor.l   d5,(a0)+
        eor.l   d5,(a0)+
        move.l  d4,d5
        subq.w  #1,d6
        bmi.s   40f
        bne.s   21b
        and.l   10(sp),d5
        bra.s   21b
30:     move.l  a2,d2               | replace: the pattern in colour
        and.l   d4,d2
        move.l  a3,d3
        and.l   d4,d3
31:     move.l  (a0),d0
        eor.l   d2,d0
        and.l   d5,d0
        eor.l   d0,(a0)+
        move.l  (a0),d0
        eor.l   d3,d0
        and.l   d5,d0
        eor.l   d0,(a0)+
        subq.w  #1,d6
        bmi.s   40f
        beq.s   33f
32:     move.l  d2,(a0)+
        move.l  d3,(a0)+
        subq.w  #1,d6
        bne.s   32b
33:     move.l  10(sp),d5
        bra.s   31b
40:     lea     160(a5),a5
        subq.w  #1,2(sp)
        bpl     7b
        lea     14(sp),sp
        movem.l (sp)+,d2-d7/a2-a6
        rts
