| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - lines
|
| Level and upright lines are rectangles one pixel wide, so the Blitter draws
| them, dashes included.  Slanted ones are the one thing it cannot do.  The CPU
| draws those with loops made for each color: a pixel at a time when they are
| steep, and a run of pixels at a time when they are shallow.
|
| A line takes the pixels nearest to it.  It is always worked out from left to
| right or from top to bottom, so drawing it backwards gives the same pixels.
| Clipping works out which steps are visible and starts there: nothing is
| tested, or walked over, on the way.

        .include "src/hw.inc"
        .text
        .globl  line

| struct line { short x1, y1, x2, y2, color, mode; unsigned short dashes;
|               short open; short clip[4]; }
        .equ    L_COLOR,    8               | hardware color
        .equ    L_MODE,     10              | as for blit_fill
        .equ    L_DASHES,   12              | 16 pixels, the first one in bit 15
        .equ    L_OPEN,     14              | leave out the last pixel
        .equ    L_CLIP,     16              | x1 y1 x2 y2, inside the screen
        .equ    L_SIZE,     24

        .equ    LONGEST,    16383           | keeps the sums below in 32 bits

| void line(const struct line *l)
line:   move.l  4(sp),a0
        movem.l d2-d7/a2-a6,-(sp)
        move.l  a0,a6
        bsr.s   segment
        movem.l (sp)+,d2-d7/a2-a6
        rts

| a6 = struct line                          uses every register
segment:
        movem.w (a6),d0-d3                  | movem.w makes longs of them
        movem.w L_CLIP(a6),a0-a3
        exg     a1,a2                       | a0 a1 = across, a2 a3 = down
        move.l  d2,d4
        sub.l   d0,d4
        bpl.s   1f
        neg.l   d4                          | d4 = columns
1:      move.l  d3,d5
        sub.l   d1,d5
        bpl.s   2f
        neg.l   d5                          | d5 = lines
2:      cmpi.l  #LONGEST,d4
        bhi     halves
        cmpi.l  #LONGEST,d5
        bhi     halves
        tst.w   d5
        beq     level
        tst.w   d4
        beq     upright

        | From here on: "along" the longer side and "across" it.
        suba.l  a4,a4                       | a4 = 1 if along is down
        cmp.w   d5,d4
        bge.s   3f
        exg     d0,d1
        exg     d2,d3
        exg     d4,d5
        exg     a0,a2
        exg     a1,a3
        addq.w  #1,a4
3:      move.w  L_DASHES(a6),-(sp)
        moveq   #0,d6                       | d6, d7 = first and last step to draw
        move.l  d4,d7
        tst.w   L_OPEN(a6)
        beq.s   4f
        subq.l  #1,d7
4:      cmp.l   d0,d2
        bgt.s   5f
        exg     d0,d2                       | from the other end
        exg     d1,d3
        move.l  d4,d6
        sub.l   d7,d6
        move.l  d4,d7
        bsr     turn

        | Visible steps along
5:      move.l  a0,d2
        sub.l   d0,d2
        cmp.l   d2,d6
        bge.s   6f
        move.l  d2,d6
6:      move.l  a1,d2
        sub.l   d0,d2
        cmp.l   d2,d7
        ble.s   7f
        move.l  d2,d7
7:      | and across: step i is at (2 * i * d5 + d4) / (2 * d4)
        moveq   #1,d2
        cmp.l   d1,d3
        bgt.s   8f
        moveq   #-1,d2
        move.l  d2,a5                       | a5 = direction across
        move.l  d1,d2
        sub.l   a3,d2                       | d2 = places until it is visible
        move.l  d1,d3
        sub.l   a2,d3                       | d3 = places until it is not
        bra.s   9f
8:      move.l  d2,a5
        move.l  a2,d2
        sub.l   d1,d2
        move.l  a3,d3
        sub.l   d1,d3
9:      tst.l   d3
        bmi     nothing
        cmp.l   d5,d2
        bgt     nothing
        tst.l   d2
        ble.s   10f
        add.w   d2,d2                       | first step that gets there
        subq.w  #1,d2
        bsr     reach
        cmp.l   d2,d6
        bge.s   10f
        move.l  d2,d6
10:     cmp.l   d5,d3
        bge.s   11f
        move.w  d3,d2
        add.w   d2,d2                       | last step before it leaves
        addq.w  #1,d2
        bsr     reach
        subq.l  #1,d2
        cmp.l   d2,d7
        ble.s   11f
        move.l  d2,d7
11:     sub.l   d6,d7                       | d7 = steps after the first
        bmi     nothing

        | Where the first step is, and the error there: d3 counts up from below
        | 0 by twice d5 a step, and drops by twice d4 when the line moves across.
        move.w  d4,d3
        tst.w   d6
        beq.s   13f
        moveq   #0,d2
        move.w  d6,d2
        add.w   d5,d5
        mulu    d5,d2
        lsr.w   #1,d5
        add.l   d4,d2
        add.w   d4,d4
        divu    d4,d2
        lsr.w   #1,d4
        move.l  d2,d3
        swap    d3
        cmpa.w  #0,a5
        bge.s   12f
        neg.w   d2
12:     add.w   d2,d1
        add.w   d6,d0
        move.w  (sp),d2
        rol.w   d6,d2
        move.w  d2,(sp)
13:     add.w   d4,d4
        add.w   d5,d5
        sub.w   d4,d3
        move.w  d5,d2                       | d2, d4 = the two amounts

        | Address, step and mask
        move.w  a4,d6
        beq.s   14f
        exg     d0,d1                       | d0 d1 = x y again
14:     bsr     format
        move.w  F_LINE(a3),a1               | bytes per line
        mulu    F_LINE(a3),d1
        move.l  _v_bas_ad.w,a0
        adda.l  d1,a0                       | a0 = start of the line

        | Which loops: a set for every color, and one for XOR
        move.w  L_COLOR(a6),d5
        move.w  L_MODE(a6),d6
        cmpi.w  #3,d6
        bne.s   15f
        move.w  F_COLORS(a3),d5
15:     cmpi.w  #4,d6
        bne.s   16f
        not.w   (sp)                        | reverse draws between the dashes
16:     mulu    #KIND,d5
        move.l  F_KINDS(a3),a2
        adda.w  d5,a2                       | a2 = addresses of the loops
        cmpi.w  #-1,(sp)
        bne     dashed
        addq.l  #2,sp

        move.w  a4,d6
        bne.s   steep
        move.w  a5,d6
        bpl.s   17f
        move.w  a1,d6                       | going up
        neg.w   d6
        move.w  d6,a1
17:     move.w  d2,d6                       | shallow enough for runs?
        add.w   d2,d6
        bcs.s   18f
        add.w   d2,d6
        bcs.s   18f
        cmp.w   d4,d6
        bls     runs
18:     bsr.s   point
        move.l  K_FLAT(a2),a2
        jmp     (a2)
steep:  bsr.s   point
        suba.w  F_WORDS(a3),a1              | drawing has moved past the planes
        move.w  a5,d6
        bmi.s   19f
        move.l  K_RIGHT(a2),a2
        jmp     (a2)
19:     move.l  K_LEFT(a2),a2
        jmp     (a2)

| a0 = line, d0 = x -> a0 = its word, d0 = its bit, d1 = all others
point:  move.w  d0,d5
        lsr.w   #4,d5
        move.w  F_SHIFT(a3),d6
        lsl.w   d6,d5
        adda.w  d5,a0
        moveq   #15,d5
        and.w   d0,d5
        move.w  #0x8000,d0
        lsr.w   d5,d0
        move.w  d0,d1
        not.w   d1
        rts

| -> a3 = the format of the screen          uses d5
format: moveq   #0,d5
        move.b  sshiftmd.w,d5
        mulu    #FORMAT,d5
        lea     formats(pc),a3
        adda.w  d5,a3
        rts
        .equ    F_LINE,0
        .equ    F_COLORS,2
        .equ    F_KINDS,4
        .equ    F_WORDS,8                   | bytes to the next 16 pixels
        .equ    F_SHIFT,10                  | the same as a shift
        .equ    FORMAT,12
formats:
        .word   160,16
        .long   kinds4
        .word   8,3, 160,4
        .long   kinds2
        .word   4,2, 80,2
        .long   kinds1
        .word   2,1

nothing:
        addq.l  #2,sp
        rts

| d2 = 2 * place - 1 -> d2.l = the first step that is there
reach:  mulu    d4,d2
        add.w   d5,d5
        add.l   d5,d2
        subq.l  #1,d2
        divu    d5,d2
        lsr.w   #1,d5
        swap    d2
        clr.w   d2
        swap    d2
        rts

| 4(sp) = dashes seen from the first pixel -> seen from the last, backwards
| d4 = steps between the two
turn:   cmpi.w  #-1,4(sp)
        beq.s   2f
        movem.w d0-d2,-(sp)
        move.w  6+4(sp),d0
        moveq   #15,d1
        and.w   d4,d1
        rol.w   d1,d0
        moveq   #0,d2
        moveq   #16-1,d1
1:      lsr.w   #1,d0
        addx.w  d2,d2
        dbra    d1,1b
        ror.w   #1,d2
        move.w  d2,6+4(sp)
        movem.w (sp)+,d0-d2
2:      rts

| Too long for the arithmetic: draw it in two parts.
halves: add.l   d0,d2
        asr.l   #1,d2
        add.l   d1,d3
        asr.l   #1,d3                       | d2 d3 = the middle
        move.l  d2,d4
        sub.l   d0,d4
        bpl.s   1f
        neg.l   d4
1:      move.l  d3,d5
        sub.l   d1,d5
        bpl.s   2f
        neg.l   d5
2:      cmp.l   d4,d5
        bls.s   3f
        move.l  d5,d4                       | d4 = steps in the first part
3:      move.l  L_CLIP+4(a6),-(sp)
        move.l  L_CLIP(a6),-(sp)
        move.w  #1,-(sp)
        move.w  L_DASHES(a6),-(sp)
        move.l  L_COLOR(a6),-(sp)
        movem.w d2-d3,-(sp)
        move.l  (a6),-(sp)
        movem.w d2-d4,-(sp)
        move.l  a6,-(sp)
        lea     10(sp),a6
        bsr     segment
        move.l  (sp)+,a6
        movem.w (sp)+,d2-d4
        movem.w d2-d3,(sp)
        move.l  4(a6),4(sp)
        move.w  L_OPEN(a6),L_OPEN(sp)
        move.w  L_DASHES(sp),d0
        rol.w   d4,d0
        move.w  d0,L_DASHES(sp)
        move.l  a6,-(sp)
        lea     4(sp),a6
        bsr     segment
        move.l  (sp)+,a6
        lea     L_SIZE(sp),sp
        rts

| ------------------------------------------------- level and upright lines ---

level:  cmp.l   a2,d1
        blt     9f
        cmp.l   a3,d1
        bgt     9f
        move.w  L_DASHES(a6),-(sp)
        moveq   #0,d5                       | pixels left out at the start
        cmp.l   d0,d2
        bge.s   1f
        exg     d0,d2
        bsr     turn
        move.w  L_OPEN(a6),d5
        bra.s   2f
1:      tst.w   L_OPEN(a6)
        beq.s   2f
        subq.l  #1,d2
2:      move.w  (sp)+,d7
        ror.w   d0,d7                       | lined up with the screen
        add.l   d5,d0
        cmp.l   a0,d0
        bge.s   3f
        move.l  a0,d0
3:      cmp.l   a1,d2
        ble.s   4f
        move.l  a1,d2
4:      cmp.l   d0,d2
        blt     9f
        move.l  d1,d3
        cmpi.w  #-1,d7
        beq     solid
        move.w  d7,d6
        swap    d7
        move.w  d6,d7
        .rept   8
        move.l  d7,-(sp)
        .endr
        bra     patterned

upright:
        cmp.l   a0,d0
        blt     9f
        cmp.l   a1,d0
        bgt     9f
        move.w  L_DASHES(a6),-(sp)
        moveq   #0,d6
        cmp.l   d1,d3
        bge.s   1f
        exg     d1,d3
        move.l  d5,d4
        bsr     turn
        move.w  L_OPEN(a6),d6
        bra.s   2f
1:      tst.w   L_OPEN(a6)
        beq.s   2f
        subq.l  #1,d3
2:      move.w  (sp)+,d7
        ror.w   d1,d7
        add.l   d6,d1
        cmp.l   a2,d1
        bge.s   3f
        move.l  a2,d1
3:      cmp.l   a3,d3
        ble.s   4f
        move.l  a3,d3
4:      cmp.l   d1,d3
        blt     9f
        move.l  d0,d2
        cmpi.w  #-1,d7
        beq     solid
        moveq   #16-1,d6                    | whole lines of the pattern
5:      lsr.w   #1,d7
        scs     d5
        ext.w   d5
        move.w  d5,-(sp)
        dbra    d6,5b
patterned:
        move.l  sp,a0
        bsr.s   box
        lea     32(sp),sp
9:      rts
solid:  suba.l  a0,a0
| Rectangle d0-d3 with pattern a0
box:    move.l  a0,-(sp)
        move.l  L_COLOR(a6),-(sp)           | and mode
        movem.w d0-d3,-(sp)
        pea     (sp)
        bsr     blit_fill
        lea     20(sp),sp
        rts

| ----------------------------------------------------------------- shallow ---

| Runs of pixels on one line.  d0 = x, d3 = error, d2 d4 = its steps, d7 = steps,
| a0 = line, a1 = to the next one, a2 = loops
| `rest` is how far the end of a run lies past the exact place.
runs:   moveq   #0,d6
        move.w  d4,d6
        divu    d2,d6
        move.w  d6,a3                       | a3 = pixels in a run, or one less
        swap    d6
        move.w  d6,a4                       | a4 = what is left over
        neg.w   d3
        moveq   #0,d6
        move.w  d3,d6
        moveq   #0,d5
        move.w  d2,d5
        subq.w  #1,d5
        add.l   d5,d6
        divu    d2,d6                       | d6 = pixels in the first run
        swap    d6
        sub.w   d6,d5                       | d5 = rest
        swap    d6
        move.w  d2,a6
        lea     edges(pc),a5
        move.l  K_RUNS(a2),a2
        jmp     (a2)

edges:  .word   0xFFFF,0x7FFF,0x3FFF,0x1FFF,0x0FFF,0x07FF,0x03FF,0x01FF
        .word   0x00FF,0x007F,0x003F,0x001F,0x000F,0x0007,0x0003,0x0001
        .word   0x8000,0xC000,0xE000,0xF000,0xF800,0xFC00,0xFE00,0xFF00
        .word   0xFF80,0xFFC0,0xFFE0,0xFFF0,0xFFF8,0xFFFC,0xFFFE,0xFFFF

| ------------------------------------------------------------------ dashed ---

| One loop for each direction.  A dash and a gap are jumped to and jump back.
dashed: move.w  L_MODE(a6),d6
        cmpi.w  #1,d6
        beq.s   1f
        tst.w   (sp)
        beq     nothing
1:      bsr     point
        cmpi.w  #1,L_MODE(a6)
        bne.s   2f
        move.l  F_KINDS(a3),a6              | gaps show the background
        move.l  K_POINT(a6),a6
        bra.s   3f
2:      lea     gap(pc),a6
3:      move.w  (sp)+,d6                    | d6 = dashes
        move.w  a5,d5
        move.w  F_WORDS(a3),a5
        move.l  K_POINT(a2),a3
        exg     d5,a4                       | a4 = direction, d5 = 1 if steep
        tst.w   d5
        beq.s   5f
        suba.w  a5,a1
        move.w  a4,d5
        lea     down_right(pc),a4
        tst.w   d5
        bpl.s   4f
        lea     down_left(pc),a4
4:      bra.s   7f
5:      move.w  a4,d5
        bpl.s   6f
        move.w  a1,d5
        neg.w   d5
        move.w  d5,a1
6:      lea     level_right(pc),a4
7:      move.l  a4,a2
dash:   rol.w   #1,d6
        bcc.s   8f
        jmp     (a3)
8:      jmp     (a6)
gap:    adda.w  a5,a0
        jmp     (a2)

down_right:
        adda.w  a1,a0
        add.w   d2,d3
        bmi.s   1f
        sub.w   d4,d3
        ror.w   #1,d1
        ror.w   #1,d0
        bcc.s   1f
        adda.w  a5,a0
1:      dbra    d7,dash
        rts
down_left:
        adda.w  a1,a0
        add.w   d2,d3
        bmi.s   1f
        sub.w   d4,d3
        rol.w   #1,d1
        rol.w   #1,d0
        bcc.s   1f
        suba.w  a5,a0
1:      dbra    d7,dash
        rts
level_right:
        ror.w   #1,d1
        ror.w   #1,d0
        bcs.s   1f                          | the next word: already there
        suba.w  a5,a0
1:      add.w   d2,d3
        bmi.s   2f
        sub.w   d4,d3
        adda.w  a1,a0
2:      dbra    d7,dash
        rts

| ------------------------------------------------------- loops, color by color ---

| One word in every plane.  color -1 is XOR; \bits to change, \others = not bits
        .macro  WORD planes,color,bits,others,at
        .set    plane,0
        .rept   \planes
        .if     \color<0
        eor.w   \bits,(\at)+
        .else
        .if     (\color>>plane)&1
        or.w    \bits,(\at)+
        .else
        and.w   \others,(\at)+
        .endif
        .endif
        .set    plane,plane+1
        .endr
        .endm
| Sixteen pixels
        .macro  WHOLE planes,color,at
        .set    plane,0
        .rept   \planes
        .if     \color<0
        not.w   (\at)+
        .else
        .if     (\color>>plane)&1
        move.w  #-1,(\at)+
        .else
        move.w  #0,(\at)+
        .endif
        .endif
        .set    plane,plane+1
        .endr
        .endm
| Turn the bits, and the others if this color needs them
        .macro  TURN how,planes,color
        .if     \color>=0
        .if     \color<(1<<\planes)-1
        \how    #1,d1
        .endif
        .endif
        \how    #1,d0
        .endm

        .macro  LOOPS planes,color,shift
.Lright\@:
        WORD    \planes,\color,d0,d1,a0
        adda.w  a1,a0
        add.w   d2,d3
        bmi.s   1f
        sub.w   d4,d3
        TURN    ror.w,\planes,\color
        bcc.s   1f
        addq.l  #2*\planes,a0
1:      dbra    d7,.Lright\@
        rts
.Lleft\@:
        WORD    \planes,\color,d0,d1,a0
        adda.w  a1,a0
        add.w   d2,d3
        bmi.s   1f
        sub.w   d4,d3
        TURN    rol.w,\planes,\color
        bcc.s   1f
        subq.l  #2*\planes,a0
1:      dbra    d7,.Lleft\@
        rts
.Lflat\@:
        WORD    \planes,\color,d0,d1,a0
        TURN    ror.w,\planes,\color
        bcs.s   1f
        subq.l  #2*\planes,a0
1:      add.w   d2,d3
        bmi.s   2f
        sub.w   d4,d3
        adda.w  a1,a0
2:      dbra    d7,.Lflat\@
        rts
.Lpoint\@:
        WORD    \planes,\color,d0,d1,a0
        jmp     (a2)
.Lruns\@:
        cmp.w   d7,d6
        bls.s   1f
        move.w  d7,d6                       | the last one ends with the line
        addq.w  #1,d6
1:      move.w  d0,d1
        lsr.w   #4,d1
        move.w  d0,d3
        add.w   d6,d3
        subq.w  #1,d3
        move.w  d3,d4
        lsr.w   #4,d4
        sub.w   d1,d4                       | d4 = words - 1
        lsl.w   #\shift,d1
        lea     (a0,d1.w),a2
        moveq   #15,d1
        and.w   d0,d1
        add.w   d1,d1
        move.w  (a5,d1.w),d1                | d1 = left edge
        andi.w  #15,d3
        add.w   d3,d3
        move.w  32(a5,d3.w),d3              | d3 = right edge
        subq.w  #1,d4
        bmi.s   4f
        move.w  d1,d2
        not.w   d2
        WORD    \planes,\color,d1,d2,a2
        bra.s   3f
2:      WHOLE   \planes,\color,a2
3:      dbra    d4,2b
        bra.s   5f
4:      and.w   d1,d3
5:      move.w  d3,d2
        not.w   d2
        WORD    \planes,\color,d3,d2,a2

        sub.w   d6,d7
        bmi.s   7f
        add.w   d6,d0
        adda.w  a1,a0
        move.w  a3,d6
        sub.w   a4,d5
        bpl     .Lruns\@
        add.w   a6,d5
        addq.w  #1,d6
        bra     .Lruns\@
7:      rts
        .section .rodata
        .long   .Lright\@,.Lleft\@,.Lflat\@,.Lruns\@,.Lpoint\@
        .text
        .endm
        .equ    K_RIGHT,0
        .equ    K_LEFT,4
        .equ    K_FLAT,8
        .equ    K_RUNS,12
        .equ    K_POINT,16
        .equ    KIND,20

        .section .rodata
        .even
kinds4: .text
        .irp    color,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,-1
        LOOPS   4,\color,3
        .endr
        .section .rodata
kinds2: .text
        .irp    color,0,1,2,3,-1
        LOOPS   2,\color,2
        .endr
        .section .rodata
kinds1: .text
        .irp    color,0,1,-1
        LOOPS   1,\color,1
        .endr
