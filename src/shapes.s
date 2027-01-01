| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - VDI: filled areas and round shapes
|
| Both are worked out a row at a time, and every row is what a rectangle is: clipped
| first, then filled by the Blitter with the pattern, the color and the writing mode.
| No pixel is drawn twice, so XOR works.  Written from the published VDI documentation.
|
| A filled area takes, in every row, the pixels from one crossing with its outline to
| the next.  A crossing is the pixel nearest to where the line is in that row.  The rows
| go from the highest corner to the one above the lowest; the outline, if there is one,
| is drawn afterwards with lines.  Each line of the outline is worked out once and then
| steps from row to row with additions only.
|
| A round shape is a rectangle with quarters of an ellipse at its corners; for a circle
| and an ellipse the rectangle is one pixel.  A pixel belongs to the ellipse if its middle
| is inside the one that is half a pixel larger all around, so a radius of 6 gives 13
| pixels.  Its outline is every pixel of it that has a neighbor outside, above, below,
| left or right.
|
| Coordinates may be from -16383 to 16383, and a radius up to 1023.

        .include "src/hw.inc"
        .include "src/vdi.inc"
        .text
        .globl  shapes_fillarea,shapes_round,shapes_pixel,sines

        .equ    MOST,       512         | corners; they have the 8 KB below _membot
        .equ    ROOM,       0x2000

        | A line of the outline, from the top down
        .equ    E_TOP,      0           | first row
        .equ    E_BOT,      2           | the row after the last
        .equ    E_X,        4           | where it is in this row
        .equ    E_Q,        6           | whole pixels to the next row
        .equ    E_R2,       8           | twice the rest of that
        .equ    E_DY2,      10          | twice the rows
        .equ    E_REM,      12          | what has added up
        .equ    E_SIZE,     14

        .equ    P_Y,        -2          | this row
        .equ    P_END,      -4          | the last one
        .equ    P_N,        -6          | corners
        .equ    P_EDGES,    -8
        .equ    P_PTS,      -12
        .equ    P_XEND,     -16
        .equ    P_ROWS,     -48         | what its rows share; see blit.s

| void v_fillarea(short handle, short count, short points[])
| a1 = workstation, a2 = contrl, a4 = ptsin
shapes_fillarea:
        move.l  a1,a5
        move.w  2(a2),d7
        beq     9f
        cmpi.w  #MOST,d7
        bhi     9f
        link    a6,#-48
        move.l  _membot.w,a3
        lea     -ROOM(a3),a3            | a3 = the lines
        move.w  d7,P_N(a6)
        move.l  a4,P_PTS(a6)

        | the rows it has
        move.l  a4,a0
        move.w  d7,d0
        subq.w  #1,d0
        move.w  2(a0),d3
        move.w  d3,d4
1:      move.w  2(a0),d1
        addq.l  #4,a0
        cmp.w   d3,d1
        bge     2f
        move.w  d1,d3
2:      cmp.w   d4,d1
        ble     3f
        move.w  d1,d4
3:      dbra    d0,1b
        subq.w  #1,d4                   | the lowest row is the outline's
        cmp.w   W_Y1(a5),d3
        bge     4f
        move.w  W_Y1(a5),d3
4:      cmp.w   W_Y2(a5),d4
        ble     5f
        move.w  W_Y2(a5),d4
5:      cmp.w   d3,d4
        blt     outline
        move.w  d3,P_Y(a6)
        move.w  d4,P_END(a6)
        move.l  W_X1(a5),P_ROWS(a6)
        move.l  W_X2(a5),P_ROWS+4(a6)
        movem.w d3-d4,-(sp)
        jsr     vdi_how
        lea     P_ROWS(a6),a0
        jsr     rows_begin
        movem.w (sp)+,d3-d4
        move.l  P_PTS(a6),a4

        | the lines that cross these rows; d3 = the first row
        move.l  a4,a0
        move.l  a3,a1
        moveq   #0,d6
        subq.w  #1,d7
10:     movem.w (a0)+,d0-d1             | from
        move.l  a0,a2
        tst.w   d7
        bne     11f
        move.l  a4,a2                   | the last corner goes back to the first
11:     movem.w (a2),d2/d4              | to
        cmp.w   d1,d4
        beq     19f                     | level: the rows above and below have it
        bgt     12f
        exg     d0,d2
        exg     d1,d4
12:     cmp.w   P_END(a6),d1
        bgt     19f                     | all of it is below
        cmp.w   d3,d4
        ble     19f                     | or above
        move.w  d1,E_TOP(a1)
        move.w  d4,E_BOT(a1)
        sub.w   d1,d4                   | d4 = rows
        sub.l   d0,d2                   | d2 = columns, to the left or to the right
        divs    d4,d2
        move.w  d2,d5
        swap    d2
        tst.w   d2
        bpl     13f
        subq.w  #1,d5                   | whole steps go down, the rest goes up
        add.w   d4,d2
13:     add.w   d2,d2
        move.w  d5,E_Q(a1)
        move.w  d2,E_R2(a1)
        move.w  d4,E_REM(a1)            | half a pixel: the nearest one counts
        add.w   d4,d4
        move.w  d4,E_DY2(a1)
        move.w  d3,d5
        sub.w   d1,d5                   | rows above the first one: all in one step
        ble     14f
        move.w  E_Q(a1),d1
        muls    d5,d1
        add.w   d1,d0
        mulu    d2,d5
        moveq   #0,d1
        move.w  E_REM(a1),d1
        add.l   d1,d5
        divu    d4,d5
        add.w   d5,d0
        swap    d5
        move.w  d5,E_REM(a1)
14:     move.w  d0,E_X(a1)
        lea     E_SIZE(a1),a1
        addq.w  #1,d6
19:     dbra    d7,10b
        move.w  d6,P_EDGES(a6)
        beq     outline

        | row by row: the crossings in order, then from each to the next
20:     move.w  P_Y(a6),d7
        move.l  a3,a0
        lea     MOST*E_SIZE(a3),a2      | a2 = crossings, a1 = behind the last
        move.l  a2,a1
        move.w  P_EDGES(a6),d6
        subq.w  #1,d6
21:     cmp.w   (a0),d7
        blt     26f
        cmp.w   E_BOT(a0),d7
        bge     26f
        move.w  E_X(a0),d0
        move.l  a1,a4
22:     cmpa.l  a2,a4
        bls     23f
        move.w  -2(a4),d1
        cmp.w   d0,d1
        ble     23f
        move.w  d1,(a4)
        subq.l  #2,a4
        bra     22b
23:     move.w  d0,(a4)
        addq.l  #2,a1
        move.w  E_Q(a0),d1              | where it is in the next row
        add.w   d1,E_X(a0)
        move.w  E_R2(a0),d1
        add.w   d1,E_REM(a0)
        bcs     24f
        move.w  E_DY2(a0),d1
        cmp.w   E_REM(a0),d1
        bhi     26f
24:     move.w  E_DY2(a0),d1
        sub.w   d1,E_REM(a0)
        addq.w  #1,E_X(a0)
26:     lea     E_SIZE(a0),a0
        dbra    d6,21b
        move.l  a1,P_XEND(a6)
27:     cmpa.l  P_XEND(a6),a2
        bhs     28f
        move.w  (a2)+,d0
        move.w  (a2)+,d2
        move.w  d7,d1
        lea     P_ROWS(a6),a0
        jsr     rows_span
        bra     27b
28:     addq.w  #1,d7
        move.w  d7,P_Y(a6)
        cmp.w   P_END(a6),d7
        ble     20b

        | The outline: lines in the fill color.  With XOR each corner is drawn once.
outline:
        tst.w   W_EDGE(a5)
        beq     8f
        move.w  W_MODE(a5),d0
        cmpi.w  #4,d0
        beq     8f                      | reverse: a solid line draws nothing
        move.l  P_PTS(a6),a4
        move.l  W_X2(a5),-(sp)
        move.l  W_X1(a5),-(sp)
        clr.w   -(sp)
        move.w  #-1,-(sp)
        move.w  d0,-(sp)
        move.w  W_FCOLOR(a5),-(sp)
        subq.l  #8,sp
        cmpi.w  #3,d0
        bne     1f
        move.w  #1,14(sp)
1:      move.w  P_N(a6),d7
        subq.w  #1,d7
        move.l  a4,a3
2:      move.l  (a4)+,(sp)
        move.l  a4,a0
        tst.w   d7
        bne     3f
        move.l  a3,a0
3:      move.l  (a0),4(sp)
        move.w  #-1,12(sp)
        pea     (sp)
        jsr     line
        addq.l  #4,sp
        dbra    d7,2b
        lea     24(sp),sp
8:      unlk    a6
9:      rts

| ------------------------------------------------------------ round shapes ---

        .equ    R_XL,       -2          | the rectangle in the middle
        .equ    R_XR,       -4
        .equ    R_YT,       -6
        .equ    R_YB,       -8
        .equ    R_A,        -10         | the ellipse: half its width and height
        .equ    R_B,        -12
        .equ    R_STYLE,    -14         | 0 whole rows, 1 outline and inside, 2 outline, 3 nothing
        .equ    R_ESKIP,    -16         | the outline is left out
        .equ    R_COLOR,    -18         | of the outline
        .equ    R_MODE,     -20
        .equ    R_W,        -22         | how far the ellipse goes in this row
        .equ    R_WP,       -24         | and in the one before, further out; -1 = there is none
        .equ    R_DY,       -26         | rows from the middle
        .equ    R_E,        -28         | where the outline begins in this row; -1 = all of it
        .equ    R_Y1,       -30         | the rows that are drawn
        .equ    R_Y2,       -32
        .equ    R_B8,       -36         | 8 B^2
        .equ    R_A8,       -40         | 8 A^2
        .equ    R_PN,       -48         | 64 bits each: 4 B^2 (w + 1)^2
        .equ    R_Q,        -56         | A^2 (B^2 - 4 dy^2)
        .equ    R_D,        -64         | 4 B^2 (2w + 1)
        .equ    R_EE,       -72         | 4 A^2 (2 dy - 1)
        .equ    R_IN,       -104        | what the rows inside share, and those of the outline
        .equ    R_OUT,      -136
        .equ    R_SIZE,     136

| Generalized drawing primitives 2 to 9.  a1 = workstation, a2 = contrl, a3 = intin, a4 = ptsin
shapes_round:
        move.l  a1,a5
        move.w  10(a2),d0
        cmpi.w  #4,d0
        beq     circle
        cmpi.w  #5,d0
        beq     ellipse
        cmpi.w  #8,d0
        beq     rounded
        cmpi.w  #9,d0
        beq     rounded
        cmpi.w  #2,d0
        beq     arc
        cmpi.w  #3,d0
        beq     arc
        cmpi.w  #6,d0
        beq     arc
        cmpi.w  #7,d0
        beq     arc
        jmp     vdi_missing

| void v_circle(short handle, short x, short y, short radius)
| As round as the monitor shows it: the radius is in columns.
circle: link    a6,#-R_SIZE
        move.w  8(a4),d0
        bsr     radius
        move.w  d0,R_A(a6)
        bsr     aspect
        move.w  d0,R_B(a6)
        bra     1f
| void v_ellipse(short handle, short x, short y, short xradius, short yradius)
ellipse:
        link    a6,#-R_SIZE
        move.w  4(a4),d0
        bsr     radius
        move.w  d0,R_A(a6)
        move.w  6(a4),d0
        bsr     radius
        move.w  d0,R_B(a6)
1:      move.w  (a4),d0
        move.w  d0,R_XL(a6)
        move.w  d0,R_XR(a6)
        move.w  2(a4),d0
        move.w  d0,R_YT(a6)
        move.w  d0,R_YB(a6)
        bsr     fill_style
        bsr     round
        unlk    a6
        rts

| void v_rbox(short handle, short corners[4])       the outline, with the line color
| void v_rfbox(short handle, short corners[4])      filled
| The corners are as round as the screen is wide: 5 columns of 320, 10 of 640.
rounded:
        link    a6,#-R_SIZE
        movem.w (a4),d0-d3
        cmp.w   d0,d2
        bge     1f
        exg     d0,d2
1:      cmp.w   d1,d3
        bge     2f
        exg     d1,d3
2:      moveq   #5,d4
        tst.b   sshiftmd.w
        beq     3f
        moveq   #10,d4
3:      move.w  d0,d6
        move.w  d4,d0
        bsr     aspect                  | d0 = as high as that
        move.w  d0,d5
        move.w  d6,d0
        move.w  d2,d6
        sub.w   d0,d6
        lsr.w   #1,d6                   | not more than half the box
        cmp.w   d6,d4
        bls     4f
        move.w  d6,d4
4:      move.w  d3,d6
        sub.w   d1,d6
        lsr.w   #1,d6
        cmp.w   d6,d5
        bls     5f
        move.w  d6,d5
5:      add.w   d4,d0
        sub.w   d4,d2
        add.w   d5,d1
        sub.w   d5,d3
        movem.w d4-d5,-(sp)
        move.w  (sp)+,R_A(a6)
        move.w  (sp)+,R_B(a6)
        move.w  d0,R_XL(a6)
        move.w  d2,R_XR(a6)
        move.w  d1,R_YT(a6)
        move.w  d3,R_YB(a6)
        cmpi.w  #9,10(a2)
        beq     6f
        move.w  W_LCOLOR(a5),R_COLOR(a6)
        move.w  W_MODE(a5),d0
        move.w  d0,R_MODE(a6)
        clr.w   R_ESKIP(a6)
        move.w  #2,R_STYLE(a6)
        cmpi.w  #4,d0
        bne     7f
        move.w  #3,R_STYLE(a6)          | reverse: a solid line draws nothing
        bra     7f
6:      bsr     fill_style
7:      bsr     round
        unlk    a6
        rts

| d0 = a radius as the program gave it -> as it is used
radius: tst.w   d0
        bpl     1f
        neg.w   d0
1:      cmpi.w  #1023,d0
        bls     2f
        move.w  #1023,d0
2:      rts

| d0 = columns -> d0 = the rows that are as long on the monitor
aspect: move.w  d1,-(sp)
        moveq   #0,d1
        move.b  sshiftmd.w,d1
        add.w   d1,d1
        move.w  widths(pc,d1.w),d1
        mulu    d1,d0
        addi.l  #186,d0
        divu    #372,d0
        move.w  (sp)+,d1
        rts
widths: .word   338,169,372             | of a pixel, in micrometers; all are 372 high

| How a filled shape is drawn, as v_bar does it
fill_style:
        move.w  W_FCOLOR(a5),R_COLOR(a6)
        move.w  W_MODE(a5),d0
        move.w  d0,R_MODE(a6)
        clr.w   R_ESKIP(a6)
        clr.w   R_STYLE(a6)
        tst.w   W_EDGE(a5)
        beq     9f
        cmpi.w  #1,W_INTERIOR(a5)
        beq     9f                      | a solid shape is its own outline
        move.w  #1,R_STYLE(a6)
        cmpi.w  #4,d0
        bne     9f
        move.w  #1,R_ESKIP(a6)
9:      rts

| Draw the shape in the frame of a6, for workstation a5.
| A pixel belongs to the ellipse if its middle is inside the one that is half a pixel
| larger all around: with A = 2a + 1 and B = 2b + 1, pixel w of row dy is in it if
| 4 B^2 w^2 <= A^2 (B^2 - 4 dy^2).  From the top row to the middle, w grows while that
| holds for w + 1; both sides are kept up to date with additions.
round:  move.w  R_B(a6),d0
        add.w   d0,d0
        addq.w  #1,d0
        mulu    d0,d0
        lsl.l   #2,d0                   | 4 B^2, which is the left side for w = 1
        clr.l   R_PN(a6)
        move.l  d0,R_PN+4(a6)
        clr.l   R_D(a6)
        move.l  d0,R_D+4(a6)
        add.l   d0,d0
        move.l  d0,R_B8(a6)
        move.w  R_A(a6),d0
        add.w   d0,d0
        addq.w  #1,d0
        mulu    d0,d0                   | A^2
        move.l  d0,d4
        move.l  d0,d1
        lsl.l   #3,d1
        move.l  d1,R_A8(a6)
        move.w  R_B(a6),d1
        lsl.w   #2,d1
        addq.w  #1,d1                   | the right side in the top row: A^2 (4b + 1)
        bsr     wide
        move.l  d3,R_Q(a6)
        move.l  d0,R_Q+4(a6)
        move.l  d4,d0
        move.w  R_B(a6),d1
        lsl.w   #3,d1
        subq.w  #4,d1                   | and what the next row adds: A^2 (8b - 4)
        bsr     wide
        move.l  d3,R_EE(a6)
        move.l  d0,R_EE+4(a6)
        clr.w   R_W(a6)
        move.w  #-1,R_WP(a6)
        move.w  R_B(a6),R_DY(a6)
        move.l  W_X1(a5),d0
        move.l  W_X2(a5),d1
        move.l  d0,R_IN(a6)
        move.l  d1,R_IN+4(a6)
        move.l  d0,R_OUT(a6)
        move.l  d1,R_OUT+4(a6)
        jsr     vdi_how
        lea     R_IN(a6),a0
        jsr     rows_begin
        move.w  R_COLOR(a6),d4
        move.w  R_MODE(a6),d5
        tst.w   R_ESKIP(a6)
        beq     1f
        moveq   #0,d5
1:      moveq   #0,d6
        lea     R_OUT(a6),a0
        jsr     rows_begin

rows:   move.w  R_W(a6),d7
        move.w  R_A(a6),d6
        movem.l R_PN(a6),d0-d1
        movem.l R_Q(a6),d2-d3
        movem.l R_D(a6),d4-d5
1:      cmp.w   d6,d7
        bge     4f
        cmp.l   d2,d0
        bhi     4f
        blo     2f
        cmp.l   d3,d1
        bhi     4f
2:      addq.w  #1,d7
        add.l   R_B8(a6),d5
        bcc     3f
        addq.l  #1,d4
3:      add.l   d5,d1
        bcc     31f
        addq.l  #1,d0
31:     add.l   d4,d0
        bra     1b
4:      move.w  d7,R_W(a6)
        movem.l d0-d1,R_PN(a6)
        movem.l d4-d5,R_D(a6)

        bsr     outline_from
        tst.w   R_DY(a6)
        beq     middle
        move.w  R_YT(a6),d1
        sub.w   R_DY(a6),d1
        move.w  d1,d3
        bsr     band
        move.w  R_YB(a6),d1
        add.w   R_DY(a6),d1
        move.w  d1,d3
        bsr     band
        move.w  R_W(a6),R_WP(a6)
        movem.l R_Q(a6),d0-d1
        movem.l R_EE(a6),d2-d3
        add.l   d3,d1
        bcc     5f
        addq.l  #1,d0
5:      add.l   d2,d0
        movem.l d0-d1,R_Q(a6)
        sub.l   R_A8(a6),d3
        bcc     6f
        subq.l  #1,d2
6:      movem.l d2-d3,R_EE(a6)
        subq.w  #1,R_DY(a6)
        bra     rows

        | the rows of the rectangle: its first, its last, and all between them at once
middle: move.w  R_YT(a6),d1
        move.w  d1,d3
        bsr     band
        move.w  R_YB(a6),d1
        cmp.w   R_YT(a6),d1
        beq     9f
        move.w  d1,d3
        bsr     band
        move.w  R_YT(a6),d1
        addq.w  #1,d1
        move.w  R_YB(a6),d3
        subq.w  #1,d3
        cmp.w   d1,d3
        blt     9f
        move.w  R_A(a6),R_E(a6)         | only the pixel at each end has a neighbor outside
        bsr     band
9:      rts

| d0.l * d1.w -> d3:d0, 64 bits      changes d2
wide:   move.l  d0,d2
        swap    d2
        mulu    d1,d2                   | the upper half
        mulu    d1,d0
        move.l  d2,d3
        clr.w   d3
        swap    d3
        swap    d2
        clr.w   d2
        add.l   d2,d0
        moveq   #0,d2
        addx.l  d2,d3
        rts

| Where the outline begins in a row: one pixel further than the row before goes.
outline_from:
        move.w  R_WP(a6),d0
        bmi     2f
        addq.w  #1,d0
        cmp.w   R_W(a6),d0
        ble     1f
        move.w  R_W(a6),d0
1:      move.w  d0,R_E(a6)
        rts
2:      move.w  #-1,R_E(a6)
        rts

| Rows d1 to d3: the outline on both sides and what is between.  One row goes the
| short way; several at once are rectangles.
band:   cmp.w   d1,d3
        bne     block
        move.w  d1,R_Y1(a6)
        move.w  R_XL(a6),d0
        sub.w   R_W(a6),d0
        move.w  R_XR(a6),d2
        add.w   R_W(a6),d2
        move.w  R_STYLE(a6),d4
        beq     inside
        cmpi.w  #3,d4
        beq     9f
        move.w  R_E(a6),d4
        bmi     rim                     | all of it is outline
        bne     1f
        move.w  R_XL(a6),d5
        cmp.w   R_XR(a6),d5
        beq     rim                     | both sides meet in one column
1:      move.w  R_XL(a6),d2
        sub.w   d4,d2
        bsr     rim                     | left
        move.w  R_XR(a6),d0
        move.w  d0,d2
        add.w   R_E(a6),d0
        add.w   R_W(a6),d2
        move.w  R_Y1(a6),d1
        bsr     rim                     | right
        cmpi.w  #1,R_STYLE(a6)
        bne     9f
        move.w  R_XL(a6),d0
        sub.w   R_E(a6),d0
        addq.w  #1,d0
        move.w  R_XR(a6),d2
        add.w   R_E(a6),d2
        subq.w  #1,d2
        move.w  R_Y1(a6),d1
inside: lea     R_IN(a6),a0
        jmp     rows_span
rim:    lea     R_OUT(a6),a0
        jmp     rows_span

block:  cmp.w   W_Y2(a5),d1
        bgt     9f
        cmp.w   W_Y1(a5),d3
        blt     9f
        move.w  d1,R_Y1(a6)
        move.w  d3,R_Y2(a6)
        move.w  R_XL(a6),d0
        sub.w   R_W(a6),d0
        move.w  R_XR(a6),d2
        add.w   R_W(a6),d2
        move.w  R_STYLE(a6),d4
        beq     7f
        cmpi.w  #3,d4
        beq     9f
        move.w  R_E(a6),d4
        bmi     edge                    | all of it is outline
        bne     1f
        move.w  R_XL(a6),d5
        cmp.w   R_XR(a6),d5
        beq     edge                    | both sides meet in one column
1:      move.w  R_XL(a6),d2
        sub.w   d4,d2
        bsr     edge                    | left
        move.w  R_XR(a6),d0
        move.w  d0,d2
        add.w   R_E(a6),d0
        add.w   R_W(a6),d2
        bsr     edge                    | right
        cmpi.w  #1,R_STYLE(a6)
        bne     9f
        move.w  R_XL(a6),d0
        sub.w   R_E(a6),d0
        addq.w  #1,d0
        move.w  R_XR(a6),d2
        add.w   R_E(a6),d2
        subq.w  #1,d2
        cmp.w   d0,d2
        blt     9f
        move.w  R_Y1(a6),d1
        move.w  R_Y2(a6),d3
7:      jmp     vdi_area
edge:   tst.w   R_ESKIP(a6)
        bne     9f
        move.w  R_Y1(a6),d1
        move.w  R_Y2(a6),d3
        move.w  R_COLOR(a6),d4
        move.w  R_MODE(a6),d5
        moveq   #0,d6
        jmp     vdi_fill
9:      rts

| ----------------------------------------------------------- arcs and pies ---

| An arc is a line through points on the ellipse, and a pie is the filled area with
| those points and the middle as its corners.  So arcs have the line's type, and pies
| the pattern and the outline of a filled area.  All the way round there are
| 16 + half the larger radius steps, at most 120; then the line is nowhere a fifth of
| a pixel from the ellipse.  Angles are tenths of a degree, counted against the clock
| from the right; the arc goes from the first to the second, and all the way round
| if they are the same.
        .equ    A_MOST,     122         | points: the middle, and 121 on the arc
        .equ    A_ID,       -2
        .equ    A_X,        -4
        .equ    A_Y,        -6
        .equ    A_A,        -8
        .equ    A_B,        -10
        .equ    A_PTS,      -12-4*A_MOST
        .equ    A_SIZE,     12+4*A_MOST

| void v_arc(short handle, short x, short y, short radius, short from, short to)
| void v_pieslice(...)                                 the same, filled
| void v_ellarc(short handle, short x, short y, short xradius, short yradius, short from, short to)
| void v_ellpie(...)                                   the same, filled
arc:    link    a6,#-A_SIZE
        move.w  d0,A_ID(a6)
        move.w  (a4),A_X(a6)
        move.w  2(a4),A_Y(a6)
        btst    #2,d0
        bne     1f
        move.w  12(a4),d0               | a circle: as round as the monitor shows it
        bsr     radius
        move.w  d0,A_A(a6)
        bsr     aspect
        move.w  d0,A_B(a6)
        bra     2f
1:      move.w  4(a4),d0
        bsr     radius
        move.w  d0,A_A(a6)
        move.w  6(a4),d0
        bsr     radius
        move.w  d0,A_B(a6)
2:      move.w  (a3),d0
        bsr     turn
        move.w  d0,d6                   | d6 = where it begins
        move.w  2(a3),d0
        bsr     turn
        sub.w   d6,d0
        bgt     3f
        addi.w  #3600,d0
3:      move.w  d0,d5                   | d5 = how far it goes, 1 to 3600
        move.w  A_A(a6),d0
        cmp.w   A_B(a6),d0
        bge     4f
        move.w  A_B(a6),d0
4:      lsr.w   #1,d0
        addi.w  #16,d0
        cmpi.w  #120,d0
        bls     5f
        moveq   #120,d0
5:      mulu    d5,d0
        addi.l  #3599,d0
        divu    #3600,d0
        move.w  d0,d7                   | d7 = steps, at least 1

        lea     A_PTS(a6),a0
        btst    #0,A_ID+1(a6)
        beq     6f
        move.w  A_X(a6),(a0)+           | a pie begins in the middle
        move.w  A_Y(a6),(a0)+
6:      moveq   #0,d4
        moveq   #15,d1
7:      move.w  d4,d0
        mulu    d5,d0
        divu    d7,d0
        add.w   d6,d0                   | the angle of this point
        cmpi.w  #3600,d0
        blo     8f
        subi.w  #3600,d0
8:      move.w  d0,d3
        addi.w  #900,d0                 | the cosine is the sine a quarter further
        cmpi.w  #3600,d0
        blo     9f
        subi.w  #3600,d0
9:      bsr     sine
        muls    A_A(a6),d0
        addi.l  #16384,d0
        asr.l   d1,d0
        add.w   A_X(a6),d0
        move.w  d0,(a0)+
        move.w  d3,d0
        bsr     sine
        muls    A_B(a6),d0
        addi.l  #16384,d0
        asr.l   d1,d0
        neg.w   d0                      | up is less
        add.w   A_Y(a6),d0
        move.w  d0,(a0)+
        addq.w  #1,d4
        cmp.w   d7,d4
        bls     7b

        addq.w  #1,d7                   | points
        lea     A_PTS(a6),a4
        move.l  a5,a1
        btst    #0,A_ID+1(a6)
        bne     10f
        move.w  d7,-(sp)                | what v_pline reads of contrl
        clr.w   -(sp)
        move.l  sp,a2
        jsr     vdi_pline
        bra     11f
10:     addq.w  #1,d7
        move.w  d7,-(sp)
        clr.w   -(sp)
        move.l  sp,a2
        bsr     shapes_fillarea
11:     addq.l  #4,sp
        unlk    a6
        rts

| d0 = any angle -> d0 = the same from 0 to 3599
turn:   tst.w   d0
        bpl     2f
1:      addi.w  #3600,d0
        bmi     1b
2:      cmpi.w  #3600,d0
        blt     3f
        subi.w  #3600,d0
        bra     2b
3:      rts

| d0 = an angle from 0 to 3599 -> d0 = its sine, 32767 for one      changes d2/a1
sine:   moveq   #0,d2
        cmpi.w  #1800,d0
        blo     1f
        subi.w  #1800,d0
        moveq   #1,d2
1:      cmpi.w  #900,d0
        bls     2f
        neg.w   d0
        addi.w  #1800,d0
2:      add.w   d0,d0
        lea     sines(pc),a1
        move.w  (a1,d0.w),d0
        tst.w   d2
        beq     3f
        neg.w   d0
3:      rts

| const short sines[901]: the sine of every tenth of a degree up to 90
sines:  .include "build/sines.inc"

| ------------------------------------------------------------------ pixels ---

| void v_get_pixel(short handle, short x, short y, short *bits, short *pen)
| a2 = contrl, a4 = ptsin, a5 = intout.  Outside the screen both are 0.
shapes_pixel:
        move.w  #2,8(a2)
        clr.l   (a5)
        movem.w (a4),d0-d1
        moveq   #0,d2
        move.b  sshiftmd.w,d2
        lsl.w   #3,d2
        lea     formats(pc,d2.w),a0
        cmp.w   (a0)+,d0
        bhi     9f
        cmp.w   (a0)+,d1
        bhi     9f
        mulu    (a0)+,d1
        move.l  _v_bas_ad.w,a1
        adda.l  d1,a1
        move.w  d0,d1
        lsr.w   #4,d1
        move.w  (a0),d2                 | planes
        mulu    d2,d1
        add.w   d1,d1
        adda.w  d1,a1
        andi.w  #15,d0
        eori.w  #15,d0
        moveq   #0,d3
        moveq   #0,d1
1:      move.w  (a1)+,d4
        btst    d0,d4
        beq     2f
        bset    d1,d3
2:      addq.w  #1,d1
        cmp.w   d2,d1
        blo     1b
        move.w  d3,(a5)
        | which pen has this color
        moveq   #0,d0
3:      move.w  d0,-(sp)
        jsr     pen
        move.w  (sp)+,d0
        cmp.w   d3,d1
        beq     4f
        addq.w  #1,d0
        cmpi.w  #16,d0
        blo     3b
        moveq   #0,d0
4:      move.w  d0,2(a5)
9:      rts
formats:
        .word   319,199,160,4, 639,199,160,2, 639,399,80,1
