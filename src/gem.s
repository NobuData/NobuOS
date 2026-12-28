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
        .globl  aes_trap,aes_switch,aes_first_stack,aes_button,aes_rest,aes_pointer,aes_hide,aes_show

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

        .comm   button_events,EVENTS*EVENT
        .comm   buttons_in,2
        .comm   buttons_out,2
