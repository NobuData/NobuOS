| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - memory test inner loops
|
| These run over every byte of RAM, so they are written for 68000 bus timing.
| On an 8 MHz ST an instruction rounds up to 4 cycles; the figures below are
| cycles per byte (c/B), measured in Hatari.
|
| The trick is to choose patterns that need no compare-and-branch.  A cell
| that should be all ones is ANDed into an accumulator and one that should be
| zero is ORed: 16 cycles a longword, and any wrong bit sticks until the end
| of the chunk.  A cmp.l/bne pair costs 24.
|
| All routines take a chunk of CHUNK bytes and follow the C calling
| convention.  Verifiers return the OR of every wrong bit they saw.

        .include "src/hw.inc"
        .text
        .globl  pat_write,pat_verify,fill_const,verify_const,march_up,march_down

| The 32-byte pattern line: its own address, then 0 F F F 0 0 F.  Every
| address line A1-A4 separates two unlike cells inside the line, and the
| address longword separates everything above.  `inv` (0 or -1) flips it all.

| void pat_write(void *chunk, long inv)                              2.6 c/B
pat_write:
        movem.l d2-d7,-(sp)
        move.l  24+4(sp),a0
        move.l  24+8(sp),d1         | columns 1,5,6 = inv
        move.l  d1,d5
        move.l  d1,d6
        move.l  d1,d2
        not.l   d2                  | columns 2,3,4,7 = ~inv
        move.l  d2,d3
        move.l  d2,d4
        move.l  d2,d7
        lea     CHUNK(a0),a0
        move.l  a0,d0
        eor.l   d1,d0
        move.w  #-32,a1             | step for the address column
        tst.l   d1
        beq.s   1f
        move.w  #32,a1              | the complement counts the other way
1:      move.w  #CHUNK/256-1,-(sp)
2:      .rept   8
        add.l   a1,d0
        movem.l d0-d7,-(a0)
        .endr
        subq.w  #1,(sp)
        bpl     2b
        addq.l  #2,sp
        movem.l (sp)+,d2-d7
        rts

| long pat_verify(const void *chunk, long inv)                       4.7 c/B
pat_verify:
        movem.l d2-d6,-(sp)
        move.l  20+4(sp),a0
        move.l  20+8(sp),d3
        move.l  a0,d2
        eor.l   d3,d2               | d2 = expected address column
        move.w  #32,a1
        tst.l   d3
        beq.s   1f
        move.w  #-32,a1
1:      moveq   #0,d0               | OR of cells that should be 0
        moveq   #-1,d1              | AND of cells that should be 1
        moveq   #0,d6               | address column errors
        moveq   #CHUNK/256-1,d5
        tst.l   d3
        bne     5f

        .macro  ADDRCOL
        move.l  (a0)+,d4
        eor.l   d2,d4
        or.l    d4,d6
        add.l   a1,d2
        .endm
2:      .rept   8
        ADDRCOL
        or.l    (a0)+,d0
        and.l   (a0)+,d1
        and.l   (a0)+,d1
        and.l   (a0)+,d1
        or.l    (a0)+,d0
        or.l    (a0)+,d0
        and.l   (a0)+,d1
        .endr
        dbra    d5,2b
        bra     9f
5:      .rept   8
        ADDRCOL
        and.l   (a0)+,d1
        or.l    (a0)+,d0
        or.l    (a0)+,d0
        or.l    (a0)+,d0
        and.l   (a0)+,d1
        and.l   (a0)+,d1
        or.l    (a0)+,d0
        .endr
        dbra    d5,5b
9:      not.l   d1
        or.l    d1,d0
        or.l    d6,d0
        movem.l (sp)+,d2-d6
        rts

| void fill_const(void *chunk, long value)                           2.2 c/B
| Thirteen registers per movem is as close to the bus limit of 2 c/B as the
| CPU gets.  315 x 52 bytes + 1 longword = 16 KB.
fill_const:
        movem.l d2-d7/a2-a6,-(sp)
        move.l  44+4(sp),a0
        move.l  44+8(sp),d0
        lea     CHUNK(a0),a0
        .irp    r,d1,d2,d3,d4,d5,d6,a1,a2,a3,a4,a5,a6
        move.l  d0,\r
        .endr
        move.l  d0,-(a0)
        moveq   #315/15-1,d7
1:      .rept   15
        movem.l d0-d6/a1-a6,-(a0)
        .endr
        dbra    d7,1b
        movem.l (sp)+,d2-d7/a2-a6
        rts

| long verify_const(const void *chunk, long value)
| Zero takes the accumulator path (4 c/B); other values need an XOR (7 c/B).
verify_const:
        movem.l d2-d3,-(sp)
        move.l  8+4(sp),a0
        move.l  8+8(sp),d1
        moveq   #CHUNK/256-1,d2
        moveq   #0,d0
        tst.l   d1
        bne     2f
1:      .rept   64
        or.l    (a0)+,d0
        .endr
        dbra    d2,1b
        bra     9f
2:      .rept   64
        move.l  (a0)+,d3
        eor.l   d1,d3
        or.l    d3,d0
        .endr
        dbra    d2,2b
9:      movem.l (sp)+,d2-d3
        rts

| long march_up(void *chunk)     read 0, write 1, ascending            7 c/B
march_up:
        move.l  d2,-(sp)
        move.l  4+4(sp),a0
        moveq   #0,d0
        moveq   #-1,d1
        moveq   #CHUNK/256-1,d2
1:      .rept   64
        or.l    (a0),d0
        move.l  d1,(a0)+
        .endr
        dbra    d2,1b
        move.l  (sp)+,d2
        rts

| long march_down(void *chunk)   read 1, write 0, descending           8 c/B
march_down:
        move.l  d2,-(sp)
        move.l  4+4(sp),a0
        lea     CHUNK(a0),a0
        moveq   #-1,d0
        moveq   #0,d1
        moveq   #CHUNK/256-1,d2
1:      .rept   64
        and.l   -(a0),d0
        move.l  d1,(a0)
        .endr
        dbra    d2,1b
        not.l   d0
        move.l  (sp)+,d2
        rts
