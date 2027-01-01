| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - VDI: text in another size, with effects, in a direction, or spread out
|
| Plain text in the font of the screen goes the short way in vdi.s and blit.s.  All
| other text is put together here as a picture of one plane, in the 8 KB of the shapes,
| and then copied to the screen in the color of text and the writing mode, like plain
| text that is clipped.  Written from the published VDI documentation.
|
| There are three fonts: 6 x 6, 8 x 8 and 8 x 16.  The effects are worked out in this
| order, and each is defined by what it does to the pixels:
|
|   bold        every pixel of a letter is also set in the column after it, and the
|               letters are one column further apart
|   light       of the pixels of a letter, those stay whose column and row, counted
|               from the first letter, add up to an even number
|   slanted     a row is moved right by half of the rows that are below it
|   underlined  the last row of the letters is set from the first letter to after the
|               last; it is neither light nor slanted
|   outlined    what remains is every pixel that was not set and touches one that
|               was, diagonally too; the picture grows by one pixel on each side
|
| Text goes right, up, left or down.  v_justified makes the text as long as it is told
| to: the pixels that are missing or too many are shared out after the spaces, or after
| every letter, the first ones getting one more.  Text is at most 1000 pixels long.

        .include "src/hw.inc"
        .include "src/vdi.inc"
        .text
        .globl  text_styled,text_extent,text_sizes

        .equ    ROOM,       0x2000      | below _membot; half for the picture, half to turn it
        .equ    LONGEST,    1000

        .equ    T_STR,      -4          | the letters, a word each
        .equ    T_MEAS,     -8          | the font
        .equ    T_GLYPH,    -12         | its pixels
        .equ    T_S,        -16         | the picture
        .equ    T_O,        -20         | the other half of the room
        .equ    T_N,        -22         | letters
        .equ    T_ADV,      -24         | columns from one to the next
        .equ    T_CH,       -26         | rows of a letter
        .equ    T_FX,       -28
        .equ    T_OUT,      -30         | 1 with an outline
        .equ    T_SKEW,     -32         | columns the top row leans
        .equ    T_WTEXT,    -34         | from the first letter to after the last
        .equ    T_WD,       -36         | the picture: columns, rows, bytes in a row
        .equ    T_HT,       -38
        .equ    T_WB,       -40
        .equ    T_Q,        -42         | v_justified: more columns at each place
        .equ    T_R,        -44         | and one more at the first of them
        .equ    T_JMODE,    -46         | 0: as it is, 1: after spaces, 2: after every letter
        .equ    T_Y,        -48         | the point given
        .equ    T_X,        -50
        .equ    T_TMP,      -180        | a row of the picture
        .equ    T_SIZE,     180

| a1 = workstation -> a0 = its font, d0 = columns from one letter to the next, d1 = rows
| and d2 = columns more than the letters themselves of what is drawn, d3 = which font
| changes d4
text_sizes:
        jsr     vdi_font
        move.w  d0,d3
        move.w  F_WIDE(a0),d0
        move.w  F_CELL(a0),d1
        moveq   #0,d2
        move.w  W_TFX(a1),d4
        btst    #0,d4
        beq     1f
        addq.w  #1,d0
1:      btst    #2,d4
        beq     2f
        move.w  d1,d2
        subq.w  #1,d2
        lsr.w   #1,d2
2:      btst    #4,d4
        beq     3f
        addq.w  #2,d1
        addq.w  #2,d2
3:      rts

| void vqt_extent(short handle, char *text, short box[8])
| a1 = workstation, a2 = contrl, a6 = ptsout.  The corners of the box that the text is
| drawn in, from where it begins, against the clock; none is below 0.
text_extent:
        bsr     text_sizes
        move.w  6(a2),d3
        mulu    d0,d3
        add.w   d2,d3                   | d3 = columns, d1 = rows
        move.w  W_TROT(a1),d0
        lsl.w   #3,d0
        lea     corners(pc,d0.w),a0
        moveq   #8-1,d0
1:      moveq   #0,d2
        move.b  (a0)+,d4
        beq     3f
        move.w  d3,d2
        subq.b  #1,d4
        beq     3f
        move.w  d1,d2
3:      move.w  d2,(a6)+
        dbra    d0,1b
        move.w  #4,4(a2)
        rts
corners:                                | 1: as long as the text, 2: as high
        .byte   0,0,1,0,1,2,0,2
        .byte   2,0,2,1,0,1,0,0
        .byte   1,2,0,2,0,0,1,0
        .byte   0,1,0,0,2,0,2,1

| void v_gtext(short handle, short x, short y, char *text)
| void v_justified(short handle, short x, short y, char *text, short length, short words,
|                  short letters)
| a1 = workstation, a2 = contrl, a3 = intin, a4 = ptsin, d0 = 1 for v_justified
text_styled:
        move.l  a1,a5
        link    a6,#-T_SIZE
        move.w  d0,d7
        move.w  6(a2),d6
        move.l  a3,a0
        clr.w   T_JMODE(a6)
        clr.l   T_R(a6)                 | and T_Q
        tst.w   d7
        beq     1f
        subq.w  #2,d6                   | two words come first
        addq.l  #4,a0
1:      move.l  a0,T_STR(a6)
        tst.w   d6
        ble     out
        move.l  (a4),T_X(a6)
        bsr     text_sizes
        move.l  a0,T_MEAS(a6)
        move.w  d0,T_ADV(a6)
        move.w  d1,T_HT(a6)
        move.w  F_CELL(a0),T_CH(a6)
        lea     font6x6,a0
        subq.w  #1,d3
        beq     2f
        lea     font8x8,a0
        subq.w  #1,d3
        beq     2f
        lea     font8x16,a0
2:      move.l  a0,T_GLYPH(a6)
        move.w  W_TFX(a5),d0
        move.w  d0,T_FX(a6)
        moveq   #0,d1
        btst    #4,d0
        beq     3f
        moveq   #1,d1
3:      move.w  d1,T_OUT(a6)
        moveq   #0,d1
        btst    #2,d0
        beq     4f
        move.w  T_CH(a6),d1
        subq.w  #1,d1
        lsr.w   #1,d1
4:      move.w  d1,T_SKEW(a6)

        move.l  #LONGEST,d1             | no more letters than fit
        divu    T_ADV(a6),d1
        cmp.w   d1,d6
        bls     5f
        move.w  d1,d6
5:      move.w  d6,T_N(a6)
        move.w  d6,d5
        mulu    T_ADV(a6),d5
        move.w  d5,T_WTEXT(a6)          | as long as it is by itself

        tst.w   d7                      | v_justified: how long it is to be
        beq     built
        move.w  4(a4),d4
        beq     built
        cmpi.w  #LONGEST,d4
        bhi     built
        sub.w   d5,d4                   | d4 = pixels to share out
        tst.w   (a3)
        beq     7f
        move.l  T_STR(a6),a0            | after the spaces, if there are any
        moveq   #0,d3
        move.w  d6,d0
        subq.w  #1,d0
6:      cmpi.w  #32,(a0)+
        bne     61f
        addq.w  #1,d3
61:     dbra    d0,6b
        moveq   #1,d2
        tst.w   d3
        bne     8f
7:      tst.w   2(a3)                   | or after every letter but the last
        beq     built
        move.w  d6,d3
        subq.w  #1,d3
        beq     built
        moveq   #2,d2
8:      ext.l   d4
        divs    d3,d4
        move.l  d4,d1
        swap    d1                      | d4 = for each place, d1 = left over
        tst.w   d1
        bpl     9f
        subq.w  #1,d4                   | rounded down, so that what is left over is not less than 0
        add.w   d3,d1
9:      move.w  T_ADV(a6),d0            | a letter takes a column at least, a space may take none
        add.w   d4,d0
        cmpi.w  #2,d2
        bne     91f
        subq.w  #1,d0
91:     tst.w   d0
        bmi     built
        move.w  d2,T_JMODE(a6)
        move.w  d4,T_Q(a6)
        move.w  d1,T_R(a6)
        move.w  4(a4),T_WTEXT(a6)

built:  move.w  T_WTEXT(a6),d0          | the picture
        add.w   T_SKEW(a6),d0
        add.w   T_OUT(a6),d0
        add.w   T_OUT(a6),d0
        move.w  d0,T_WD(a6)
        addi.w  #15,d0
        lsr.w   #4,d0
        add.w   d0,d0
        move.w  d0,T_WB(a6)
        move.l  _membot.w,a0
        lea     -ROOM(a0),a0
        move.l  a0,T_S(a6)
        lea     ROOM/2(a0),a1
        move.l  a1,T_O(a6)
        mulu    T_HT(a6),d0
        bsr     empty

        | the letters
        move.l  T_STR(a6),a3
        move.w  T_N(a6),d7
        subq.w  #1,d7
        moveq   #0,d6                   | d6 = the column of the letter
        move.w  T_R(a6),d5              | d5 = places that get one more
1:      move.w  (a3)+,d0
        subi.w  #32,d0
        cmpi.w  #96,d0
        blo     2f
        moveq   #0,d0                   | not in the font: a space
2:      mulu    T_CH(a6),d0
        move.l  T_GLYPH(a6),a2
        adda.w  d0,a2
        moveq   #0,d4                   | d4 = the row
3:      moveq   #0,d0
        move.b  (a2)+,d0
        beq     8f
        lsl.w   #8,d0
        btst    #0,T_FX+1(a6)
        beq     4f
        move.w  d0,d1                   | bold
        lsr.w   #1,d1
        or.w    d1,d0
4:      btst    #1,T_FX+1(a6)
        beq     5f
        move.w  #0xAAAA,d1              | light
        move.w  d6,d2
        add.w   d4,d2
        btst    #0,d2
        beq     41f
        lsr.w   #1,d1
41:     and.w   d1,d0
5:      move.w  d6,d1
        add.w   T_OUT(a6),d1
        tst.w   T_SKEW(a6)
        beq     6f
        move.w  T_CH(a6),d2             | slanted
        subq.w  #1,d2
        sub.w   d4,d2
        lsr.w   #1,d2
        add.w   d2,d1
6:      move.w  d4,d2
        add.w   T_OUT(a6),d2
        mulu    T_WB(a6),d2
        move.l  T_S(a6),a0
        adda.l  d2,a0
        move.w  d1,d2
        lsr.w   #4,d2
        add.w   d2,d2
        adda.w  d2,a0
        andi.w  #15,d1
        swap    d0
        clr.w   d0
        lsr.l   d1,d0
        swap    d0
        or.w    d0,(a0)+
        swap    d0
        tst.w   d0
        beq     8f
        or.w    d0,(a0)
8:      addq.w  #1,d4
        cmp.w   T_CH(a6),d4
        blo     3b
        add.w   T_ADV(a6),d6            | the next one
        move.w  T_JMODE(a6),d0
        beq     10f
        subq.w  #1,d0
        bne     9f
        cmpi.w  #32,-2(a3)
        bne     10f
9:      add.w   T_Q(a6),d6
        tst.w   d5
        beq     10f
        subq.w  #1,d5
        addq.w  #1,d6
10:     dbra    d7,1b

        btst    #3,T_FX+1(a6)           | underlined
        beq     3f
        move.w  T_OUT(a6),d0
        move.w  d0,d2
        add.w   T_WTEXT(a6),d2
        subq.w  #1,d2                   | d0 to d2
        move.w  T_OUT(a6),d1
        add.w   T_CH(a6),d1
        subq.w  #1,d1
        mulu    T_WB(a6),d1
        move.l  T_S(a6),a0
        adda.l  d1,a0
        move.w  d0,d1
        lsr.w   #4,d1
        move.w  d2,d3
        lsr.w   #4,d3
        sub.w   d1,d3                   | words after the first
        add.w   d1,d1
        adda.w  d1,a0
        andi.w  #15,d0
        moveq   #-1,d1
        lsr.w   d0,d1
        not.w   d2
        andi.w  #15,d2
        moveq   #-1,d4
        lsl.w   d2,d4
        tst.w   d3
        bne     1f
        and.w   d4,d1
        or.w    d1,(a0)
        bra     3f
1:      or.w    d1,(a0)+
        subq.w  #2,d3
        bmi     21f
2:      move.w  #-1,(a0)+
        dbra    d3,2b
21:     or.w    d4,(a0)

3:      tst.w   T_OUT(a6)
        beq     turn
        | Outlined: each row with the one above and below, then with itself one column
        | left and right, less what was there
        move.l  T_S(a6),a0
        move.l  T_O(a6),a1
        lea     T_TMP(a6),a2
        move.w  T_WB(a6),d5
        moveq   #0,d7                   | d7 = the row
4:      moveq   #0,d4
5:      move.w  (a0,d4.w),d1
        tst.w   d7
        beq     51f
        move.w  d4,d2
        sub.w   d5,d2
        or.w    (a0,d2.w),d1
51:     move.w  d7,d2
        addq.w  #1,d2
        cmp.w   T_HT(a6),d2
        bhs     52f
        move.w  d4,d2
        add.w   d5,d2
        or.w    (a0,d2.w),d1
52:     move.w  d1,(a2,d4.w)
        addq.w  #2,d4
        cmp.w   d5,d4
        blo     5b
        moveq   #0,d4
        moveq   #0,d3                   | d3 = bit 15: the last pixel of the word before
6:      move.w  (a2,d4.w),d1
        move.w  d1,d2
        add.w   d2,d2
        or.w    d1,d2
        move.w  d1,d0
        lsr.w   #1,d0
        or.w    d0,d2
        or.w    d3,d2
        move.w  d4,d0
        addq.w  #2,d0
        cmp.w   d5,d0
        bhs     61f
        tst.w   (a2,d0.w)
        bpl     61f
        bset    #0,d2                   | the first pixel of the word after
61:     moveq   #0,d3
        btst    #0,d1
        beq     62f
        move.w  #0x8000,d3
62:     move.w  (a0,d4.w),d0
        not.w   d0
        and.w   d0,d2
        move.w  d2,(a1,d4.w)
        addq.w  #2,d4
        cmp.w   d5,d4
        blo     6b
        adda.w  d5,a0
        adda.w  d5,a1
        addq.w  #1,d7
        cmp.w   T_HT(a6),d7
        blo     4b
        move.l  T_S(a6),d0
        move.l  T_O(a6),T_S(a6)
        move.l  d0,T_O(a6)

| Where the picture goes: d6 d7 = from the point to its first column and row, along
| the text and down from it
turn:   move.l  T_MEAS(a6),a0
        move.w  W_VALIGN(a5),d0
        add.w   d0,d0
        move.w  F_ALIGN(a0,d0.w),d7
        add.w   T_OUT(a6),d7
        neg.w   d7
        move.w  T_OUT(a6),d6
        move.w  W_HALIGN(a5),d0
        beq     2f
        move.w  T_WTEXT(a6),d1
        subq.w  #1,d0
        bne     1f
        lsr.w   #1,d1                   | centered
1:      add.w   d1,d6
2:      neg.w   d6
        move.w  W_TROT(a5),d5
        bne     3f
        move.w  T_X(a6),d0              | to the right: as it is
        add.w   d6,d0
        move.w  T_Y(a6),d1
        add.w   d7,d1
        move.w  T_WD(a6),d2
        move.w  T_HT(a6),d3
        move.w  T_WB(a6),d4
        bra     stamp

        | Turned: every pixel of the picture goes to its place in the other half
3:      move.w  T_HT(a6),d2             | up or down: as wide as it was high
        move.w  T_WD(a6),d3
        btst    #0,d5
        bne     4f
        exg     d2,d3                   | left: as wide as it was
4:      move.w  d2,d4
        addi.w  #15,d4
        lsr.w   #4,d4
        add.w   d4,d4                   | d4 = bytes in a row of it
        movem.w d2-d4/d6-d7,-(sp)
        move.w  d4,d0
        mulu    d3,d0
        move.l  T_O(a6),a0
        bsr     empty
        move.l  T_S(a6),a0
        move.w  (sp),d2                 | columns less 1 and rows less 1 of what it becomes
        subq.w  #1,d2
        move.w  2(sp),d3
        subq.w  #1,d3
        moveq   #0,d7                   | d7 = the row
5:      moveq   #0,d6                   | d6 = the column
        move.w  T_WB(a6),d1
        lsr.w   #1,d1
        subq.w  #1,d1
6:      move.w  (a0)+,d0
        beq     9f
        swap    d1
        move.w  #15,d1
7:      add.w   d0,d0
        bcc     8f
        movem.l d0-d1,-(sp)
        move.w  d7,d0                   | up: its row is the column, its column the row from below
        move.w  d3,d1
        sub.w   d6,d1
        cmpi.w  #1,d5
        beq     71f
        move.w  d2,d0                   | down: the other way round
        sub.w   d7,d0
        move.w  d6,d1
        cmpi.w  #3,d5
        beq     71f
        move.w  d2,d0                   | left: both from the other end
        sub.w   d6,d0
        move.w  d3,d1
        sub.w   d7,d1
71:     mulu    d4,d1
        move.l  T_O(a6),a1
        adda.l  d1,a1
        move.w  d0,d1
        lsr.w   #3,d1
        adda.w  d1,a1
        not.w   d0
        andi.w  #7,d0
        bset    d0,(a1)
        movem.l (sp)+,d0-d1
8:      addq.w  #1,d6
        dbra    d1,7b
        swap    d1
        bra     10f
9:      addi.w  #16,d6
10:     dbra    d1,6b
        addq.w  #1,d7
        cmp.w   T_HT(a6),d7
        blo     5b
        movem.w (sp)+,d2-d4/d6-d7

        move.w  T_X(a6),d0              | where it is now
        move.w  T_Y(a6),d1
        cmpi.w  #2,d5
        beq     12f
        bhi     13f
        add.w   d7,d0                   | up
        sub.w   d6,d1
        sub.w   d3,d1
        addq.w  #1,d1
        bra     14f
12:     sub.w   d6,d0                   | left
        sub.w   d2,d0
        addq.w  #1,d0
        sub.w   d7,d1
        sub.w   d3,d1
        addq.w  #1,d1
        bra     14f
13:     sub.w   d7,d0                   | down
        sub.w   d2,d0
        addq.w  #1,d0
        add.w   d6,d1
14:     move.l  T_O(a6),T_S(a6)
stamp:  move.l  T_S(a6),a0
        jsr     vdi_stamp
out:    unlk    a6
        rts

| a0 = where, d0 = bytes, an even number: all of them 0       changes d0/a1
empty:  move.l  a0,a1
        lsr.w   #1,d0
        subq.w  #1,d0
1:      clr.w   (a1)+
        dbra    d0,1b
        rts
