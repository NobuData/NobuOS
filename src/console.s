| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - the VT52 text console
|
| Whole strings and scrolling go through the Blitter.  Single characters are
| written by the CPU, which is faster for one letter on a byte edge.
|
| A text row is 1280 bytes in every resolution: 8 lines of 160 or 16 of 80.

        .include "src/hw.inc"
        .text
        .globl  console_init,console_tick,con_out,con_raw,con_string,cursconf

        .equ    ROW,1280

| void console_init(void)
| Fit the console to the resolution in sshiftmd, clear the screen, reset all
| VT52 settings.  Called at boot and when Setscreen changes the resolution.
console_init:
        movem.l d2-d7/a2-a6,-(sp)
        addq.w  #1,busy
        moveq   #0,d0
        move.b  sshiftmd.w,d0
        lsl.w   #3,d0
        lea     shapes(pc,d0.w),a0
        move.w  (a0)+,max_col
        move.w  (a0)+,planes
        move.w  (a0)+,line_bytes
        move.w  (a0),foreground     | every plane set
        clr.w   background
        clr.w   reversed
        clr.w   cursor_on
        clr.w   cursor_drawn
        clr.w   saved_col
        clr.w   saved_row
        st      wrap
        st      blink
        move.w  #15,blink_rate
        move.w  #15,blink_left
        lea     ground(pc),a0
        move.l  a0,state
        bsr     clear_all
        subq.w  #1,busy
        movem.l (sp)+,d2-d7/a2-a6
        rts

| last column, planes, bytes per line, color with every plane set
shapes: .word   39,4,160,15, 79,2,160,3, 79,1,80,1

| ------------------------------------------------------------ BIOS side ---
| 6(sp) = character.  con_out obeys control codes, con_raw draws everything.
con_out:
        movem.l d2-d7/a2-a6,-(sp)
        bsr     hide
        move.w  44+6(sp),d0
        bsr     emit
        bsr     show
        movem.l (sp)+,d2-d7/a2-a6
        rts
| void con_raw(int device, int character)   shows control codes instead of obeying them
con_raw:
        movem.l d2-d7/a2-a6,-(sp)
        bsr     hide
        move.w  44+6(sp),d0
        andi.w  #0xFF,d0
        bsr     draw
        bsr     show
        movem.l (sp)+,d2-d7/a2-a6
        rts

| void con_string: a0 = text up to a zero byte.  changes d0-d2/a0-a2
con_string:
        movem.l d3-d7/a3-a6,-(sp)
        move.l  a0,a5
        bsr     hide
1:      moveq   #0,d0
        move.b  (a5)+,d0
        beq     9f
        lea     ground(pc),a0
        cmpa.l  state,a0
        bne     5f
        cmpi.w  #32,d0
        blo     5f

        | A run of printable characters, as far as the row goes
        move.w  max_col,d3
        sub.w   col,d3              | room after this character
        bls     5f                  | the last column has rules of its own
        move.l  a5,a4
        moveq   #1,d4
2:      cmpi.b  #32,(a4)+
        blo     3f
        addq.w  #1,d4
        cmp.w   d3,d4
        bls     2b
        subq.w  #1,d4
3:      cmpi.w  #3,d4
        blo     5f                  | too short to be worth the Blitter
        bsr     run
        bra     1b
5:      bsr     emit
        bra     1b
9:      bsr     show
        movem.l (sp)+,d3-d7/a3-a6
        rts

| Draw d4 characters from -1(a5) with the Blitter and move past them.
| They end before the last column.
run:    subq.l  #1,a5
        clr.w   -(sp)               | bytes
        move.w  d4,-(sp)            | length
        move.l  a5,-(sp)
        move.w  #5,-(sp)            | opaque
        bsr     inks
        lsl.w   #8,d2
        or.w    d1,d2
        move.w  d2,-(sp)
        move.w  row,d0
        lsl.w   #3,d0
        cmpi.w  #1,planes
        bne     1f
        add.w   d0,d0
1:      move.w  d0,-(sp)
        move.w  col,d0
        lsl.w   #3,d0
        move.w  d0,-(sp)
        pea     (sp)
        bsr     blit_text
        lea     4+16(sp),sp
        add.w   d4,col
        adda.w  d4,a5
        rts

hide:   addq.w  #1,busy             | keeps the blinking out
        tst.w   cursor_drawn
        beq     1f
        bsr     flip
        clr.w   cursor_drawn
1:      rts
show:   tst.w   cursor_on
        beq     1f
        bsr     flip
        move.w  #1,cursor_drawn
        move.w  blink_rate,blink_left
1:      subq.w  #1,busy
        rts

| ------------------------------------------------------------- VT52 state ---
| d0.w = character.  May change everything but a5/sp.
emit:   andi.w  #0xFF,d0
        move.l  state,a0
        jmp     (a0)

ground: cmpi.w  #32,d0
        bhs     draw
        cmpi.w  #27,d0
        beq     1f
        cmpi.w  #13,d0
        beq     2f
        cmpi.w  #10,d0
        blo     3f
        cmpi.w  #12,d0
        bhi     9f
        bra     line_feed           | LF, VT and FF
1:      lea     escape(pc),a0
        move.l  a0,state
        rts
2:      clr.w   col
        rts
3:      cmpi.w  #9,d0
        beq     4f
        cmpi.w  #8,d0
        beq     cursor_left
        cmpi.w  #7,d0
        beq     bell
9:      rts
4:      move.w  col,d0              | tab: next multiple of 8
        andi.w  #0xFFF8,d0
        addq.w  #8,d0
        cmp.w   max_col,d0
        bls     5f
        move.w  max_col,d0
5:      move.w  d0,col
        rts

bell:   btst    #2,conterm.w
        beq     9b
        lea     bell_sound(pc),a0
        move.w  sr,-(sp)
        ori.w   #0x0700,sr
1:      move.b  (a0)+,d0
        bmi     2f
        move.b  d0,PSG_SEL.w
        move.b  (a0)+,PSG_DATA.w
        bra     1b
2:      move.w  (sp)+,sr
        rts
| A soft decaying tone on channel A.  Register 7 keeps the ports as outputs.
bell_sound:
        .byte   0,0x34, 1,0, 7,0xFE, 8,16, 11,0, 12,16, 13,9, 0xFF
        .even

escape: lea     ground(pc),a0
        move.l  a0,state
        cmpi.w  #'Y',d0
        beq     3f
        cmpi.w  #'b',d0
        beq     4f
        cmpi.w  #'c',d0
        beq     5f
        subi.w  #'A',d0
        cmpi.w  #'M'-'A',d0
        bls     1f
        subi.w  #'d'-'A',d0
        cmpi.w  #'w'-'d',d0
        bhi     2f
        addi.w  #'M'-'A'+1,d0
1:      add.w   d0,d0
        move.w  codes(pc,d0.w),d0
        jmp     codes(pc,d0.w)
2:      rts
3:      lea     want_row(pc),a0
        move.l  a0,state
        rts
4:      lea     want_fore(pc),a0
        move.l  a0,state
        rts
5:      lea     want_back(pc),a0
        move.l  a0,state
        rts

codes:  .word   cursor_up-codes,cursor_down-codes,cursor_right-codes,cursor_left-codes
        .word   clear_all-codes,nothing-codes,nothing-codes,home-codes
        .word   reverse_feed-codes,clear_below-codes,clear_right-codes
        .word   insert_row-codes,delete_row-codes
        | d to w
        .word   clear_above-codes,cursor_show-codes,cursor_hide-codes
        .word   nothing-codes,nothing-codes,nothing-codes
        .word   save-codes,restore-codes,clear_row-codes
        .word   nothing-codes,nothing-codes,clear_left-codes
        .word   reverse_on-codes,reverse_off-codes
        .word   nothing-codes,nothing-codes,nothing-codes,nothing-codes
        .word   wrap_on-codes,wrap_off-codes

want_row:
        subi.w  #32,d0
        bpl     1f
        moveq   #0,d0
1:      cmpi.w  #24,d0
        bls     2f
        moveq   #24,d0
2:      move.w  d0,new_row
        lea     want_col(pc),a0
        move.l  a0,state
nothing:
        rts
want_col:
        subi.w  #32,d0
        bpl     1f
        moveq   #0,d0
1:      cmp.w   max_col,d0
        bls     2f
        move.w  max_col,d0
2:      move.w  d0,col
        move.w  new_row,row
        bra     back_to_ground
want_fore:
        andi.w  #15,d0
        move.w  d0,foreground
        bra     back_to_ground
want_back:
        andi.w  #15,d0
        move.w  d0,background
back_to_ground:
        lea     ground(pc),a0
        move.l  a0,state
        rts

cursor_up:
        tst.w   row
        beq     nothing
        subq.w  #1,row
        rts
cursor_down:
        cmpi.w  #24,row
        beq     nothing
        addq.w  #1,row
        rts
cursor_right:
        move.w  max_col,d0
        cmp.w   col,d0
        beq     nothing
        addq.w  #1,col
        rts
cursor_left:
        tst.w   col
        beq     nothing
        subq.w  #1,col
        rts
home:   clr.w   col
        clr.w   row
        rts
save:   move.w  col,saved_col
        move.w  row,saved_row
        rts
restore:
        move.w  saved_col,col
        move.w  saved_row,row
        rts
cursor_show:
        move.w  #1,cursor_on
        rts
cursor_hide:
        clr.w   cursor_on
        rts
reverse_on:
        move.w  #1,reversed
        rts
reverse_off:
        clr.w   reversed
        rts
wrap_on:
        st      wrap
        rts
wrap_off:
        sf      wrap
        rts

line_feed:
        cmpi.w  #24,row
        beq     1f
        addq.w  #1,row
        rts
1:      moveq   #0,d0               | delete row 0 under the cursor's feet
        bra     delete_at
reverse_feed:
        tst.w   row
        beq     1f
        subq.w  #1,row
        rts
1:      moveq   #0,d0
        bra     insert_at
insert_row:
        clr.w   col
        move.w  row,d0
        bra     insert_at
delete_row:
        clr.w   col
        move.w  row,d0
        bra     delete_at

clear_all:
        bsr     home
        moveq   #0,d0
        moveq   #25,d1
        bra     clear_rows
clear_below:
        bsr     clear_right
        move.w  row,d0
        addq.w  #1,d0
        moveq   #25,d1
        sub.w   d0,d1
        bne     clear_rows
        rts
clear_above:
        bsr     clear_left
        moveq   #0,d0
        move.w  row,d1
        bne     clear_rows
        rts
clear_row:
        clr.w   col
        move.w  row,d0
        moveq   #1,d1
        bra     clear_rows
clear_right:
        move.w  col,d2
        move.w  max_col,d3
        bra     clear_cells
clear_left:
        moveq   #0,d2
        move.w  col,d3

| ------------------------------------------------------ Blitter helpers ---

| Clear columns d2 to d3 of the current row to the background.
clear_cells:
        move.w  row,d0
        moveq   #1,d1
        bra     clear_box
| Clear d1 rows from row d0.
clear_rows:
        moveq   #0,d2
        move.w  max_col,d3
| Rows d0 to d0+d1-1, columns d2 to d3
clear_box:
        clr.l   -(sp)               | no pattern
        move.w  #1,-(sp)            | replace
        move.w  background,-(sp)    | also in reverse video
        move.w  d0,d4
        add.w   d1,d4
        moveq   #3,d5
        cmpi.w  #1,planes
        bne     2f
        moveq   #4,d5
2:      lsl.w   d5,d4
        subq.w  #1,d4
        move.w  d4,-(sp)            | y2
        addq.w  #1,d3
        lsl.w   #3,d3
        subq.w  #1,d3
        move.w  d3,-(sp)            | x2
        lsl.w   d5,d0
        move.w  d0,-(sp)            | y1
        lsl.w   #3,d2
        move.w  d2,-(sp)            | x1
        pea     (sp)
        jsr     blit_fill
        lea     4+16(sp),sp
        rts

| Take row d0 out: the rows below move up, the last one is cleared.
delete_at:
        moveq   #24,d1
        sub.w   d0,d1
        beq     1f                  | already the last row
        move.w  d0,d2               | to
        addq.w  #1,d0               | from
        bsr     move_rows
1:      moveq   #24,d0
        moveq   #1,d1
        bra     clear_rows
| Open a row at d0: it and the rows below move down.
insert_at:
        moveq   #24,d1
        sub.w   d0,d1
        beq     1b
        move.w  d0,d2
        addq.w  #1,d2
        move.w  d0,-(sp)
        bsr     move_rows
        move.w  (sp)+,d0
        moveq   #1,d1
        bra     clear_rows

| Copy d1 rows from row d0 to row d2.
move_rows:
        moveq   #3,d5
        cmpi.w  #1,planes
        bne     1f
        moveq   #4,d5
1:      lsl.w   d5,d0
        lsl.w   d5,d1
        lsl.w   d5,d2
        move.l  #0x03030303,-(sp)
        move.w  planes,-(sp)
        move.w  planes,-(sp)
        move.w  line_bytes,-(sp)
        move.w  line_bytes,-(sp)
        move.l  _v_bas_ad.w,-(sp)
        move.l  _v_bas_ad.w,-(sp)
        move.w  d1,-(sp)            | h
        move.w  max_col,d3
        addq.w  #1,d3
        lsl.w   #3,d3
        move.w  d3,-(sp)            | w
        move.w  d2,-(sp)            | dy
        clr.w   -(sp)
        move.w  d0,-(sp)            | sy
        clr.w   -(sp)
        pea     (sp)
        bsr     blit_copy
        lea     4+32(sp),sp
        rts

| -------------------------------------------------------- one character ---

| d1 = text color, d2 = background, reverse video applied
inks:   move.w  foreground,d1
        move.w  background,d2
        tst.w   reversed
        beq     1f
        exg     d1,d2
1:      rts

| -> a1 = first byte of the cell under the cursor.   changes d0-d1
cell:   move.l  _v_bas_ad.w,a1
        move.w  row,d0
        mulu    #ROW,d0
        adda.l  d0,a1
        move.w  col,d0
        move.w  planes,d1
        subq.w  #1,d1
        beq     1f                  | one plane: a byte per column
        moveq   #1,d1
        and.w   d0,d1
        adda.w  d1,a1               | left or right half of the word
        sub.w   d1,d0
        cmpi.w  #2,planes
        beq     2f
        add.w   d0,d0
2:      add.w   d0,d0
1:      adda.w  d0,a1
        rts

| Draw d0.w (0-255) at the cursor and move on.
draw:   subi.w  #32,d0
        cmpi.w  #96,d0
        blo     1f
        moveq   #0,d0
1:      move.w  d0,d3
        bsr     cell
        bsr     inks
        move.w  planes,d7
        cmpi.w  #1,d7
        beq     tall
        lsl.w   #3,d3
        lea     font8x8,a2
        adda.w  d3,a2
        subq.w  #1,d7
2:      movem.l (a2),d5-d6          | the eight rows
        lsr.w   #1,d1
        bcs     3f
        lsr.w   #1,d2
        bcs     4f
        moveq   #0,d5               | neither: clear
        moveq   #0,d6
        bra     6f
4:      not.l   d5                  | background only
        not.l   d6
        bra     6f
3:      lsr.w   #1,d2
        bcc     6f                  | text only
        moveq   #-1,d5              | both
        moveq   #-1,d6
6:      move.b  d5,480(a1)
        move.b  d6,1120(a1)
        lsr.l   #8,d5
        lsr.l   #8,d6
        move.b  d5,320(a1)
        move.b  d6,960(a1)
        lsr.w   #8,d5
        lsr.w   #8,d6
        move.b  d5,160(a1)
        move.b  d6,800(a1)
        swap    d5
        swap    d6
        move.b  d5,(a1)
        move.b  d6,640(a1)
        addq.l  #2,a1
        dbra    d7,2b
        bra     advance

tall:   lsl.w   #4,d3
        lea     font8x16,a2
        adda.w  d3,a2
        eor.w   d2,d1
        moveq   #0,d5
        lsr.w   #1,d1
        subx.b  d5,d5               | FF where the text differs from the back
        moveq   #0,d6
        lsr.w   #1,d2
        subx.b  d6,d6               | FF for a set background
        moveq   #16-1,d7
1:      move.b  (a2)+,d0
        and.b   d5,d0
        eor.b   d6,d0
        move.b  d0,(a1)
        lea     80(a1),a1
        dbra    d7,1b

advance:
        move.w  col,d0
        cmp.w   max_col,d0
        beq     1f
        addq.w  #1,col
        rts
1:      tst.b   wrap
        beq     2f
        clr.w   col
        bra     line_feed
2:      rts

| Invert the cell under the cursor.   changes d0-d1/a1
flip:   movem.l d2/a2,-(sp)
        bsr     cell
        move.w  planes,d1
        cmpi.w  #1,d1
        beq     3f
        subq.w  #1,d1
1:      .set    at,0
        .rept   8
        not.b   at(a1)
        .set    at,at+160
        .endr
        addq.l  #2,a1
        dbra    d1,1b
        bra     4f
3:      moveq   #16-1,d1
2:      not.b   (a1)
        lea     80(a1),a1
        dbra    d1,2b
4:      movem.l (sp)+,d2/a2
        rts

| void console_tick(void)                   every VBL: blink the cursor
| Uses only the CPU: the interrupted code may be setting up the Blitter.
console_tick:
        tst.w   busy
        bne     1f
        tst.w   cursor_on
        beq     1f
        tst.b   blink
        beq     1f
        subq.w  #1,blink_left
        bne     1f
        move.w  blink_rate,blink_left
        bsr     flip
        eori.w  #1,cursor_drawn
1:      rts

| int Cursconf(int function, int rate)
| 0 hide, 1 show, 2 blink, 3 steady, 4 set the rate, 5 ask for it
cursconf:
        move.w  (a0)+,d0
        cmpi.w  #5,d0
        bhi     9f
        move.w  (a0),d1
        move.w  d1,-(sp)
        move.w  d0,-(sp)
        bsr     hide
        move.w  (sp)+,d0
        move.w  (sp)+,d1
        subq.w  #1,d0
        bmi     1f
        beq     2f
        subq.w  #1,d0
        beq     3f
        subq.w  #1,d0
        beq     4f
        subq.w  #1,d0
        beq     5f
        bra     8f
1:      clr.w   cursor_on
        bra     8f
2:      move.w  #1,cursor_on
        bra     8f
3:      st      blink
        bra     8f
4:      sf      blink
        bra     8f
5:      andi.w  #0xFF,d1
        bne     6f
        moveq   #1,d1
6:      move.w  d1,blink_rate
8:      bsr     show
        moveq   #0,d0
        move.w  blink_rate,d0
9:      rts

        .lcomm  state,4
        .lcomm  col,2
        .lcomm  row,2
        .lcomm  new_row,2
        .lcomm  saved_col,2
        .lcomm  saved_row,2
        .lcomm  max_col,2
        .lcomm  planes,2
        .lcomm  line_bytes,2
        .lcomm  foreground,2
        .lcomm  background,2
        .lcomm  reversed,2
        .lcomm  cursor_on,2
        .lcomm  cursor_drawn,2
        .lcomm  busy,2
        .lcomm  blink_rate,2
        .lcomm  blink_left,2
        .lcomm  wrap,2
        .lcomm  blink,2
