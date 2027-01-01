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
        .globl  shapes_wide,shapes_markers,shapes_across,shapes_contour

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

| ------------------------------------------------------------- wide lines ---

| A wide line is a filled area for each of its parts, as wide as the line says where
| it is upright and as thick as that looks elsewhere, with a circle where two parts
| meet.  An end is cut off, round, or an arrow: a triangle 4 widths and 4 pixels long
| and a width and 2 pixels to each side.  Lines of one pixel have arrows as well.
| Wide lines are solid.  Where parts lie on each other, XOR turns the pixels twice.
|
| The way a part goes is worked out from numbers below 128, which is exact enough for
| half a degree; a pixel counts as 10 by 11, 5 by 11 or 1 by 1, which is its shape.
        .equ    L_CTL,      -4
        .equ    L_PTS,      -8
        .equ    L_N,        -10         | points
        .equ    L_I,        -12         | this part
        .equ    L_HALF,     -14         | pixels to each side
        .equ    L_LEN,      -16         | an arrow: how long, and how far to each side
        .equ    L_BASE,     -18
        .equ    L_KEEP,     -24         | the fill attributes of the program: 3 words
        .equ    L_P,        -32         | this part: from, to
        .equ    L_UX,       -34         | the way it goes
        .equ    L_UY,       -36
        .equ    L_L,        -38         | how long that is
        .equ    L_LY,       -40
        .equ    L_AX,       -42         | a pixel is this wide and high
        .equ    L_AY,       -44
        .equ    L_QUAD,     -60         | corners for the filled area
        .equ    L_SIZE,     60

| v_pline when the line is wide or has ends: a1 = workstation, a2 = contrl, a4 = ptsin
shapes_wide:
        move.l  a1,a5
        move.w  2(a2),d0
        cmpi.w  #2,d0
        blt     9f
        link    a6,#-L_SIZE
        move.l  a2,L_CTL(a6)
        move.l  a4,L_PTS(a6)
        move.w  d0,L_N(a6)
        moveq   #0,d1
        move.b  sshiftmd.w,d1
        lsl.w   #2,d1
        lea     squares(pc),a0
        move.l  (a0,d1.w),L_AY(a6)      | both
        move.w  W_LWIDTH(a5),d0
        move.w  d0,d1
        lsr.w   #1,d1
        move.w  d1,L_HALF(a6)
        addq.w  #2,d0
        move.w  d0,L_BASE(a6)
        move.w  W_LWIDTH(a5),d0
        lsl.w   #2,d0
        addq.w  #4,d0
        move.w  d0,L_LEN(a6)
        move.w  W_INTERIOR(a5),L_KEEP(a6)       | all of it is solid, in the color of the line
        move.w  W_FCOLOR(a5),L_KEEP+2(a6)
        move.w  W_EDGE(a5),L_KEEP+4(a6)
        move.w  #1,W_INTERIOR(a5)
        move.w  W_LCOLOR(a5),W_FCOLOR(a5)
        move.w  #1,W_EDGE(a5)
        tst.w   L_HALF(a6)
        bne     1f
        move.l  a5,a1                   | one pixel wide: the line, then its ends
        jsr     vdi_thin
        bra     7f

1:      clr.w   L_I(a6)
2:      move.w  L_I(a6),d0
        lsl.w   #2,d0
        move.l  L_PTS(a6),a0
        adda.w  d0,a0
        move.l  (a0)+,L_P(a6)
        move.l  (a0),L_P+4(a6)
        tst.w   L_I(a6)
        beq     3f
        move.w  L_P(a6),d0              | where two parts meet
        move.w  L_P+2(a6),d1
        bsr     dot
3:      bsr     direction
        beq     6f
        tst.w   L_I(a6)
        bne     4f
        cmpi.w  #1,W_LENDS(a5)
        bne     4f
        move.w  L_UX(a6),d0             | an arrow at the beginning takes its length from the line
        move.w  L_UY(a6),d1
        move.w  L_LEN(a6),d2
        bsr     vec
        add.w   d0,L_P(a6)
        add.w   d1,L_P+2(a6)
4:      move.w  L_I(a6),d0
        addq.w  #2,d0
        cmp.w   L_N(a6),d0
        bne     5f
        cmpi.w  #1,W_LENDS+2(a5)
        bne     5f
        move.w  L_UX(a6),d0             | and one at the end
        move.w  L_UY(a6),d1
        move.w  L_LEN(a6),d2
        bsr     vec
        sub.w   d0,L_P+4(a6)
        sub.w   d1,L_P+6(a6)
5:      move.w  L_UX(a6),d0             | is anything left between the arrows?
        move.w  L_P+4(a6),d2
        sub.w   L_P(a6),d2
        move.w  L_UY(a6),d1
        move.w  d0,d3
        bpl     51f
        neg.w   d3
51:     move.w  d1,d4
        bpl     52f
        neg.w   d4
52:     cmp.w   d4,d3
        bge     53f
        move.w  d1,d0                   | it goes more up or down than across
        move.w  L_P+6(a6),d2
        sub.w   L_P+2(a6),d2
53:     tst.w   d2
        beq     6f
        eor.w   d0,d2
        bmi     6f
        bsr     quad
6:      addq.w  #1,L_I(a6)
        move.w  L_I(a6),d0
        addq.w  #1,d0
        cmp.w   L_N(a6),d0
        blt     2b

7:      move.l  L_PTS(a6),a0            | the first end: the line comes from the second point
        move.l  4(a0),L_P(a6)
        move.l  (a0),L_P+4(a6)
        move.w  W_LENDS(a5),d0
        bsr     end
        move.w  L_N(a6),d0              | the last
        subq.w  #2,d0
        lsl.w   #2,d0
        move.l  L_PTS(a6),a0
        adda.w  d0,a0
        move.l  (a0)+,L_P(a6)
        move.l  (a0),L_P+4(a6)
        move.w  W_LENDS+2(a5),d0
        bsr     end
        move.w  L_KEEP(a6),W_INTERIOR(a5)
        move.w  L_KEEP+2(a6),W_FCOLOR(a5)
        move.w  L_KEEP+4(a6),W_EDGE(a5)
        unlk    a6
9:      rts
squares:
        .word   11,10, 11,5, 1,1        | how high and wide a pixel is, roughly

| An end of kind d0 at the second point of L_P; the line comes from the first.
end:    subq.w  #1,d0
        beq     arrow
        subq.w  #1,d0
        bne     9f
        tst.w   L_HALF(a6)
        beq     9f
        move.w  L_P+4(a6),d0
        move.w  L_P+6(a6),d1
| A circle as wide as the line, at d0 d1
dot:    clr.w   -(sp)
        move.w  L_HALF(a6),-(sp)
        clr.l   -(sp)
        move.w  d1,-(sp)
        move.w  d0,-(sp)
        move.l  sp,a4
        bsr     circle
        lea     12(sp),sp
9:      rts

| The way from the first point of L_P to the second, and its length.  Z: there is none.
direction:
        move.w  L_P+4(a6),d0
        sub.w   L_P(a6),d0
        move.w  L_P+6(a6),d1
        sub.w   L_P+2(a6),d1
1:      move.w  d0,d2
        bpl     2f
        neg.w   d2
2:      cmpi.w  #128,d2
        bhs     4f
        move.w  d1,d2
        bpl     3f
        neg.w   d2
3:      cmpi.w  #128,d2
        blo     5f
4:      asr.w   #1,d0
        asr.w   #1,d1
        bra     1b
5:      muls    L_AX(a6),d0
        muls    L_AY(a6),d1
        move.w  d0,L_UX(a6)
        move.w  d1,L_UY(a6)
        muls    d0,d0
        muls    d1,d1
        add.l   d1,d0
        beq     9f
        moveq   #0,d1                   | the root, bit by bit
        move.l  #0x40000000,d2
6:      cmp.l   d0,d2
        bls     7f
        lsr.l   #2,d2
        bra     6b
7:      move.l  d1,d3
        add.l   d2,d3
        lsr.l   #1,d1
        cmp.l   d3,d0
        blo     8f
        sub.l   d3,d0
        add.l   d2,d1
8:      lsr.l   #2,d2
        bne     7b
        move.w  d1,L_L(a6)
        mulu    L_AY(a6),d1
        move.w  d1,L_LY(a6)
        moveq   #1,d0
9:      rts

| d2 pixels, counted across, the way d0 d1 -> d0 d1 = how far that is across and down
| changes d3-d5
vec:    move.w  d1,d3
        muls    d2,d0
        move.w  L_L(a6),d1
        bsr     nearest
        move.w  d0,d4
        move.w  d3,d0
        muls    L_AX(a6),d0
        muls    d2,d0
        move.w  L_LY(a6),d1
        bsr     nearest
        move.w  d0,d1
        move.w  d4,d0
        rts
| d0.l / d1.w, to the nearest; d1 is more than 0
nearest:
        moveq   #0,d5
        move.w  d1,d5
        lsr.w   #1,d5
        tst.l   d0
        bmi     1f
        add.l   d5,d0
        divu    d1,d0
        rts
1:      neg.l   d0
        add.l   d5,d0
        divu    d1,d0
        neg.w   d0
        rts

| The part in L_P as a filled area
quad:   bsr     direction
        beq     9f
        move.w  L_UY(a6),d0
        neg.w   d0
        move.w  L_UX(a6),d1
        move.w  L_HALF(a6),d2
        bsr     vec                     | to one side
        lea     L_QUAD(a6),a0
        move.w  L_P(a6),d2
        add.w   d0,d2
        move.w  d2,(a0)+
        move.w  L_P+2(a6),d2
        add.w   d1,d2
        move.w  d2,(a0)+
        move.w  L_P+4(a6),d2
        add.w   d0,d2
        move.w  d2,(a0)+
        move.w  L_P+6(a6),d2
        add.w   d1,d2
        move.w  d2,(a0)+
        move.w  L_P+4(a6),d2
        sub.w   d0,d2
        move.w  d2,(a0)+
        move.w  L_P+6(a6),d2
        sub.w   d1,d2
        move.w  d2,(a0)+
        move.w  L_P(a6),d2
        sub.w   d0,d2
        move.w  d2,(a0)+
        move.w  L_P+2(a6),d2
        sub.w   d1,d2
        move.w  d2,(a0)+
        moveq   #4,d0
| d0 corners in L_QUAD
polygon:
        move.w  d0,-(sp)
        clr.w   -(sp)
        move.l  sp,a2
        lea     L_QUAD(a6),a4
        move.l  a5,a1
        bsr     shapes_fillarea
        addq.l  #4,sp
9:      rts

| An arrow with its point at the second point of L_P
arrow:  bsr     direction
        beq     9b
        move.w  L_UX(a6),d0
        move.w  L_UY(a6),d1
        move.w  L_LEN(a6),d2
        bsr     vec
        move.w  L_P+4(a6),d6
        sub.w   d0,d6                   | d6 d7 = the middle of its other side
        move.w  L_P+6(a6),d7
        sub.w   d1,d7
        move.w  L_UY(a6),d0
        neg.w   d0
        move.w  L_UX(a6),d1
        move.w  L_BASE(a6),d2
        bsr     vec
        lea     L_QUAD(a6),a0
        move.l  L_P+4(a6),(a0)+
        move.w  d6,d2
        add.w   d0,d2
        move.w  d2,(a0)+
        move.w  d7,d2
        add.w   d1,d2
        move.w  d2,(a0)+
        sub.w   d0,d6
        move.w  d6,(a0)+
        sub.w   d1,d7
        move.w  d7,(a0)+
        moveq   #3,d0
        bra     polygon

| ---------------------------------------------------------------- markers ---

| A marker is a few lines around its point: as many rows up and down as vsm_height
| says, and as many columns as look the same.  In XOR the square and the diamond
| have each corner once; where the lines of the others cross, they turn it twice.
        .equ    M_HX,       -2
        .equ    M_HY,       -4

| void v_pmarker(short handle, short count, short points[])
| a1 = workstation, a2 = contrl, a4 = ptsin
shapes_markers:
        move.l  a1,a5
        move.w  2(a2),d7
        beq     9f
        link    a6,#-4
        move.w  W_MSIZE(a5),d0
        move.w  d0,M_HY(a6)
        bsr     shapes_across
        move.w  d0,M_HX(a6)
        move.l  W_X2(a5),-(sp)          | what `line` wants to know
        move.l  W_X1(a5),-(sp)
        clr.w   -(sp)
        move.w  #-1,-(sp)
        move.w  W_MODE(a5),-(sp)
        move.w  W_MCOLOR(a5),-(sp)
        subq.l  #8,sp
        move.w  W_MTYPE(a5),d0
        subq.w  #1,d0
        add.w   d0,d0
        lea     marks(pc),a3
        adda.w  (a3,d0.w),a3
        move.b  (a3)+,d6                | 1: its lines go round
        cmpi.w  #3,W_MODE(a5)
        beq     1f
        moveq   #0,d6
1:      ext.w   d6
        subq.w  #1,d7
2:      move.l  a3,a2
3:      move.b  (a2)+,d0
        cmpi.b  #99,d0
        beq     4f
        bsr     across
        add.w   (a4),d0
        move.w  d0,(sp)
        move.b  (a2)+,d0
        bsr     down
        add.w   2(a4),d0
        move.w  d0,2(sp)
        move.b  (a2)+,d0
        bsr     across
        add.w   (a4),d0
        move.w  d0,4(sp)
        move.b  (a2)+,d0
        bsr     down
        add.w   2(a4),d0
        move.w  d0,6(sp)
        move.w  #-1,12(sp)
        move.w  d6,14(sp)
        pea     (sp)
        jsr     line
        addq.l  #4,sp
        bra     3b
4:      addq.l  #4,a4
        dbra    d7,2b
        lea     24(sp),sp
        unlk    a6
9:      rts

| d0.b = quarters of the way to the edge -> d0 = pixels     changes d1
across: move.w  M_HX(a6),d1
        bra     1f
down:   move.w  M_HY(a6),d1
1:      ext.w   d0
        bmi     2f
        mulu    d1,d0
        addq.w  #2,d0
        lsr.w   #2,d0
        rts
2:      neg.w   d0
        mulu    d1,d0
        addq.w  #2,d0
        lsr.w   #2,d0
        neg.w   d0
        rts

| d0 = rows -> d0 = the columns that are as long on the monitor       changes d1
shapes_across:
        move.l  d2,-(sp)
        moveq   #0,d1
        move.b  sshiftmd.w,d1
        add.w   d1,d1
        lea     widths(pc),a0
        moveq   #0,d2
        move.w  (a0,d1.w),d2            | as wide as a pixel is
        mulu    #372,d0
        move.l  d2,d1
        lsr.w   #1,d1
        add.l   d1,d0
        divu    d2,d0
        move.l  (sp)+,d2
        rts

| The markers: whether the lines go round, then lines in quarters, from and to
marks:  .word   m_dot-marks,m_plus-marks,m_star-marks,m_square-marks,m_cross-marks,m_diamond-marks
m_dot:  .byte   0, 0,0,0,0, 99
m_plus: .byte   0, -4,0,4,0, 0,-4,0,4, 99
m_star: .byte   0, -4,0,4,0, 0,-4,0,4, -3,-3,3,3, -3,3,3,-3, 99
m_square:
        .byte   1, -4,-4,4,-4, 4,-4,4,4, 4,4,-4,4, -4,4,-4,-4, 99
m_cross:
        .byte   0, -4,-4,4,4, -4,4,4,-4, 99
m_diamond:
        .byte   1, 0,-4,4,0, 4,0,0,4, 0,4,-4,0, -4,0,0,-4, 99
        .even

| ------------------------------------------------------------ contour fill ---

| v_contourfill fills from a point to an edge: up to a color, or as far as the color of
| the point goes.  Pixels touch above, below, left and right.
|
| The screen is read 16 pixels in a few instructions into a mask with a bit for each
| pixel that may be filled: of each row only the words that the filling gets near.  From a seed the row is taken as far as its
| bits go, the bits are cleared, and every run of bits above and below it becomes a seed.
| Nothing is drawn until all of it is found: what is drawn may look like what was
| there, with a pattern or in transparent mode.  Then each row is read once more; what
| could be filled then and has no bit left is filled, as rectangles are.  As long as
| there is room, the pixels of each row are also put in a list, and drawn from it; rows
| under each other with the same pixels are one rectangle there.
|
| The mask is as large as the clipping rectangle: up to 32,000 bytes.  It is in the 8 KB
| of the shapes if it fits there, and else in memory of the program for the time of the
| call; if there is none, nothing is filled.  There is room for 256 seeds.  When there
| are more, they are left out, and found again afterwards: a bit that is left above or
| below one that was filled.
|
| A seed is the last pixel of a run, and knows the pixels of the row it comes from:
| a row that has no pixel beyond them does not look back at that row.
        .equ    SEEDS,      256
        .equ    F_ROWS,     -32         | what the rows are drawn with; its clip is ours
        .equ    F_T,        -36         | the mask: a row of words for each row of the clip
        .equ    F_FLAGS,    -40         | two bytes for each row: its first and last word that are read
        .equ    F_BASE,     -44         | the seeds: x, y and where from, and the pixels there
        .equ    F_TOP,      -48
        .equ    F_BLOCK,    -52         | memory to give back, or 0
        .equ    F_K,        -60         | for each plane: what makes its bits 1 where it has the color
        .equ    F_FLIP,     -62         | -1: the other pixels are filled
        .equ    F_LOST,     -64         | seeds were left out
        .equ    F_I0,       -66         | the first column of 16 pixels in the clip
        .equ    F_N,        -68         | and how many
        .equ    F_MROW,     -70         | bytes in a row of the mask
        .equ    F_LM,       -72         | the bits of the clip in its first and last column
        .equ    F_RM,       -74
        .equ    F_LINE,     -76         | bytes in a line of the screen
        .equ    F_PLANES,   -78
        .equ    F_STEP,     -80         | bytes in 16 pixels
        .equ    F_OL,       -82         | where in a row the words are that matter
        .equ    F_OR,       -84
        .equ    F_Y,        -86
        .equ    F_LEND,     -90         | the last place for a row in the list
        .equ    F_LFULL,    -92         | the list had no room: the rows are read from the mask
        .equ    F_PL,       -96         | the seed comes from a row that had these pixels
        .equ    F_PR,       -94
        .equ    F_XL,       -100        | the pixels of this row
        .equ    F_XR,       -98
        .equ    F_FROM,     -102        | 0x8000: the seed comes from the row above, 0x4000: from below
        .equ    F_DIR,      -104        | the same for the seeds that are made
        .equ    F_LP,       -108        | the end of the list
        .equ    F_FP,       -112        | the two bytes of the row last asked for
        .equ    F_CY,       -114        | and which row it is
        .equ    F_OS,       -116        | the word of the seed
        .equ    F_M,        -196        | a row: the pixels just filled
        .equ    F_SIZE,     196
        .equ    MORE,       8           | words that are read when a row goes on
        .equ    LIST,       6000        | bytes for the list, when memory is asked for

| void v_contourfill(short handle, short x, short y, short color)
| a1 = workstation, a3 = intin, a4 = ptsin.  color < 0: as far as the color at x y goes
shapes_contour:
        move.l  a1,a5
        link    a6,#-F_SIZE
        clr.l   F_BLOCK(a6)
        movem.w (a4),d6-d7              | the seed
        move.l  W_X1(a5),F_ROWS(a6)
        move.l  W_X2(a5),F_ROWS+4(a6)
        cmp.w   W_X1(a5),d6
        blt     9f
        cmp.w   W_X2(a5),d6
        bgt     9f
        cmp.w   W_Y1(a5),d7
        blt     9f
        cmp.w   W_Y2(a5),d7
        bgt     9f
        jsr     vdi_how
        tst.w   d5
        beq     9f                      | nothing would be seen
        lea     F_ROWS(a6),a0
        jsr     rows_begin
        movem.w (a4),d6-d7

        moveq   #0,d0
        move.b  sshiftmd.w,d0
        lsl.w   #3,d0
        lea     formats(pc),a0
        adda.w  d0,a0
        move.w  4(a0),F_LINE(a6)
        move.w  6(a0),d0
        move.w  d0,F_PLANES(a6)
        add.w   d0,d0
        move.w  d0,F_STEP(a6)

        move.w  (a3),d0                 | which color
        bmi     1f
        jsr     pen
        move.w  #-1,F_FLIP(a6)
        bra     3f
1:      clr.w   F_FLIP(a6)              | the one at the seed
        move.w  d7,d1
        mulu    F_LINE(a6),d1
        move.l  _v_bas_ad.w,a0
        adda.l  d1,a0
        move.w  d6,d1
        lsr.w   #4,d1
        mulu    F_STEP(a6),d1
        adda.w  d1,a0
        move.w  d6,d2
        not.w   d2
        andi.w  #15,d2
        moveq   #0,d1
        moveq   #0,d3
2:      move.w  (a0)+,d0
        btst    d2,d0
        beq     21f
        bset    d3,d1
21:     addq.w  #1,d3
        cmp.w   F_PLANES(a6),d3
        blo     2b
3:      lea     F_K(a6),a0
        moveq   #3,d2
4:      lsr.w   #1,d1
        scs     d0
        ext.w   d0
        not.w   d0
        move.w  d0,(a0)+
        dbra    d2,4b

        move.w  W_X1(a5),d0             | the columns of the clip, and its bits in them
        move.w  d0,d1
        lsr.w   #4,d0
        move.w  d0,F_I0(a6)
        andi.w  #15,d1
        moveq   #-1,d2
        lsr.w   d1,d2
        move.w  d2,F_LM(a6)
        move.w  W_X2(a5),d1
        move.w  d1,d2
        lsr.w   #4,d1
        sub.w   d0,d1
        addq.w  #1,d1
        move.w  d1,F_N(a6)
        add.w   d1,d1
        move.w  d1,F_MROW(a6)
        not.w   d2
        andi.w  #15,d2
        moveq   #-1,d0
        lsl.w   d2,d0
        move.w  d0,F_RM(a6)

        move.w  W_Y2(a5),d3             | room for all of it
        sub.w   W_Y1(a5),d3
        addq.w  #1,d3                   | d3 = rows
        move.w  d3,d4
        mulu    d1,d4                   | d4 = bytes in the mask
        moveq   #0,d5
        move.w  d3,d5
        add.w   d5,d5                   | d5 = bytes of flags
        move.l  d4,d0
        add.l   d5,d0
        addi.l  #SEEDS*8,d0
        move.l  _membot.w,a0
        lea     -8(a0),a1               | the list has what is left
        lea     -ROOM(a0),a0
        cmpi.l  #ROOM,d0
        bls     5f
        move.l  d0,d6
        addi.l  #LIST,d0
        move.l  run,d1
        jsr     mem_alloc
        move.l  d0,a0
        lea     LIST-8(a0),a1
        adda.l  d6,a1
        tst.l   d0
        bne     41f
        move.l  d6,d0                   | without a list, then
        move.l  run,d1
        jsr     mem_alloc
        move.l  d0,a0
        lea     -8(a0),a1
        adda.l  d6,a1
        tst.l   d0
        beq     9f
41:     move.l  d0,F_BLOCK(a6)
        movem.w (a4),d6-d7
5:      move.l  a1,F_LEND(a6)
        clr.w   F_LFULL(a6)
        move.l  a0,F_T(a6)
        adda.l  d4,a0
        move.l  a0,F_FLAGS(a6)
        lsr.w   #1,d5
        subq.w  #1,d5
6:      move.w  #-1,(a0)+               | nothing is read yet
        dbra    d5,6b
        move.l  a0,F_BASE(a6)
        lea     SEEDS*8(a0),a1
        move.l  a1,F_TOP(a6)
        clr.w   F_LOST(a6)
        move.l  a0,a3
        move.l  a1,F_LP(a6)
        move.w  d6,(a3)+
        move.w  d7,(a3)+
        move.l  #0x00010000,(a3)+       | it comes from nowhere
        bra     search

        | all is found and drawn
shapes_contour_end:
        move.l  F_BLOCK(a6),d0
        beq     9f
        jsr     mem_free
9:      unlk    a6
        rts

| The next seed: d6 d7
search: cmpa.l  F_BASE(a6),a3
        beq     drained
        move.l  -(a3),F_PL(a6)
        move.w  -(a3),d7
        move.w  -(a3),d6
        move.w  d7,F_FROM(a6)
        andi.w  #0x3FF,d7
        move.w  d6,d1
        lsr.w   #4,d1
        sub.w   F_I0(a6),d1
        add.w   d1,d1
        move.w  d1,F_OS(a6)
        move.w  d1,d2
        move.w  d7,d0
        bsr     row
        move.w  F_OS(a6),d3             | d3 = where its word is
        move.w  d6,d1
        not.w   d1
        andi.w  #15,d1                  | d1 = which bit
        move.w  (a2,d3.w),d2
        btst    d1,d2
        beq     search                  | filled since

        | The pixels of the row go from its mask into F_M.  A seed is the last pixel of
        | a run, so the way to the right is short; to the left, adding the seed to the
        | word carries through the run, and then it is 16 pixels at a time.
        lea     F_M(a6),a1
        moveq   #0,d6
        bset    d1,d6                   | d6 = the seed, and then what is right of it
        move.w  d6,d0
        add.w   d2,d0
        bcs     1f
        eor.w   d2,d0
        and.w   d2,d0
        move.w  d0,d5                   | d5 = the seed and what is left of it, in its word
        clr.w   F_OL(a6)
        bra     2f
1:      move.w  d6,d5
        neg.w   d5
        st      F_OL(a6)                | and it goes on
2:      move.w  d3,d4                   | d4 = the last word
3:      tst.w   d1
        beq     4f
        subq.w  #1,d1
        btst    d1,d2
        beq     8f
        bset    d1,d6
        bra     3b
4:      move.l  F_FP(a6),a0             | 16 at a time, as far as the row is read
        moveq   #0,d0
        move.b  1(a0),d0
        add.w   d0,d0
        sub.w   d4,d0
        bhi     40f
        move.w  d4,d1                   | read more of it, if there is more
        addq.w  #2,d1
        cmp.w   F_MROW(a6),d1
        bhs     8f
        move.w  d1,d2
        addi.w  #2*MORE-2,d2
        cmp.w   F_MROW(a6),d2
        blo     401f
        move.w  F_MROW(a6),d2
        subq.w  #2,d2
401:    move.w  d7,d0
        bsr     row
        lea     F_M(a6),a1
        bra     4b
40:     lea     2(a2,d4.w),a0
        lea     2(a1,d4.w),a4
        lsr.w   #1,d0
        subq.w  #1,d0
        moveq   #-1,d1
41:     cmp.w   (a0),d1
        bne     5f
        clr.w   (a0)+
        move.w  d1,(a4)+
        addq.w  #2,d4
        dbra    d0,41b
        bra     4b
5:      move.w  (a0),d0
        bpl     8f
        addq.w  #2,d4
        moveq   #0,d1                   | as far as its bits go from the left
6:      lsr.w   #1,d1
        bset    #15,d1
        add.w   d0,d0
        bmi     6b
        move.w  d1,(a4)
        eor.w   d1,(a0)
8:      move.w  F_OS(a6),d3
        or.w    d5,d6
        move.w  d6,(a1,d3.w)
        eor.w   d6,(a2,d3.w)
        move.w  d4,F_OR(a6)
        move.w  d3,d5                   | d5 = the first word
        tst.w   F_OL(a6)
        beq     11f
81:     move.l  F_FP(a6),a0
        moveq   #0,d0
        move.b  (a0),d0
        add.w   d0,d0
        sub.w   d5,d0
        blo     82f
        tst.w   d5                      | read more of it, if there is more
        beq     11f
        move.w  d5,d2
        subq.w  #2,d2
        move.w  d5,d1
        subi.w  #2*MORE,d1
        bpl     811f
        moveq   #0,d1
811:    move.w  d7,d0
        bsr     row
        lea     F_M(a6),a1
        bra     81b
82:     neg.w   d0
        lea     (a2,d5.w),a0
        lea     (a1,d5.w),a4
        lsr.w   #1,d0
        subq.w  #1,d0
        moveq   #-1,d1
9:      cmp.w   -(a0),d1
        bne     10f
        clr.w   (a0)
        move.w  d1,-(a4)
        subq.w  #2,d5
        dbra    d0,9b
        bra     81b
10:     move.w  (a0),d0
        btst    #0,d0
        beq     11f
        subq.w  #2,d5
        move.w  d0,d1                   | as far as its bits go from the right
        addq.w  #1,d1
        eor.w   d0,d1
        and.w   d0,d1
        move.w  d1,-(a4)
        eor.w   d1,(a0)
11:     move.w  d5,F_OL(a6)

        move.w  F_I0(a6),d2             | the first and the last pixel
        lsl.w   #4,d2
        move.w  (a1,d5.w),d0
        lsl.w   #3,d5
        add.w   d2,d5
        subq.w  #1,d5
113:    addq.w  #1,d5
        add.w   d0,d0
        bcc     113b
        move.w  (a1,d4.w),d0
        lsl.w   #3,d4
        add.w   d2,d4
        addi.w  #16,d4
114:    subq.w  #1,d4
        lsr.w   #1,d0
        bcc     114b
        move.w  d5,F_XL(a6)
        move.w  d4,F_XR(a6)
        tst.w   F_LFULL(a6)             | into the list: from, first row, to, last row
        bne     12f
        move.l  F_LP(a6),a0
        cmpa.l  F_TOP(a6),a0
        beq     115f
        cmp.w   -8(a0),d5               | the same pixels as the row before: one rectangle
        bne     115f
        cmp.w   -4(a0),d4
        bne     115f
        move.w  d7,d0
        subq.w  #1,d0
        cmp.w   -2(a0),d0
        bne     1141f
        move.w  d7,-2(a0)
        bra     12f
1141:   addq.w  #2,d0
        cmp.w   -6(a0),d0
        bne     115f
        move.w  d7,-6(a0)
        bra     12f
115:    cmpa.l  F_LEND(a6),a0
        bls     116f
        st      F_LFULL(a6)
        bra     12f
116:    move.w  d5,(a0)+
        move.w  d7,(a0)+
        move.w  d4,(a0)+
        move.w  d7,(a0)+
        move.l  a0,F_LP(a6)

12:     move.w  d7,F_Y(a6)              | what touches them above and below
        subq.w  #1,d7
        cmp.w   F_ROWS+2(a6),d7
        blt     13f
        btst    #7,F_FROM(a6)
        beq     121f
        cmp.w   F_PL(a6),d5
        blt     121f
        cmp.w   F_PR(a6),d4
        ble     13f                     | it came from there, and all of that is filled
121:    move.w  #0x4000,F_DIR(a6)
        bsr     straight
13:     move.w  F_Y(a6),d7
        addq.w  #1,d7
        cmp.w   F_ROWS+6(a6),d7
        bgt     search
        btst    #6,F_FROM(a6)
        beq     131f
        move.w  F_XL(a6),d0
        cmp.w   F_PL(a6),d0
        blt     131f
        move.w  F_XR(a6),d0
        cmp.w   F_PR(a6),d0
        ble     search
131:    move.w  #0x8000,F_DIR(a6)
        bsr     straight
        bra     search

| As long as the next row, from d7 on in the direction of F_DIR, may be filled in just
| the pixels of F_M and not beside them, it is taken at once: nothing to look for.  The
| first row that differs gets seeds.
straight:
        bsr     near
        lea     F_M(a6),a1
        move.w  F_OL(a6),d0
        move.w  F_OR(a6),d1
        tst.w   d0                      | the pixel before the first
        beq     2f
        tst.w   (a1,d0.w)
        bpl     2f
        btst    #0,-1(a2,d0.w)
        bne     seeds
2:      move.w  d1,d2                   | and after the last
        addq.w  #2,d2
        cmp.w   F_MROW(a6),d2
        bhs     3f
        btst    #0,1(a1,d1.w)
        beq     3f
        tst.w   (a2,d2.w)
        bmi     seeds
3:      lea     (a2,d0.w),a0
        adda.w  d0,a1
        sub.w   d0,d1
        lsr.w   #1,d1
        move.w  d1,d2
4:      cmpm.w  (a0)+,(a1)+
        dbne    d1,4b
        bne     seeds
        lea     (a2,d0.w),a0
5:      clr.w   (a0)+
        dbra    d2,5b
        tst.w   F_LFULL(a6)             | the rectangle in the list grows
        bne     6f
        move.l  F_LP(a6),a0
        tst.w   F_DIR(a6)
        bmi     51f
        move.w  d7,-6(a0)
        bra     6f
51:     move.w  d7,-2(a0)
6:      tst.w   F_DIR(a6)
        bmi     61f
        subq.w  #1,d7
        cmp.w   F_ROWS+2(a6),d7
        bge     straight
        rts
61:     addq.w  #1,d7
        cmp.w   F_ROWS+6(a6),d7
        ble     straight
        rts

| No seeds are left.  Were any left out?  Then every row that has filled pixels looks
| above and below itself once more.
drained:
        tst.w   F_LOST(a6)
        beq     draw
        clr.w   F_LOST(a6)
        clr.w   F_DIR(a6)
        move.l  #0x00010000,F_XL(a6)
        clr.w   F_OL(a6)
        move.w  F_MROW(a6),d0
        subq.w  #2,d0
        move.w  d0,F_OR(a6)
        move.w  F_ROWS+2(a6),d7
1:      bsr     filled
        beq     3f
        move.w  d7,F_Y(a6)
        subq.w  #1,d7
        cmp.w   F_ROWS+2(a6),d7
        blt     2f
        bsr     spread
2:      move.w  F_Y(a6),d7
        addq.w  #1,d7
        cmp.w   F_ROWS+6(a6),d7
        bgt     search
        bsr     spread
        subq.w  #1,d7
3:      addq.w  #1,d7
        cmp.w   F_ROWS+6(a6),d7
        ble     1b
        bra     search

| From the list, or else every row: its filled pixels, a run at a time
draw:   tst.w   F_LFULL(a6)
        bne     11f
        move.l  F_TOP(a6),a2
10:     cmpa.l  F_LP(a6),a2
        bhs     shapes_contour_end
        movem.w (a2)+,d0-d3
        cmp.w   d1,d3
        bne     101f
        lea     F_ROWS(a6),a0           | a row
        jsr     rows_span
        bra     10b
101:    jsr     vdi_area                | a rectangle
        bra     10b
11:     move.w  F_ROWS+2(a6),d7
1:      bsr     filled
        beq     8f
        move.w  d7,F_Y(a6)
        lea     F_M(a6),a2
        move.w  F_I0(a6),d3
        lsl.w   #4,d3                   | d3 = the pixel
        move.w  #-1,a4                  | a4 = where the run began
        move.w  F_N(a6),d7
        subq.w  #1,d7
2:      move.w  (a2)+,d0
        bne     3f
        addi.w  #16,d3                  | none of 16
        cmpa.w  #-1,a4
        beq     7f
        move.w  d3,d2
        subi.w  #17,d2
        bsr     emit
        bra     7f
3:      cmpi.w  #-1,d0
        bne     4f
        cmpa.w  #-1,a4                  | all of 16
        bne     31f
        move.w  d3,a4
31:     addi.w  #16,d3
        bra     7f
4:      moveq   #15,d1
5:      add.w   d0,d0
        bcc     51f
        cmpa.w  #-1,a4
        bne     6f
        move.w  d3,a4
        bra     6f
51:     cmpa.w  #-1,a4
        beq     6f
        move.w  d3,d2
        subq.w  #1,d2
        bsr     emit
6:      addq.w  #1,d3
        dbra    d1,5b
7:      dbra    d7,2b
        cmpa.w  #-1,a4
        beq     71f
        move.w  d3,d2
        subq.w  #1,d2
        bsr     emit
71:     move.w  F_Y(a6),d7
8:      addq.w  #1,d7
        cmp.w   F_ROWS+6(a6),d7
        ble     1b
        bra     shapes_contour_end

| The run from a4 to d2 in row F_Y
emit:   movem.l d0-d1/d3,-(sp)
        move.w  a4,d0
        move.w  F_Y(a6),d1
        lea     F_ROWS(a6),a0
        jsr     rows_span
        movem.l (sp)+,d0-d1/d3
        move.w  #-1,a4
        rts

| d7 = row -> F_M = its pixels that are filled; Z: the row was never looked at
| changes d0-d3/a0-a1
filled: move.w  d7,d0
        move.w  d7,F_CY(a6)
        sub.w   F_ROWS+2(a6),d0
        move.l  F_FLAGS(a6),a0
        adda.w  d0,a0
        adda.w  d0,a0
        cmpi.b  #0xFF,(a0)
        bne     1f
        moveq   #0,d0
        rts
1:      lea     F_M(a6),a1
        move.w  F_N(a6),d1
        subq.w  #1,d1
2:      clr.w   (a1)+
        dbra    d1,2b
        moveq   #0,d1
        move.b  (a0)+,d1
        moveq   #0,d2
        move.b  (a0),d2
        movem.w d0-d2,-(sp)
        lea     F_M(a6),a0
        bsr     as_it_is                | as the screen has it, where the row was read
        movem.w (sp)+,d0-d2
        mulu    F_MROW(a6),d0
        move.l  F_T(a6),a0
        adda.l  d0,a0
        lea     F_M(a6),a1
        sub.w   d1,d2
        add.w   d1,d1
        adda.w  d1,a0
        adda.w  d1,a1
3:      move.w  (a0)+,d1
        not.w   d1
        and.w   d1,(a1)+
        dbra    d2,3b
        moveq   #1,d0
        rts

| The row d7 with the words of F_M and one more on each side
near:   move.w  F_OL(a6),d1
        beq     1f
        subq.w  #2,d1
1:      move.w  F_OR(a6),d2
        addq.w  #2,d2
        cmp.w   F_MROW(a6),d2
        blo     2f
        subq.w  #2,d2
2:      move.w  d7,d0
| d0 = row, d1 d2 = where its first and last word are that matter -> a2 = its words in
| the mask; those are read from the screen if they were not.      changes d0-d3/a0-a1
row:    move.w  d0,F_CY(a6)
        sub.w   F_ROWS+2(a6),d0
        move.l  F_FLAGS(a6),a0
        adda.w  d0,a0
        adda.w  d0,a0
        move.l  a0,F_FP(a6)
        mulu    F_MROW(a6),d0
        move.l  F_T(a6),a2
        adda.l  d0,a2
        lsr.w   #1,d1
        lsr.w   #1,d2
        moveq   #0,d0
        move.b  (a0),d0
        cmpi.b  #0xFF,d0
        bne     1f
        move.b  d1,(a0)+                | the first of this row
        move.b  d2,(a0)
        move.l  a2,a0
        bra     as_it_is
1:      moveq   #0,d3
        move.b  1(a0),d3
        cmp.w   d0,d1
        bhs     2f
        move.b  d1,(a0)                 | more on the left
        movem.w d2-d3,-(sp)
        move.w  d0,d2
        subq.w  #1,d2
        move.l  a2,a0
        bsr     as_it_is
        movem.w (sp)+,d2-d3
2:      cmp.w   d3,d2
        bls     9f
        move.l  F_FP(a6),a0             | more on the right
        move.b  d2,1(a0)
        move.w  d3,d1
        addq.w  #1,d1
        move.l  a2,a0
        bra     as_it_is
9:      rts

| a0 = a row of words, d1 d2 = the first and the last to work out, of row F_CY
| -> a bit for every pixel there that may be filled        changes d0-d3/a0-a1
as_it_is:
        movem.l d4-d7/a2,-(sp)
        move.w  d2,-(sp)
        move.w  d1,-(sp)
        move.w  F_CY(a6),d0
        mulu    F_LINE(a6),d0
        move.l  _v_bas_ad.w,a1
        adda.l  d0,a1
        move.w  F_I0(a6),d0
        add.w   d1,d0
        mulu    F_STEP(a6),d0
        adda.w  d0,a1
        move.l  a0,a2
        adda.w  d1,a0
        adda.w  d1,a0
        sub.w   d1,d2
        move.w  F_FLIP(a6),d3
        movem.w F_K(a6),d4-d7
        move.w  F_PLANES(a6),d0
        subq.w  #2,d0
        blt     3f
        beq     2f
1:      move.w  (a1)+,d0                | 16 colors
        eor.w   d4,d0
        move.w  (a1)+,d1
        eor.w   d5,d1
        and.w   d1,d0
        move.w  (a1)+,d1
        eor.w   d6,d1
        and.w   d1,d0
        move.w  (a1)+,d1
        eor.w   d7,d1
        and.w   d1,d0
        eor.w   d3,d0
        move.w  d0,(a0)+
        dbra    d2,1b
        bra     4f
2:      move.w  (a1)+,d0                | 4
        eor.w   d4,d0
        move.w  (a1)+,d1
        eor.w   d5,d1
        and.w   d1,d0
        eor.w   d3,d0
        move.w  d0,(a0)+
        dbra    d2,2b
        bra     4f
3:      move.w  (a1)+,d0                | 2
        eor.w   d4,d0
        eor.w   d3,d0
        move.w  d0,(a0)+
        dbra    d2,3b
4:      move.w  (sp)+,d1                | the clipping rectangle cuts the ends
        bne     5f
        move.w  F_LM(a6),d0
        and.w   d0,(a2)
5:      move.w  (sp)+,d2
        addq.w  #1,d2
        cmp.w   F_N(a6),d2
        bne     6f
        move.w  F_RM(a6),d0
        and.w   d0,-2(a0)
6:      movem.l (sp)+,d4-d7/a2
        rts

| A seed in row d7 at the end of each run of pixels that may be filled and is under the
| pixels of F_M, in the words from F_OL to F_OR.      changes d0-d4/d6/a0-a2
spread: bsr     near
| The same when a2 is the row already
seeds:  lea     F_M(a6),a1
        move.w  d7,d4
        or.w    F_DIR(a6),d4            | d4 = the row, and where the seeds come from
        move.w  F_OR(a6),d2
        move.w  d2,d6
        lsl.w   #3,d6
        move.w  F_I0(a6),d0
        lsl.w   #4,d0
        add.w   d0,d6
        addi.w  #15,d6                  | d6 = the last pixel of the word
        lea     2(a2,d2.w),a2
        lea     2(a1,d2.w),a1
        sub.w   F_OL(a6),d2
        lsr.w   #1,d2
        moveq   #0,d1                   | d1 = 1: the pixel after is in a run
1:      move.w  -(a2),d0
        and.w   -(a1),d0
        bne     2f
        moveq   #0,d1
        bra     6f
2:      addq.w  #1,d0
        bne     21f
        tst.w   d1                      | all 16: in the middle of a run, or its end
        bne     6f
        moveq   #1,d1
        moveq   #1,d3
        bra     3f
21:     subq.w  #1,d0
        move.w  d0,d3
        add.w   d3,d3
        or.w    d1,d3
        not.w   d3
        and.w   d0,d3                   | d3 = where runs end
        moveq   #0,d1
        add.w   d0,d0
        bcc     3f
        moveq   #1,d1
3:      tst.w   d3
        beq     6f
        move.w  d6,d0
4:      lsr.w   #1,d3
        bcc     5f
        cmpa.l  F_TOP(a6),a3
        bhs     7f
        move.w  d0,(a3)+
        move.w  d4,(a3)+
        move.l  F_XL(a6),(a3)+
5:      subq.w  #1,d0
        tst.w   d3
        bne     4b
6:      subi.w  #16,d6
        dbra    d2,1b
        rts
7:      st      F_LOST(a6)              | no room: it is found again later
        bra     5b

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
