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
        .globl  blit_fill,blit_copy,blit_text,text_build,rows_begin,rows_span

        .equ    BLT,        0xFFFF8A00      | 16 halftone words
        .equ    B_SXINC,    0x20
        .equ    B_SYINC,    0x22
        .equ    B_SRC,      0x24
        .equ    B_MASK1,    0x28
        .equ    B_MASK2,    0x2A
        .equ    B_MASK3,    0x2C
        .equ    B_DXINC,    0x2E
        .equ    B_DYINC,    0x30
        .equ    B_DST,      0x32
        .equ    B_XCNT,     0x36
        .equ    B_YCNT,     0x38
        .equ    B_HOP,      0x3A            | 0 = all ones, 1 = halftone, 2 = source
        .equ    B_OP,       0x3B
        .equ    B_CTL,      0x3C            | b7 busy, b6 hog, b3-0 halftone line
        .equ    B_SKEW,     0x3D            | b7 extra first read, b6 no last read, b3-0

| void blit_fill(const struct fill *f)
| struct fill { short x1, y1, x2, y2, colour, mode; const short *pattern; }
|
| Fill a rectangle, corners included, on the screen at _v_bas_ad in the mode
| sshiftmd names.  The rectangle must already be clipped to the screen.
| mode     1 replace, 2 transparent, 3 XOR, 4 reverse transparent
| pattern  16 words lined up with the screen, or 0 for solid
blit_fill:
        move.l  4(sp),a0
        movem.l d2-d7/a2-a4,-(sp)
        lea     BLT.w,a1
        movem.w (a0)+,d0-d5         | x1 y1 x2 y2 colour mode
        cmp.w   d1,d3
        beq     row                 | one line: mostly the CPU is done before the Blitter is set up
blit:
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
        and.w   d1,d6
        move.w  d6,-(sp)            | first halftone line

        | Address and geometry: a word of every plane, then the next 16 pixels
        moveq   #0,d7
        move.b  sshiftmd.w,d7
        lsl.w   #3,d7
        lea     tables(pc),a0
        lea     modes-tables(a0,d7.w),a2
        move.l  _v_bas_ad.w,a3
        move.w  (a2)+,d7            | bytes per line
        mulu    d7,d1
        adda.l  d1,a3
        move.w  d7,a4               | keep for the line increment
        move.w  (a2)+,d7            | d7 = planes
        move.w  (a2)+,d6            | columns to bytes, as a shift
        swap    d6
        move.w  (a2),d6             | colour with every plane set
        swap    d6
        move.w  d0,d1
        lsr.w   #4,d1               | first word column
        move.w  d2,-(sp)
        lsr.w   #4,d2
        sub.w   d1,d2               | d2 = columns - 1
        lsl.w   d6,d1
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

        | If, besides, every plane gets the same operation, all of them fit in
        | one pass: the "columns" are then the planes.  Black, white and XOR
        | qualify, which covers most small shapes on a GEM screen.
        cmpi.w  #MAXONE,d3
        bhi.s   2f
        swap    d6
        and.w   d6,d4
        beq.s   20f
        cmp.w   d6,d4
        beq.s   20f
        cmpi.w  #3,d5
        beq.s   20f
        swap    d6
        bra.s   2f
20:     move.w  d0,B_MASK1(a1)
        move.w  d0,B_MASK2(a1)
        move.w  d0,B_MASK3(a1)
        move.w  #2,B_DXINC(a1)
        move.w  a4,d1
        subq.w  #1,d7
        sub.w   d7,d1
        sub.w   d7,d1
        move.w  d1,B_DYINC(a1)
        addq.w  #1,d7
        move.w  d7,B_XCNT(a1)
        moveq   #0,d7               | one pass
        add.w   d5,d5
        lea     ops-tables-2(a0,d5.w),a2
        move.w  (sp)+,d6
        ori.w   #0xC0,d6
        bra.s   3f

2:      move.w  d0,B_MASK1(a1)
        move.w  #-1,B_MASK2(a1)
        move.w  d1,B_MASK3(a1)

        | Increments.  The y increment is added instead of the x increment
        | after a line's last word.
        move.w  d7,d0
        add.w   d0,d0
        move.w  d0,B_DXINC(a1)
        move.w  d2,d0
        lsl.w   d6,d0               | bytes from first to last word
        move.w  a4,d1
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
        move.w  (sp)+,d6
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
        movem.l (sp)+,d2-d7/a2-a4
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
        movem.l (sp)+,d2-d7/a2-a4
        rts

| ---------------------------------------------------------------- one line ---

| The Blitter needs each plane set up, which costs more than a short line takes, so
| the CPU draws those.  Measured in low resolution: 80 pixels take a sixth less time
| this way, and 320 pixels as long as with the Blitter.
| d0-d5 = x1 y1 x2 y2 colour mode, a0 = where the address of the pattern is
longest:
        .word   10,20,20            | columns - 1 from which the Blitter takes over
row:    cmpi.w  #4,d5
        bhi     blit
        move.w  d2,d6
        lsr.w   #4,d6
        move.w  d0,d7
        lsr.w   #4,d7
        sub.w   d7,d6
        moveq   #0,d7
        move.b  sshiftmd.w,d7
        add.w   d7,d7
        cmp.w   longest(pc,d7.w),d6
        bhs     blit
2:      moveq   #-1,d6              | d6 = the pattern in this line
        move.l  (a0),d7
        beq.s   3f
        move.l  d7,a0
        moveq   #15,d6
        and.w   d1,d6
        add.w   d6,d6
        move.w  (a0,d6.w),d6
3:      cmpi.w  #4,d5               | reverse: what is drawn are the gaps
        bne.s   4f
        not.w   d6
        moveq   #2,d5
4:      moveq   #0,d7
        move.b  sshiftmd.w,d7
        lsl.w   #3,d7
        lea     tables(pc),a0
        lea     modes-tables(a0,d7.w),a2
        move.l  _v_bas_ad.w,a3
        mulu    (a2)+,d1
        adda.l  d1,a3
        move.w  (a2)+,d7            | d7 = planes
        move.w  (a2),d3
        move.w  d0,d1
        lsr.w   #4,d1
        move.w  d2,a4
        lsr.w   #4,d2
        sub.w   d1,d2               | d2 = columns - 1
        lsl.w   d3,d1
        adda.w  d1,a3               | a3 = the first word
        moveq   #15,d1
        and.w   d1,d0
        add.w   d0,d0
        move.w  left-tables(a0,d0.w),d0
        move.w  a4,d3
        and.w   d3,d1
        add.w   d1,d1
        move.w  right-tables(a0,d1.w),d1
        tst.w   d2
        bne.s   5f
        and.w   d1,d0               | one column: both edges in one word
5:      subq.w  #2,d5
        bmi.s   replace
        beq     through

        | XOR: every plane the same
        and.w   d6,d0
        and.w   d6,d1
        move.w  d7,d5
        subq.w  #1,d5
        move.w  d5,d3
6:      eor.w   d0,(a3)+
        dbra    d3,6b
        subq.w  #1,d2
        bmi     row_done
        beq.s   8f
        mulu    d7,d2
        subq.w  #1,d2
7:      eor.w   d6,(a3)+
        dbra    d2,7b
8:      eor.w   d1,(a3)+
        dbra    d5,8b
        bra     row_done

        | Replace: the pattern where the colour has a bit, nothing where it has none.
        | Two planes are one long word: d3 = planes 0 and 1, d5 = planes 2 and 3.
        .macro  EDGE mask,size,value
        move.w  \mask,d6
        .ifc    \size,l
        swap    d6
        move.w  \mask,d6
        .endif
        move.\size d6,d0
        not.\size d0
        move.\size (a3),d4
        and.\size d0,d4
        move.\size \value,d7
        and.\size d6,d7
        or.\size d7,d4
        move.\size d4,(a3)+
        .endm
replace:
        moveq   #0,d3
        moveq   #0,d5
        btst    #0,d4
        beq.s   1f
        move.w  d6,d3
1:      cmpi.w  #1,d7
        beq     one_plane
        swap    d3
        btst    #1,d4
        beq.s   2f
        move.w  d6,d3
2:      cmpi.w  #2,d7
        beq.s   two_planes
        btst    #2,d4
        beq.s   3f
        move.w  d6,d5
3:      swap    d5
        btst    #3,d4
        beq.s   4f
        move.w  d6,d5
4:
        EDGE    d0,l,d3
        move.l  (a3),d4
        and.l   d0,d4
        move.l  d5,d7
        and.l   d6,d7
        or.l    d7,d4
        move.l  d4,(a3)+
        subq.w  #1,d2
        bmi     row_done
        beq.s   6f
        subq.w  #1,d2
5:      move.l  d3,(a3)+
        move.l  d5,(a3)+
        dbra    d2,5b
6:      EDGE    d1,l,d3
        move.l  (a3),d4
        and.l   d0,d4
        and.l   d6,d5
        or.l    d5,d4
        move.l  d4,(a3)
        bra     row_done
two_planes:
        EDGE    d0,l,d3
        subq.w  #1,d2
        bmi     row_done
        beq.s   2f
        subq.w  #1,d2
1:      move.l  d3,(a3)+
        dbra    d2,1b
2:      EDGE    d1,l,d3
        bra     row_done
one_plane:
        EDGE    d0,w,d3
        subq.w  #1,d2
        bmi     row_done
        beq.s   2f
        subq.w  #1,d2
1:      move.w  d3,(a3)+
        dbra    d2,1b
2:      EDGE    d1,w,d3
row_done:
        movem.l (sp)+,d2-d7/a2-a4
        rts

        | Transparent: a plane takes the pattern's bits, or loses them
through:
        move.w  d7,d3
        add.w   d3,d3               | d3 = from a word to the next of its plane
        move.w  d7,d5
        subq.w  #1,d5
        and.w   d6,d0
        and.w   d6,d1
1:      move.l  a3,a1
        addq.l  #2,a3
        move.w  d2,d7
        subq.w  #1,d7               | columns between the edges, or -1: there is one
        lsr.w   #1,d4
        bcs.s   5f
        not.w   d0
        not.w   d1
        not.w   d6
        and.w   d0,(a1)
        adda.w  d3,a1
        tst.w   d7
        bmi.s   4f
        bra.s   3f
2:      and.w   d6,(a1)
        adda.w  d3,a1
3:      dbra    d7,2b
        and.w   d1,(a1)
4:      not.w   d0
        not.w   d1
        not.w   d6
        bra.s   9f
5:      or.w    d0,(a1)
        adda.w  d3,a1
        tst.w   d7
        bmi.s   9f
        bra.s   7f
6:      or.w    d6,(a1)
        adda.w  d3,a1
7:      dbra    d7,6b
        or.w    d1,(a1)
9:      dbra    d5,1b
        bra     row_done

| ------------------------------------------------------------- many lines ---

| A shape that is drawn a line at a time, such as a circle, asks for many single
| lines with the same color, mode and pattern.  What they share is worked out once,
| in rows_begin; rows_span then only clips, finds the place and writes.  When it
| replaces or turns what is there, the CPU writes two planes at a time; the other
| modes go to blit_fill line by line.
|
| struct rows { short clip[4]; ... }       32 bytes; the caller fills in the clip
        .equ    RW_X1,      0
        .equ    RW_Y1,      2
        .equ    RW_X2,      4
        .equ    RW_Y2,      6
        .equ    RW_LINE,    8           | bytes in a line of the screen
        .equ    RW_SHIFT,   10          | from columns of 16 pixels to bytes
        .equ    RW_KIND,    12          | which loop, from `kinds`; -1 = nothing, -2 = blit_fill
        .equ    RW_COLOR,   14
        .equ    RW_MODE,    16
        .equ    RW_PAT,     18          | the pattern, or 0
        .equ    RW_C01,     22          | all bits where planes 0 and 1 get the pattern
        .equ    RW_C23,     26          | and planes 2 and 3

| a0 = rows, d4 = colour, d5 = mode, or 0 for nothing, d6 = pattern or 0     changes d0-d1/a1
rows_begin:
        move.w  d4,RW_COLOR(a0)
        move.w  d5,RW_MODE(a0)
        move.l  d6,RW_PAT(a0)
        moveq   #0,d0
        move.b  sshiftmd.w,d0
        lsl.w   #3,d0
        lea     modes(pc),a1
        adda.w  d0,a1
        move.w  (a1)+,RW_LINE(a0)
        move.w  (a1)+,d0            | planes
        move.w  (a1),RW_SHIFT(a0)
        move.w  #-1,RW_KIND(a0)
        tst.w   d5
        beq     9f
        move.w  #-2,RW_KIND(a0)
        cmpi.w  #1,d5
        beq.s   2f
        cmpi.w  #3,d5
        bne     9f
        moveq   #-1,d1              | XOR: every plane
        move.l  d1,RW_C01(a0)
        move.l  d1,RW_C23(a0)
        move.w  #x4-kinds,d1
        cmpi.w  #4,d0
        beq.s   1f
        move.w  #x2-kinds,d1
        cmpi.w  #2,d0
        beq.s   1f
        move.w  #x1-kinds,d1
1:      move.w  d1,RW_KIND(a0)
        rts
2:      moveq   #0,d1               | replace: the planes where the colour has a bit
        btst    #0,d4
        beq.s   3f
        moveq   #-1,d1
3:      cmpi.w  #1,d0
        bne.s   4f
        move.l  d1,RW_C01(a0)
        move.w  #r1-kinds,RW_KIND(a0)
        rts
4:      clr.w   d1
        btst    #1,d4
        beq.s   5f
        move.w  #-1,d1
5:      move.l  d1,RW_C01(a0)
        move.w  #r2-kinds,RW_KIND(a0)
        cmpi.w  #2,d0
        beq.s   9f
        moveq   #0,d1
        btst    #2,d4
        beq.s   6f
        moveq   #-1,d1
6:      clr.w   d1
        btst    #3,d4
        beq.s   7f
        move.w  #-1,d1
7:      move.l  d1,RW_C23(a0)
        move.w  #r4-kinds,RW_KIND(a0)
9:      rts

| a0 = rows, line d1 from column d0 to d2; it may be outside        changes d0-d6/a0-a1
rows_span:
        cmp.w   RW_Y1(a0),d1
        blt.s   9b
        cmp.w   RW_Y2(a0),d1
        bgt.s   9b
        cmp.w   (a0),d0
        bge.s   1f
        move.w  (a0),d0
1:      cmp.w   RW_X2(a0),d2
        ble.s   2f
        move.w  RW_X2(a0),d2
2:      cmp.w   d0,d2
        blt.s   9b
        tst.w   RW_KIND(a0)
        bmi     other
        move.l  RW_C01(a0),d3       | d3 d5 = what the planes get in this line
        move.l  RW_C23(a0),d5
        move.l  RW_PAT(a0),d4
        beq.s   3f
        move.l  d4,a1
        moveq   #15,d4
        and.w   d1,d4
        add.w   d4,d4
        move.w  (a1,d4.w),d4
        move.w  d4,d6
        swap    d4
        move.w  d6,d4
        and.l   d4,d3
        and.l   d4,d5
3:      move.w  d0,d4
        lsr.w   #4,d4               | the first column
        move.w  d2,d6
        lsr.w   #4,d6
        sub.w   d4,d6               | columns - 1
        lea     left(pc),a1
        andi.w  #15,d0
        add.w   d0,d0
        move.w  (a1,d0.w),d0
        andi.w  #15,d2
        add.w   d2,d2
        move.w  right-left(a1,d2.w),d2
        mulu    RW_LINE(a0),d1
        move.l  _v_bas_ad.w,a1
        adda.l  d1,a1
        move.w  RW_SHIFT(a0),d1
        lsl.w   d1,d4
        adda.w  d4,a1               | a1 = the first word
        move.w  d6,d1               | d1 = columns - 1
        bne.s   4f
        and.w   d2,d0               | one column: both edges in one word
4:      move.w  d0,d4
        swap    d0
        move.w  d4,d0               | d0 = the edge for two planes, d2 = the other edge
        move.w  RW_KIND(a0),d4
        jmp     kinds(pc,d4.w)

        | The bits of \value where the edge d0 is, in two planes or in one
        .macro  PART value,size,op
        .ifc    \op,eor
        move.\size \value,d6
        and.\size d0,d6
        eor.\size d6,(a1)+
        .else
        move.\size (a1),d4
        move.\size \value,d6
        eor.\size d4,d6
        and.\size d0,d6
        eor.\size d6,d4
        move.\size d4,(a1)+
        .endif
        .endm
        | A whole line: the edge, the columns between, the other edge
        .macro  LINE planes,size,op
        PART    d3,\size,\op
        .if     \planes == 4
        PART    d5,\size,\op
        .endif
        subq.w  #1,d1
        bmi.s   9f
        beq.s   2f
        subq.w  #1,d1
1:      \op\().\size d3,(a1)+
        .if     \planes == 4
        \op\().\size d5,(a1)+
        .endif
        dbra    d1,1b
2:      move.w  d2,d0
        .ifc    \size,l
        swap    d0
        move.w  d2,d0
        .endif
        PART    d3,\size,\op
        .if     \planes == 4
        PART    d5,\size,\op
        .endif
9:      rts
        .endm
kinds:
r4:     LINE    4,l,move
r2:     LINE    2,l,move
r1:     LINE    1,w,move
x4:     LINE    4,l,eor
x2:     LINE    2,l,eor
x1:     LINE    1,w,eor

        | Nothing, or a mode for blit_fill
other:  cmpi.w  #-1,RW_KIND(a0)
        beq.s   9f
        move.l  RW_PAT(a0),-(sp)
        move.w  RW_MODE(a0),-(sp)
        move.w  RW_COLOR(a0),-(sp)
        move.w  d1,-(sp)
        move.w  d2,-(sp)
        move.w  d1,-(sp)
        move.w  d0,-(sp)
        pea     (sp)
        bsr     blit_fill
        lea     20(sp),sp
9:      rts

        | Words per slice.  At worst 8 cycles each, so under a millisecond:
        | less than the time one keyboard byte takes to arrive.
        .equ    SLICE,800
        .equ    MAXONE,SLICE/4

tables:
| bytes per line, planes, shift from columns to bytes, all planes set
modes:  .word   160,4,3,15, 160,2,2,3, 80,1,1,1

| {colour bit clear, colour bit set} for modes 1-4
ops:    .byte   0,3, 4,7, 6,6, 1,13
| mode 5, text only: {0,0} {0,1} {1,0} {1,1} for background and text bit
        .byte   0,3,12,15

left:   .word   0xFFFF,0x7FFF,0x3FFF,0x1FFF,0x0FFF,0x07FF,0x03FF,0x01FF
        .word   0x00FF,0x007F,0x003F,0x001F,0x000F,0x0007,0x0003,0x0001
right:  .word   0x8000,0xC000,0xE000,0xF000,0xF800,0xFC00,0xFE00,0xFF00
        .word   0xFF80,0xFFC0,0xFFE0,0xFFF0,0xFFF8,0xFFFC,0xFFFE,0xFFFF

| void blit_copy(const struct copy *c)
| struct copy { short sx, sy, dx, dy, w, h;
|               const void *src; void *dst; short src_line, dst_line;
|               short src_planes, dst_planes; unsigned char op[4]; }
|
| Copy w x h pixels from one raster to another, or within one, at any
| alignment.  Overlap is handled when src and dst are the same address.
| Both rectangles must lie inside their rasters.
| op          one Blitter operation per destination plane.  They are numbered
|             like the VDI's 16 copy modes: 3 replaces, 6 is XOR, 7 is OR
| src_planes  as many as dst_planes, or 1 to spread a one-plane source, such
|             as text, over all destination planes.  Whenever the numbers
|             differ, src_planes is just the words from one column of the source
|             to the next
blit_copy:
        move.l  4(sp),a0
        movem.l d2-d7/a2-a6,-(sp)
        lea     BLT.w,a1
        lea     tables(pc),a6
        movem.w (a0)+,d0-d5         | sx sy dx dy w h
        movem.l (a0)+,a2-a3         | src dst
        movem.w (a0)+,d6-d7/a4-a5   | src line, dst line, src planes, dst planes
        move.w  d5,-(sp)            | (sp) = h
        swap    d5
        clr.w   d5                  | d5.w = 0: left to right

        | Within one raster, never write what is still to be read.
        cmpa.l  a2,a3
        bne.s   2f
        cmp.w   d1,d3
        blt.s   2f
        bgt.s   1f
        cmp.w   d0,d2
        ble.s   2f
        moveq   #1,d5               | same lines, moving right: right to left
        bra.s   2f
1:      swap    d5                  | moving down: last line first
        subq.w  #1,d5
        add.w   d5,d1
        add.w   d5,d3
        moveq   #0,d5
        mulu    d6,d1
        mulu    d7,d3
        neg.w   d6
        neg.w   d7
        bra.s   3f
2:      mulu    d6,d1
        mulu    d7,d3
3:      adda.l  d1,a2
        adda.l  d3,a3

        move.w  d4,d1
        subq.w  #1,d1
        move.w  d1,d3
        add.w   d0,d1               | d1 = last source x
        add.w   d2,d3               | d3 = last destination x

        | Edge masks and skew
        move.w  d2,d4
        sub.w   d0,d4
        andi.w  #15,d4
        move.w  d4,-(sp)            | (sp) = skew, 2(sp) = h
        moveq   #15,d4
        and.w   d2,d4
        add.w   d4,d4
        move.w  left-tables(a6,d4.w),B_MASK1(a1)
        moveq   #15,d4
        and.w   d3,d4
        add.w   d4,d4
        move.w  right-tables(a6,d4.w),B_MASK3(a1)
        move.w  #-1,B_MASK2(a1)

        | One source word to one destination word: start from the end that
        | needs no extra read, since the Blitter cannot both add a first read
        | and drop the last one when they are the same read.
        move.w  d0,d4
        eor.w   d1,d4
        andi.w  #0xFFF0,d4
        bne.s   31f
        move.w  d2,d4
        eor.w   d3,d4
        andi.w  #0xFFF0,d4
        bne.s   31f
        moveq   #15,d4
        and.w   d0,d4
        move.w  d4,a6
        moveq   #15,d4
        and.w   d2,d4
        cmp.w   a6,d4
        slt     d5
31:     tst.b   d5
        bne.s   5f

        | Left to right: does the first destination word need two source words?
        moveq   #15,d4
        and.w   d0,d4
        move.w  d4,a6
        moveq   #15,d4
        and.w   d2,d4
        cmp.w   a6,d4
        bge.s   4f
        moveq   #1,d5
4:      asr.w   #4,d0
        asr.w   #4,d1
        asr.w   #4,d2
        asr.w   #4,d3
        sub.w   d0,d1               | d1 = source words - 1
        sub.w   d2,d3               | d3 = destination words - 1
        add.w   a4,a4               | a4, a5 = x increments
        add.w   a5,a5
        bra.s   7f

        | Right to left: the same from the other end, with the masks swapped.
        | Here the newest source word enters the shifter above the previous one,
        | so an unshifted copy needs the extra read too.
5:      moveq   #0,d5
        moveq   #15,d4
        and.w   d1,d4
        move.w  d4,a6
        moveq   #15,d4
        and.w   d3,d4
        cmp.w   a6,d4
        blt.s   6f
        moveq   #1,d5
6:      move.w  B_MASK1(a1),d4
        move.w  B_MASK3(a1),B_MASK1(a1)
        move.w  d4,B_MASK3(a1)
        asr.w   #4,d0
        asr.w   #4,d1
        asr.w   #4,d2
        asr.w   #4,d3
        move.w  d1,d4
        sub.w   d0,d1
        move.w  d4,d0               | start in the last column
        move.w  d3,d4
        sub.w   d2,d3
        move.w  d4,d2
        add.w   a4,a4
        add.w   a5,a5
        move.w  a4,d4
        mulu    d4,d0
        adda.l  d0,a2
        move.w  a5,d4
        mulu    d4,d2
        adda.l  d2,a3
        move.w  a4,d4               | odd words are other planes, so the
        neg.w   d4                  | direction only changes the increments
        move.w  d4,a4
        move.w  a5,d4
        neg.w   d4
        move.w  d4,a5
        bra.s   8f
7:      move.w  a4,d4
        mulu    d4,d0
        adda.l  d0,a2
        move.w  a5,d4
        mulu    d4,d2
        adda.l  d2,a3

8:      tst.w   d3                  | one word wide: both edges in one mask
        bne.s   9f
        move.w  B_MASK3(a1),d4
        and.w   d4,B_MASK1(a1)

        | Skew byte.  Words read per line are destination words plus the extra
        | first one; if the source has fewer, drop the last read.
9:      move.w  d3,d0
        add.w   d5,d0
        moveq   #0,d2
        cmp.w   d1,d0
        ble.s   10f
        moveq   #0x40,d2
10:     tst.w   d5
        beq.s   11f
        ori.w   #0x80,d2
11:     or.w    (sp)+,d2
        move.b  d2,B_SKEW(a1)

        | Increments
        move.w  a4,d0
        move.w  d0,B_SXINC(a1)
        muls    d1,d0
        sub.w   d0,d6
        move.w  d6,B_SYINC(a1)
        move.w  a5,d0
        move.w  d0,B_DXINC(a1)
        muls    d3,d0
        sub.w   d0,d7
        move.w  d7,B_DYINC(a1)
        addq.w  #1,d3
        move.w  d3,B_XCNT(a1)
        move.b  #2,B_HOP(a1)

        | From here: d1 = planes - 1, d2 = lines per slice, d3 = h,
        | d4 = step to the next source plane, a0 = operations
        move.w  -4(a0),d4           | src planes
        move.w  -2(a0),d1
        subq.w  #1,d1
        cmp.w   -2(a0),d4
        bne.s   12f
        moveq   #2,d4
        bra.s   13f
12:     moveq   #0,d4
13:     move.l  #COPY_SLICE,d2
        divu    d3,d2
        move.w  (sp)+,d3
        move.w  #0xC0,d6

14:     move.b  (a0)+,B_OP(a1)
        move.l  a2,B_SRC(a1)
        move.l  a3,B_DST(a1)
        move.w  d3,d0
15:     cmp.w   d2,d0
        bls.s   16f
        move.w  d2,B_YCNT(a1)
        move.b  d6,B_CTL(a1)
        sub.w   d2,d0
        bra.s   15b
16:     move.w  d0,B_YCNT(a1)
        move.b  d6,B_CTL(a1)
        adda.w  d4,a2
        addq.l  #2,a3
        dbra    d1,14b
        movem.l (sp)+,d2-d7/a2-a6
        rts

        | At worst 12 cycles a word: read source, read and write destination
        .equ    COPY_SLICE,530

| void blit_text(const struct text *t)
| struct text { short x, y, colour, mode; const void *string; short length, wide; }
|
| Draw 1 to 80 characters of the system font, 8x8 in colour and 8x16 in mono,
| at any pixel position.  Modes as for blit_fill, and mode 5 for opaque text
| with the background color in the high byte of `colour`.  The text must already be
| clipped to the screen.  Characters outside 32-127 show as spaces.  They are
| bytes, or words if `wide` is set, as the VDI has them.
|
| Setting up the Blitter costs more than drawing a letter, so the CPU first
| puts the whole string together and the Blitter draws it in one go.  The
| string is built in columns of two characters rather than in lines: movep
| then drops four rows of a letter with one instruction, and the Blitter does
| not mind in which order it has to step through memory.
blit_text:
        move.l  4(sp),a0
        movem.l d2-d7/a2-a6,-(sp)
        bsr.s   build
        bra     5f

| Only put the string together, in text_columns.  a0 = struct text
| A column is two letters wide: 8 words from one to the next, or 16 in mono, and
| a line of it is one word.  Changes d0-d1/a1 only.
text_build:
        movem.l d2-d7/a2-a4,-(sp)
        bsr.s   build
        movem.l (sp)+,d2-d7/a2-a4
        rts

| -> d3 = height, d2 = bytes from one column to the next   keeps a0/a1/a5/a6
build:  lea     text_columns,a3
        move.l  8(a0),a2            | string
        move.w  12(a0),d7           | length
        addq.w  #1,d7
        lsr.w   #1,d7
        subq.w  #1,d7               | pairs - 1
        moveq   #32,d5
        moveq   #96,d6
        tst.w   14(a0)
        bne     6f

        .macro  GLYPH shift,wide
        .ifc    \wide,w
        move.w  (a2)+,d0
        .else
        moveq   #0,d0
        move.b  (a2)+,d0
        .endif
        sub.w   d5,d0
        cmp.w   d6,d0
        blo.s   .Lin\@
        moveq   #0,d0
.Lin\@: lsl.w   #\shift,d0
        .endm

        .macro  BUILD wide
        cmpi.b  #2,sshiftmd.w
        beq.s   4f
        lea     font8x8,a4
1:      GLYPH   3,\wide
        movem.l (a4,d0.w),d0-d1
        movep.l d0,0(a3)
        movep.l d1,8(a3)
        GLYPH   3,\wide
        movem.l (a4,d0.w),d0-d1
        movep.l d0,1(a3)
        movep.l d1,9(a3)
        lea     16(a3),a3
        dbra    d7,1b
        moveq   #8,d3
        moveq   #16,d2
        rts
4:      lea     font8x16,a4
2:      GLYPH   4,\wide
        movem.l (a4,d0.w),d0-d3
        movep.l d0,0(a3)
        movep.l d1,8(a3)
        movep.l d2,16(a3)
        movep.l d3,24(a3)
        GLYPH   4,\wide
        movem.l (a4,d0.w),d0-d3
        movep.l d0,1(a3)
        movep.l d1,9(a3)
        movep.l d2,17(a3)
        movep.l d3,25(a3)
        lea     32(a3),a3
        dbra    d7,2b
        moveq   #16,d3
        moveq   #32,d2
        rts
        .endm
        BUILD   b
6:      BUILD   w

5:      lea     BLT.w,a1
        lea     tables(pc),a6
        moveq   #0,d7
        move.b  sshiftmd.w,d7
        lsl.w   #3,d7
        lea     modes-tables(a6,d7.w),a5
        movem.w (a0),d4-d7          | x y colour mode
        move.w  12(a0),d1           | length

        | Destination
        move.w  (a5)+,d0            | bytes per line
        move.w  d0,a4
        mulu    d0,d5
        move.l  _v_bas_ad.w,a3
        adda.l  d5,a3
        move.w  (a5)+,a0            | planes
        move.w  (a5),a5             | columns to bytes, as a shift
        move.w  d1,d5
        lsl.w   #3,d5
        add.w   d4,d5
        subq.w  #1,d5               | last pixel
        moveq   #15,d0
        and.w   d4,d0               | shift; the source starts at bit 0
        move.w  d0,-(sp)
        add.w   d0,d0
        move.w  left-tables(a6,d0.w),B_MASK1(a1)
        moveq   #15,d0
        and.w   d5,d0
        add.w   d0,d0
        move.w  right-tables(a6,d0.w),d0
        move.w  d0,B_MASK3(a1)
        move.w  #-1,B_MASK2(a1)
        lsr.w   #4,d4
        lsr.w   #4,d5
        sub.w   d4,d5               | destination words - 1
        bne.s   6f
        and.w   d0,B_MASK1(a1)
6:      exg     d4,a4
        move.w  a4,d0
        move.w  d4,a4               | a4 = bytes per line again
        move.w  a5,d4
        lsl.w   d4,d0
        adda.w  d0,a3

        | Source: columns
        subq.w  #1,d1
        lsr.w   #1,d1               | source words - 1
        move.w  (sp)+,d0
        cmp.w   d1,d5
        ble.s   7f
        ori.w   #0x40,d0            | fewer than destination words: no last read
7:      move.b  d0,B_SKEW(a1)
        move.w  d2,B_SXINC(a1)
        mulu    d2,d1
        moveq   #2,d0
        sub.w   d1,d0
        move.w  d0,B_SYINC(a1)

        move.w  a0,d2
        add.w   d2,d2
        move.w  d2,B_DXINC(a1)
        move.w  d5,d0
        mulu    d2,d0
        move.w  a4,d1
        sub.w   d0,d1
        move.w  d1,B_DYINC(a1)
        addq.w  #1,d5
        move.w  d5,B_XCNT(a1)
        move.b  #2,B_HOP(a1)

        add.w   d7,d7
        lea     ops-tables-2(a6,d7.w),a2
        move.w  a0,d1
        subq.w  #1,d1
        move.w  #0xC0,d7
        move.l  #text_columns,d2
        move.w  d6,d4
        lsr.w   #8,d4               | background, for mode 5
8:      moveq   #1,d0
        lsr.w   #1,d6
        bcs.s   9f
        moveq   #0,d0
9:      lsr.w   #1,d4
        bcc.s   10f
        addq.w  #2,d0
10:     move.b  (a2,d0.w),B_OP(a1)
        move.l  d2,B_SRC(a1)
        move.l  a3,B_DST(a1)
        move.w  d3,B_YCNT(a1)
        move.b  d7,B_CTL(a1)
        addq.l  #2,a3
        dbra    d1,8b
        movem.l (sp)+,d2-d7/a2-a6
        rts

        .comm   text_columns,82*16  | 81 letters can be partly visible in 640 pixels
