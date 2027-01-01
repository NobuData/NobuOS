| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - mouse: position, buttons, and the pointer on the screen
|
| Packets from the keyboard controller move the position at once.  The pointer
| follows at the start of the next vertical blank, before the beam gets to it.
| It is drawn by the CPU, because the interrupted program may be in the middle
| of setting up the Blitter.

        .include "src/hw.inc"
        .text
        .globl  mouse_open,mouse_close,mouse_tick,mouse_release
        .globl  mouse_x,buttons,mouse_play
        .globl  pointer_borrow,pointer_return
        .globl  v_show_c,v_hide_c,vq_mouse,vsc_form,vex_butv,vex_motv,vex_curv,vex_timv,vq_key_s

| void mouse_open(void)                     the first workstation opens
mouse_open:
        movem.l d2-d7/a2-a6,-(sp)
        move.w  #1,busy
        lea     arrow,a3
        bsr     set_form
        bsr     screen_limits
        lsr.w   #1,d0
        lsr.w   #1,d1
        movem.w d0-d1,mouse_x               | in the middle
        clr.w   buttons
        clr.w   drawn
        clr.w   moved
        move.w  #1,hidden
        bsr     usual
        lea     packet(pc),a0
        move.l  a0,kbd_vectors+16
        clr.w   busy
        movem.l (sp)+,d2-d7/a2-a6
        rts

| void mouse_close(void)                    the last one closes
mouse_close:
        bsr     v_hide_c
        lea     nothing(pc),a0
        move.l  a0,kbd_vectors+16
usual:  lea     nothing(pc),a0
        move.l  a0,on_button
        move.l  a0,on_motion
        lea     follow(pc),a0
        move.l  a0,on_cursor
        clr.l   vector_owner
nothing:
        rts

| d0 = a program that ends: the vectors it changed must not lead into it.
mouse_release:
        cmp.l   vector_owner,d0
        bne.s   1f
        tst.l   d0
        beq.s   1f
        move.l  timer_before,d1
        beq.s   2f
        move.l  d1,etv_timer.w
        clr.l   timer_before
2:      bsr.s   usual
1:      rts

| void pointer_borrow(u16 room[43])
| Show the arrow, whatever a program did to the pointer.  It gets it back afterwards.
pointer_borrow:
        move.l  4(sp),a0
        movem.l d2-d7/a2-a6,-(sp)
        addq.w  #1,busy
        lea     hot_x,a1
        moveq   #POINTER/2-1,d0
1:      move.w  (a1)+,(a0)+
        dbra    d0,1b
        move.w  hidden,(a0)
        tst.w   drawn
        beq.s   2f
        bsr     undraw
2:      lea     arrow,a3
        bsr     set_form
        clr.w   hidden
        bra.s   3f

| void pointer_return(const u16 room[43])
pointer_return:
        move.l  4(sp),a0
        movem.l d2-d7/a2-a6,-(sp)
        addq.w  #1,busy
        lea     hot_x,a1
        moveq   #POINTER/2-1,d0
1:      move.w  (a0)+,(a1)+
        dbra    d0,1b
        move.w  (a0),d3
        tst.w   drawn
        beq.s   2f
        bsr     undraw
2:      move.w  #-1,shifted_by
        move.w  d3,hidden
        bne.s   4f
3:      bsr     draw
4:      subq.w  #1,busy
        movem.l (sp)+,d2-d7/a2-a6
        rts

| -> d0 d1 = last column and line           uses a1
screen_limits:
        moveq   #0,d0
        move.b  sshiftmd.w,d0
        add.w   d0,d0
        add.w   d0,d0
        lea     limits(pc,d0.w),a1
        movem.w (a1),d0-d1
        rts
limits: .word   319,199, 639,199, 639,399

| --------------------------------------------------------------- interrupts ---

| A relative packet, at a0: 0xF8 + buttons, columns, lines
packet: movem.l d3-d4/a4,-(sp)
        move.l  a0,a4
        moveq   #0,d0
        move.b  (a4)+,d1
        lsr.b   #1,d1                       | the controller: 1 = right, 2 = left
        addx.w  d0,d0
        add.w   d0,d0                       | the VDI: 1 = left, 2 = right
        andi.w  #1,d1
        or.w    d1,d0
        tst.w   mouse_left
        beq.s   0f
        move.w  d0,d1                       | for the left hand: 1 and 2 change places
        subq.w  #1,d1
        cmpi.w  #2,d1
        bhs.s   0f
        eori.w  #3,d0
0:      cmp.w   buttons,d0
        beq.s   1f
        move.l  on_button,a1
        jsr     (a1)                        | may change what is seen
        move.w  d0,buttons
        bsr     aes_button
1:      move.b  (a4)+,d3
        ext.w   d3
        move.b  (a4),d4
        ext.w   d4
        tst.w   mouse_speed
        beq.s   0f
        lea     mouse_rests,a1
        move.w  d3,d0
        bsr.s   faster
        move.w  d0,d3
        move.w  d4,d0
        bsr.s   faster
        move.w  d0,d4
0:      move.w  d3,d0
        or.w    d4,d0
        beq.s   9f
        bsr     screen_limits
        add.w   mouse_x,d3
        bpl.s   2f
        moveq   #0,d3
2:      cmp.w   d0,d3
        ble.s   3f
        move.w  d0,d3
3:      add.w   mouse_y,d4
        bpl.s   4f
        moveq   #0,d4
4:      cmp.w   d1,d4
        ble.s   5f
        move.w  d1,d4
5:      move.w  d3,d0
        move.w  d4,d1
        move.l  on_motion,a1
        jsr     (a1)                        | may move it elsewhere
        movem.w d0-d1,mouse_x
        move.l  on_cursor,a1
        jsr     (a1)
9:      movem.l (sp)+,d3-d4/a4
        rts
follow: move.w  #1,moved
        rts

| d0 = steps -> d0 = pixels: times the speed in eighths, which grows with the steps.  What is
| left of a pixel stays at (a1)+ for the next time, so slow movements are not lost.
| changes d1
faster: move.w  d0,d1
        bpl.s   1f
        neg.w   d1
1:      mulu    mouse_more,d1
        add.w   mouse_speed,d1
        muls    d1,d0
        add.w   (a1),d0
        moveq   #7,d1
        and.w   d0,d1
        move.w  d1,(a1)+
        asr.w   #3,d0
        rts

        .comm   mouse_left,2                | settings.c: the buttons change places
        .comm   mouse_speed,2               | in eighths; 0: as the controller says
        .comm   mouse_more,2                | that much more for each step
        .comm   mouse_rests,4               | what was too little for a pixel, x and y

| void mouse_play(short x, short y, short buttons)
| As if the mouse had gone there and its buttons were these: 1 left, 2 right; below 0
| they stay as they are.  Nothing is made faster, and nothing is asked of the hand.
mouse_play:
        move.w  sr,-(sp)
        ori.w   #0x0700,sr
        movem.l d2-d4/a2-a3,-(sp)
        move.w  28(sp),d3
        move.w  32(sp),d4
        bsr     screen_limits
        tst.w   d3
        bpl.s   1f
        moveq   #0,d3
1:      cmp.w   d0,d3
        ble.s   2f
        move.w  d0,d3
2:      tst.w   d4
        bpl.s   3f
        moveq   #0,d4
3:      cmp.w   d1,d4
        ble.s   4f
        move.w  d1,d4
4:      cmp.w   mouse_x,d3
        bne.s   5f
        cmp.w   mouse_y,d4
        beq.s   6f
5:      move.w  d3,d0
        move.w  d4,d1
        move.l  on_motion,a1
        jsr     (a1)
        movem.w d0-d1,mouse_x
        move.l  on_cursor,a1
        jsr     (a1)
6:      move.w  36(sp),d0
        bmi.s   7f
        cmp.w   buttons,d0
        beq.s   7f
        move.l  on_button,a1
        jsr     (a1)
        move.w  d0,buttons
        bsr     aes_button
7:      movem.l (sp)+,d2-d4/a2-a3
        move.w  (sp)+,sr
        rts

| void mouse_tick(void)                     every vertical blank, first thing
mouse_tick:
        tst.w   moved
        beq.s   9f
        tst.w   busy
        bne.s   9f
        clr.w   moved
        tst.w   drawn
        beq.s   9f
        bsr     undraw
        bra     draw
9:      rts

| --------------------------------------------------------------- VDI calls ---
| Registers as in vdi.s: a1 = workstation, a2 = contrl, a3 = intin, a5 = intout,
| a6 = ptsout.

| void v_show_c(short handle, short count_hides)
| 0 shows it whatever happened before; otherwise it takes as many as v_hide_c.
v_show_c:
        addq.w  #1,busy
        move.w  hidden,d0
        beq.s   2f
        subq.w  #1,d0
        tst.w   (a3)
        bne.s   1f
        moveq   #0,d0
1:      move.w  d0,hidden
        bne.s   2f
        tst.w   drawn
        bne.s   2f
        bsr     draw
2:      subq.w  #1,busy
        rts

| void v_hide_c(short handle)
v_hide_c:
        addq.w  #1,busy
        addq.w  #1,hidden
        tst.w   drawn
        beq.s   1f
        bsr     undraw
1:      subq.w  #1,busy
        rts

| void vq_mouse(short handle, short *buttons, short *x, short *y)
vq_mouse:
        move.w  buttons,(a5)
        move.l  mouse_x,(a6)
        move.w  #1,4(a2)
        move.w  #1,8(a2)
        rts

| void vsc_form(short handle, short form[37])
| hot spot x y, planes, mask pen, data pen, 16 words of mask, 16 of data
vsc_form:
        addq.w  #1,busy
        move.w  drawn,-(sp)
        beq.s   1f
        bsr     undraw
1:      bsr     set_form
        tst.w   (sp)+
        beq.s   2f
        bsr     draw
2:      subq.w  #1,busy
        rts

| void vex_butv(short handle, void (*new)(), void (**old)())   d0 = buttons
vex_butv:
        lea     on_button,a0
        bra.s   swap_vector
| void vex_motv(short handle, void (*new)(), void (**old)())   d0 d1 = x y
vex_motv:
        lea     on_motion,a0
        bra.s   swap_vector
| void vex_curv(short handle, void (*new)(), void (**old)())   d0 d1 = x y
vex_curv:
        lea     on_cursor,a0
        bra.s   swap_vector
| void vex_timv(short handle, void (*new)(), void (**old)(), short *milliseconds)
vex_timv:
        move.w  _timer_ms.w,(a5)
        move.w  #1,8(a2)
        tst.l   timer_before
        bne.s   1f
        move.l  etv_timer.w,timer_before
1:      lea     etv_timer.w,a0
swap_vector:
        move.l  run,vector_owner
        move.l  (a0),18(a2)
        move.l  14(a2),(a0)
        rts

| void vq_key_s(short handle, short *shifts)
vq_key_s:
        moveq   #15,d0
        and.b   shifts,d0
        move.w  d0,(a5)
        move.w  #1,8(a2)
        rts

| ----------------------------------------------------------------- pointer ---

| a3 = form                                 uses d0-d2/a0-a1/a3
set_form:
        moveq   #15,d1
        move.w  (a3)+,d0
        and.w   d1,d0
        move.w  d0,hot_x
        and.w   (a3)+,d1
        move.w  d1,hot_y
        addq.l  #2,a3
        move.w  (a3)+,d0
        bsr     pen
        move.w  d1,-(sp)                    | hardware color of the mask
        move.w  (a3)+,d0
        bsr     pen
        move.w  (sp)+,d2                    | and d1 = of the data
        lea     inks,a0
        moveq   #4-1,d0
1:      lsr.w   #1,d2
        subx.w  d3,d3                       | mask in this plane
        lsr.w   #1,d1
        subx.w  d4,d4
        eor.w   d3,d4
        move.w  d3,(a0)+
        move.w  d4,(a0)+                    | what the data changes
        dbra    d0,1b
        lea     form,a0
        moveq   #16-1,d0
2:      move.w  32(a3),d1
        move.w  (a3)+,d2
        or.w    d1,d2
        move.w  d2,(a0)+                    | covered
        move.w  d1,(a0)+
        dbra    d0,2b
        move.w  #-1,shifted_by
        rts

| Draw the pointer and keep what is under it.   uses every register
draw:   movem.w mouse_x,d5-d6
        sub.w   hot_x,d5
        sub.w   hot_y,d6                    | d5 d6 = upper left corner
        moveq   #15,d4
        and.w   d5,d4
        cmp.w   shifted_by,d4
        beq.s   2f
        move.w  d4,shifted_by               | two columns, moved right by d4
        lea     form,a0
        lea     shape,a1
        moveq   #16-1,d7
1:      moveq   #0,d0
        moveq   #0,d1
        move.w  (a0)+,d0
        move.w  (a0)+,d1
        ror.l   d4,d0
        ror.l   d4,d1
        move.w  d0,(a1)+
        move.w  d1,(a1)+
        swap    d0
        swap    d1
        move.w  d0,16*4-4(a1)
        move.w  d1,16*4-2(a1)
        dbra    d7,1b

2:      bsr     screen_limits               | d0 d1
        lea     shape,a4
        moveq   #16,d7                      | d7 = lines
        tst.w   d6
        bpl.s   3f
        add.w   d6,d7
        move.w  d6,d2
        add.w   d2,d2
        add.w   d2,d2
        suba.w  d2,a4                       | the first ones are above the screen
        moveq   #0,d6
3:      sub.w   d6,d1
        addq.w  #1,d1
        cmp.w   d1,d7
        ble.s   4f
        move.w  d1,d7
4:      subq.w  #1,d7
        move.w  d7,under_lines
        moveq   #0,d2
        move.b  sshiftmd.w,d2
        lsl.w   #3,d2
        lea     layouts(pc,d2.w),a5
        move.l  _v_bas_ad.w,a3
        mulu    (a5),d6
        adda.l  d6,a3                       | a3 = its first line
        asr.w   #4,d5                       | d5 = its first column, -1 to the last
        lsr.w   #4,d0                       | d0 = last column of the screen
        move.w  d0,d6
        clr.l   under_at
        clr.l   under_at+4
        tst.w   d5
        bmi.s   5f
        lea     under_at,a6
        lea     under,a2
        bsr.s   column
5:      addq.w  #1,d5
        cmp.w   d6,d5
        bgt.s   6f
        tst.w   shifted_by
        beq.s   6f                          | nothing in the second one
        lea     16*4(a4),a4
        lea     under_at+4,a6
        lea     under+16*8,a2
        bsr.s   column
6:      move.w  #1,drawn
        rts
        | bytes a line, planes, shift from columns to bytes, rest of a line
layouts:
        .word   160,4,3,152, 160,2,2,156, 80,1,1,78

| Column d5 of the screen: a3 = first line, a4 = shape, a2 = room to keep it,
| a6 = where to note its address, a5 = layout   uses d0-d4/a0-a2
column: move.w  d5,d0
        move.w  4(a5),d1
        lsl.w   d1,d0
        lea     (a3,d0.w),a0
        move.l  a0,(a6)
        move.l  a4,-(sp)
        movem.l d5-d7,-(sp)
        move.w  2(a5),d6
        lsr.w   #1,d6
        beq     4f                          | one plane
        subq.w  #1,d6                       | pairs of planes - 1
        moveq   #0,d0
        not.w   d0                          | mask clear, data set
        lea     inks,a1
        move.w  d6,d5
0:      cmp.l   (a1)+,d0
        bne     4f
        cmp.l   (a1)+,d0
        bne     4f
        dbra    d5,0b

        | Black on white, as nearly always: two planes at a time
1:      move.w  (a4),d0
        swap    d0
        move.w  (a4)+,d0
        not.l   d0
        move.w  (a4),d1
        swap    d1
        move.w  (a4)+,d1
        move.w  d6,d5
2:      move.l  (a0),d2
        move.l  d2,(a2)+
        and.l   d0,d2
        or.l    d1,d2
        move.l  d2,(a0)+
        dbra    d5,2b
        adda.w  6(a5),a0
        dbra    d7,1b
        bra.s   9f

        | Any colors: plane by plane
4:      move.w  2(a5),d6
        subq.w  #1,d6
5:      move.w  (a4)+,d0
        move.w  (a4)+,d1
        lea     inks,a1
        move.w  d6,d5
6:      move.w  d0,d3
        and.w   (a1)+,d3
        move.w  d1,d4
        and.w   (a1)+,d4
        eor.w   d4,d3                       | the bits of this plane
        move.w  (a0),d2
        move.w  d2,(a2)+
        move.w  d0,d4
        not.w   d4
        and.w   d4,d2
        or.w    d3,d2
        move.w  d2,(a0)+
        dbra    d5,6b
        adda.w  6(a5),a0
        dbra    d7,5b
9:      movem.l (sp)+,d5-d7
        move.l  (sp)+,a4
        rts

| Put back what was under it.               uses d0-d2/a0-a2
undraw: move.w  d3,-(sp)
        clr.w   drawn
        moveq   #0,d2
        move.b  sshiftmd.w,d2
        lsl.w   #3,d2
        lea     layouts(pc),a1
        adda.w  d2,a1
        move.w  2(a1),d2
        subq.w  #1,d2                       | planes
        move.w  6(a1),a1                    | rest of a line
        lea     under,a2
        move.l  under_at,a0
        bsr.s   1f
        lea     under+16*8,a2
        move.l  under_at+4,a0
        bsr.s   1f
        move.w  (sp)+,d3
        rts
1:      move.l  a0,d0
        beq.s   9f                          | was not on the screen
        move.w  under_lines,d1
2:      move.w  d2,d3
3:      move.w  (a2)+,(a0)+
        dbra    d3,3b
        adda.w  a1,a0
        dbra    d1,2b
9:      rts

        .lcomm  mouse_x,4                   | x and y
        .set    mouse_y,mouse_x+2
        .lcomm  buttons,2
        .lcomm  hidden,2                    | how many times
        .lcomm  drawn,2
        .lcomm  moved,2
        .lcomm  busy,2                      | keeps the interrupt out
        .lcomm  on_button,4
        .lcomm  on_motion,4
        .lcomm  on_cursor,4
        .lcomm  vector_owner,4              | the program that changed them
        .lcomm  timer_before,4
        .equ    POINTER,4+16+64
        .lcomm  hot_x,POINTER               | all about its shape: hot spot x and y,
        .set    hot_y,hot_x+2
        .set    inks,hot_x+4                | for each plane: mask, change by data,
        .set    form,inks+16                | 16 lines of covered, data
        .lcomm  shifted_by,2
        .lcomm  shape,128                   | both columns, ready to draw
        .lcomm  under_at,8
        .lcomm  under_lines,2
        .lcomm  under,256
