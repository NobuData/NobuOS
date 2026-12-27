| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - exception vectors and the crash record
|
| Exceptions nobody handles are saved in the documented proc_* variables and
| shown by crash_screen (crash.c).

        .include "src/hw.inc"
        .text
        .globl  vectors_init

| void vectors_init(void)
| Point vectors 2-63 at the crash entry and 64-255 at an rte.  Drivers and
| the trap handlers claim theirs afterwards.
vectors_init:
        lea     8.w,a0
        lea     stubs(pc),a1
        moveq   #62-1,d0
1:      move.l  a1,(a0)+
        addq.l  #4,a1
        dbra    d0,1b
        lea     ignore(pc),a1
        move.w  #192-1,d0
2:      move.l  a1,(a0)+
        dbra    d0,2b
        | The interrupts below level 4 are not crashes.
        lea     hbl(pc),a1
        move.l  a1,0x68.w
        lea     ignore(pc),a1
        move.l  a1,0x60.w           | spurious interrupt
        move.l  a1,0x70.w           | VBL, until interrupts_init
        rts

| The HBL line is always active; raise the interrupted code to level 3 so it
| is not hit again.
hbl:    move.w  d0,-(sp)
        move.w  2(sp),d0
        andi.w  #0x0700,d0
        bne.s   1f
        ori.w   #0x0300,2(sp)
1:      move.w  (sp)+,d0
ignore: rte

| One bsr per vector: the return address says which one fired.
stubs:  .rept   62
        bsr.w   crashed
        .endr

crashed:
        ori.w   #0x0700,sr
        movem.l d0-d7/a0-a6,proc_dregs.w
        move.l  (sp)+,d0
        lea     stubs+4(pc),a0
        sub.l   a0,d0
        lsr.l   #2,d0
        addq.l  #2,d0               | vector number
        move.b  d0,proc_enum.w
        move.l  sp,proc_dregs+15*4.w
        move.l  usp,a0
        move.l  a0,proc_usp.w
        move.l  sp,a0
        lea     proc_stk.w,a1
        moveq   #16-1,d1
1:      move.w  (a0)+,(a1)+
        dbra    d1,1b
        move.l  #0x12345678,proc_lives.w
        lea     STACKTOP,sp         | the old stack may be what broke
        move.l  d0,-(sp)
        jsr     crash_screen
2:      stop    #0x2700
        bra.s   2b
