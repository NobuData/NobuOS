| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS tests - a careful CPU block copy, to measure the Blitter against.
| Not part of the ROM.
|
| void cpu_copy(const struct copy *c)
| Four planes in low resolution, plain replace.  Overlap is handled only when
| the lines differ.  Copies with equal bit positions use movem; the others
| shift one word at a time, in whichever direction needs fewer steps.

        .include "src/hw.inc"
        .text
        .globl  cpu_copy

cpu_copy:
        move.l  4(sp),a0
        movem.l d2-d7/a2-a6,-(sp)
        movem.w (a0)+,d0-d5         | sx sy dx dy w h
        movem.l (a0)+,a2-a3
        move.w  (a0),a4             | line, the same for both
        move.w  a4,a5
        cmpa.l  a2,a3
        bne.s   1f
        cmp.w   d1,d3
        ble.s   1f
        add.w   d5,d1
        subq.w  #1,d1
        add.w   d5,d3
        subq.w  #1,d3
        neg.w   d6
        move.w  a4,d6
        neg.w   d6
        move.w  d6,a5               | bottom up
1:      move.w  a4,d6
        mulu    d6,d1
        mulu    d6,d3
        adda.l  d1,a2
        adda.l  d3,a3
        subq.w  #1,d5
        move.w  d5,-(sp)            | 12(sp) after the pushes below
        move.w  d2,d3
        add.w   d4,d3
        subq.w  #1,d3               | last destination x
        moveq   #15,d1
        and.w   d2,d1
        moveq   #-1,d6
        lsr.w   d1,d6               | left mask
        moveq   #15,d7
        and.w   d3,d7
        eori.w  #15,d7
        moveq   #-1,d5
        lsl.w   d7,d5               | right mask
        lsr.w   #4,d3
        move.w  d2,d4
        lsr.w   #4,d4
        sub.w   d4,d3               | columns - 1
        bne.s   2f
        and.w   d5,d6
2:      lsl.w   #3,d4
        adda.w  d4,a3
        move.w  d6,d4
        swap    d6
        move.w  d4,d6
        move.w  d5,d4
        swap    d5
        move.w  d4,d5
        move.l  d5,-(sp)            | 6(sp) right mask twice
        move.l  d6,-(sp)            | 2(sp) left mask twice
        move.w  d3,-(sp)            |  (sp) columns - 1;  10(sp) lines - 1
        moveq   #15,d4
        and.w   d0,d4
        lsr.w   #4,d0
        lsl.w   #3,d0
        adda.w  d0,a2
        sub.w   d4,d1               | shift to the right
        beq     same
        bpl.s   3f
        addi.w  #16,d1              | left: start one source column later
        addq.l  #8,a2
3:      move.w  d1,d7
        cmpi.w  #8,d1
        bhi     left_version

        | d0-d3 hold the previous word of each plane in their top half
        .macro  LINES name,shifter
\name:  move.l  a2,a0
        move.l  a3,a1
        move.w  -8(a0),d0
        move.w  -6(a0),d1
        move.w  -4(a0),d2
        move.w  -2(a0),d3
        swap    d0
        swap    d1
        swap    d2
        swap    d3
        move.w  2(sp),d6            | left mask
        \shifter d0,1
        \shifter d1,1
        \shifter d2,1
        \shifter d3,1
        move.w  (sp),d5
        beq     \name\()_n
        subq.w  #2,d5
        bmi     \name\()_r
\name\()_m:
        \shifter d0,0
        \shifter d1,0
        \shifter d2,0
        \shifter d3,0
        dbra    d5,\name\()_m
\name\()_r:
        move.w  6(sp),d6            | right mask
        \shifter d0,1
        \shifter d1,1
        \shifter d2,1
        \shifter d3,1
\name\()_n:
        adda.w  a5,a2
        adda.w  a5,a3
        subq.w  #1,10(sp)
        bpl     \name
        bra     done
        .endm

        .macro  STORE edge
        .if     \edge
        swap    d5
        move.w  (a1),d5
        eor.w   d5,d4
        and.w   d6,d4
        eor.w   d4,(a1)+
        swap    d5
        .else
        move.w  d4,(a1)+
        .endif
        .endm

        .macro  RIGHT r,edge
        move.w  (a0)+,\r
        move.l  \r,d4
        lsr.l   d7,d4
        swap    \r
        STORE   \edge
        .endm

        .macro  LEFT r,edge
        move.w  (a0)+,\r
        move.l  \r,d4
        lsl.l   d7,d4
        swap    d4
        swap    \r
        STORE   \edge
        .endm

        LINES   rshift,RIGHT
left_version:
        neg.w   d7
        addi.w  #16,d7
        LINES   lshift,LEFT

        | Equal positions: masked edges, movem between them
same:   move.l  a2,a0
        move.l  a3,a1
        move.l  2(sp),d6
        .rept   2
        move.l  (a0)+,d0
        move.l  (a1),d1
        eor.l   d1,d0
        and.l   d6,d0
        eor.l   d0,(a1)+
        .endr
        move.w  (sp),d5
        beq.s   9f
        subq.w  #1,d5
        move.w  d5,d7
        lsr.w   #2,d7
        beq.s   6f
        subq.w  #1,d7
5:      movem.l (a0)+,d0-d4/d6/a4/a6
        movem.l d0-d4/d6/a4/a6,(a1)
        lea     32(a1),a1
        dbra    d7,5b
6:      andi.w  #3,d5
        beq.s   8f
        subq.w  #1,d5
7:      move.l  (a0)+,(a1)+
        move.l  (a0)+,(a1)+
        dbra    d5,7b
8:      move.l  6(sp),d6
        .rept   2
        move.l  (a0)+,d0
        move.l  (a1),d1
        eor.l   d1,d0
        and.l   d6,d0
        eor.l   d0,(a1)+
        .endr
9:      adda.w  a5,a2
        adda.w  a5,a3
        subq.w  #1,10(sp)
        bpl     same
done:   lea     12(sp),sp
        movem.l (sp)+,d2-d7/a2-a6
        rts
