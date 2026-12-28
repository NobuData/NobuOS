| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - AES: the way in, the switch between programs, and what interrupts leave
| behind for it.  The calls themselves are in aes.c.
|
| Programs that share the machine take turns only inside an AES call, while they wait.
| So nothing that belongs to one of them can change under another's feet, and a switch
| is no more than a change of stacks.

        .include "src/hw.inc"
        .text
        .globl  aes_trap,aes_switch,aes_first_stack,aes_button,aes_rest,aes_pointer,aes_hide,aes_show,call_user
        .globl  aes_rect,pen_colors,small_build

| Trap 2 with d0 = 200 and d1 = the parameter block, from gem in vdi.s.  Keeps every
| register but d0.  With d0 = 201 a program only lets the others go on.
aes_trap:
        movem.l d1-d7/a0-a6,-(sp)
        cmpi.w  #201,d0
        beq     1f
        move.l  d1,-(sp)
        jsr     aes_call
        addq.l  #4,sp
        movem.l (sp)+,d1-d7/a0-a6
        rte
1:      jsr     aes_yield
        movem.l (sp)+,d1-d7/a0-a6
        rte

| void aes_switch(struct process *from, struct process *to)
| Returns when somebody switches back.  A process begins with its stack pointer and the
| base page that GEMDOS is to work for.
aes_switch:
        move.l  4(sp),a0
        move.l  8(sp),a1
        movem.l d2-d7/a2-a6,-(sp)
        move.l  usp,a2
        move.l  a2,-(sp)
        move.l  etv_term.w,-(sp)
        move.l  etv_critic.w,-(sp)
        move.l  sp,(a0)+
        move.l  run,(a0)
        move.l  (a1)+,sp
        move.l  (a1),run
        move.l  (sp)+,etv_critic.w
        move.l  (sp)+,etv_term.w
        move.l  (sp)+,a2
        move.l  a2,usp
        movem.l (sp)+,d2-d7/a2-a6
        rts

| u32 aes_first_stack(u32 *top, const struct page *page)
| Prepare a stack so that switching to it starts a program: in user mode, with its base
| page in a0, which is how it knows that it is an accessory.   -> the stack pointer
aes_first_stack:
        move.l  4(sp),a0
        move.l  8(sp),a1
        move.l  4(a1),d1                    | end of its memory
        andi.b  #-4,d1
        lea     begin(pc),a1
        move.l  a1,-(a0)
        moveq   #11-1,d0
1:      clr.l   -(a0)
        dbra    d0,1b
        move.l  d1,-(a0)                    | user stack
        move.l  etv_term.w,-(a0)
        move.l  etv_critic.w,-(a0)
        move.l  a0,d0
        rts
begin:  move.l  run,a0
        tst.w   _longframe.w
        beq     1f
        clr.w   -(sp)
1:      move.l  8(a0),-(sp)
        move.w  #0x0300,-(sp)
        moveq   #0,d0
        moveq   #0,d1
        move.l  d0,a1
        move.l  d0,a2
        rte

| void aes_rest(void)                       until the next interrupt
aes_rest:
        stop    #0x2300
        rts

| From the mouse interrupt: the buttons are d0.w now.  Keeps every register.
| Notes what happened, for whenever a program asks.  If nobody did for long, the last
| note is written over, so the state at the end is always right.
aes_button:
        movem.l d1/a0,-(sp)
        move.w  buttons_in,d1
        lea     button_events,a0
        move.w  d0,(a0,d1.w)
        move.l  mouse_x,2(a0,d1.w)
        move.l  _hz_200.w,8(a0,d1.w)
        addi.w  #EVENT,d1
        cmpi.w  #EVENTS*EVENT,d1
        bne     1f
        moveq   #0,d1
1:      cmp.w   buttons_out,d1
        beq     2f
        move.w  d1,buttons_in
        movem.l (sp)+,d1/a0
        rts
2:      move.w  buttons_in,d1               | full
        bne     3f
        move.w  #EVENTS*EVENT,d1
3:      move.w  d0,-EVENT(a0,d1.w)
        move.l  _hz_200.w,8-EVENT(a0,d1.w)
        movem.l (sp)+,d1/a0
        rts
        .equ    EVENT,  12                  | struct button_event in aes.c
        .equ    EVENTS, 32

| The VDI's own routines, which know nothing about C.
| void aes_pointer(const short form[37])
aes_pointer:
        move.l  4(sp),a0
        movem.l d2-d7/a2-a6,-(sp)
        move.l  a0,a3
        bsr     vsc_form
        bra     1f
| void aes_hide(void)                       counts, like v_hide_c
aes_hide:
        movem.l d2-d7/a2-a6,-(sp)
        bsr     v_hide_c
        bra     1f
| void aes_show(int count)                  0: whatever happened before
aes_show:
        lea     6(sp),a0
        movem.l d2-d7/a2-a6,-(sp)
        move.l  a0,a3
        bsr     v_show_c
1:      movem.l (sp)+,d2-d7/a2-a6
        rts

| long call_user(long (*code)(struct draw_block *), struct draw_block *block)
| A program draws an object itself.  Its compiler may treat registers differently.
call_user:
        move.l  4(sp),a0
        move.l  8(sp),d0
        movem.l d2-d7/a2-a6,-(sp)
        move.l  d0,-(sp)
        jsr     (a0)
        addq.l  #4,sp
        movem.l (sp)+,d2-d7/a2-a6
        rts

| void aes_rect(short x, short y, short w, short h, u16 pen, u16 style, u16 how)
| A rectangle in one of eight shades, 0 for none to 7 for solid, cut to aes_clip.  Most of
| a dialog is made of these, so they do not take the way through the VDI's attributes.
| About 560 cycles before the Blitter routine begins.
aes_rect:
        movem.l d2-d7,-(sp)
        movem.l 28(sp),d0-d6        | x y w h pen style mode, in the low words
        tst.w   d2
        ble     9f
        tst.w   d3
        ble     9f
        add.w   d0,d2
        subq.w  #1,d2
        add.w   d1,d3
        subq.w  #1,d3
        lea     aes_clip,a0
        move.w  (a0)+,d7
        cmp.w   d7,d0
        bge.s   1f
        move.w  d7,d0
1:      move.w  (a0)+,d7
        cmp.w   d7,d1
        bge.s   1f
        move.w  d7,d1
1:      move.w  (a0)+,d7
        cmp.w   d7,d2
        ble.s   1f
        move.w  d7,d2
1:      move.w  (a0),d7
        cmp.w   d7,d3
        ble.s   1f
        move.w  d7,d3
1:      cmp.w   d0,d2
        blt.s   9f
        cmp.w   d1,d3
        blt.s   9f

        suba.l  a1,a1               | solid
        tst.w   d5
        bne.s   1f
        moveq   #0,d4               | no shade: white
        bra.s   2f
1:      moveq   #0,d7
        move.b  sshiftmd.w,d7
        lsl.w   #4,d7
        andi.w  #15,d4
        add.w   d4,d7
        lea     pen_colors(pc),a0
        move.b  (a0,d7.w),d4
        cmpi.w  #7,d5
        beq.s   2f
        lsl.w   #5,d5
        lea     patterns-32,a1
        add.w   d5,a1
2:      move.l  a1,-(sp)
        move.w  d6,-(sp)
        move.w  d4,-(sp)
        movem.w d0-d3,-(sp)
        pea     (sp)
        jsr     blit_fill
        lea     20(sp),sp
9:      movem.l (sp)+,d2-d7
        rts

| void small_build(u16 *room, const char *s, short n, const u8 *font, u16 size)
| Put n letters of size x size pixels side by side in `size` lines of 32 words.  Letters
| outside 32-127 stay empty.  About 640 cycles for a letter of 6 x 6.
small_build:
        movem.l d2-d7/a2-a4,-(sp)
        movem.l 40(sp),a0-a1        | room, string
        move.w  50(sp),d1           | n
        move.l  52(sp),a2           | font
        move.w  58(sp),d2           | size
        moveq   #0,d0
        move.l  a0,a3
        move.w  d2,d3
        lsl.w   #1,d3
        subq.w  #1,d3
1:      .rept   8
        move.l  d0,(a3)+
        .endr
        dbra    d3,1b
        moveq   #0,d4               | column
        moveq   #64,d6
        move.w  d2,d7
        subq.w  #1,d7
        bra.s   5f

2:      moveq   #0,d0
        move.b  (a1)+,d0
        subi.w  #32,d0
        cmpi.w  #96,d0
        bhs.s   4f
        lsl.w   #1,d0               | 6 or 8 bytes a letter
        move.w  d0,d3
        lsl.w   #2,d0
        cmpi.w  #8,d2
        beq.s   1f
        sub.w   d3,d0
1:      lea     (a2,d0.w),a3
        move.w  d4,d3
        lsr.w   #4,d3
        add.w   d3,d3
        lea     (a0,d3.w),a4
        moveq   #15,d3
        and.w   d4,d3
        move.w  d7,d5
3:      moveq   #0,d0
        move.b  (a3)+,d0
        ror.l   #8,d0
        lsr.l   d3,d0
        or.l    d0,(a4)
        add.l   d6,a4
        dbra    d5,3b
4:      add.w   d2,d4
5:      dbra    d1,2b
        movem.l (sp)+,d2-d7/a2-a4
        rts

| The hardware color of each pen, for each value of sshiftmd
pen_colors:
        .byte   0,15,1,2,4,6,3,5,7,8,9,10,12,14,11,13
        .byte   0,3,1,2,3,3,3,3,3,3,3,3,3,3,3,3
        .byte   0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1
        .even

        .comm   aes_clip,8
        .comm   button_events,EVENTS*EVENT
        .comm   buttons_in,2
        .comm   buttons_out,2
