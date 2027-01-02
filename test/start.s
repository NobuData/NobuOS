| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS tests - start of a test program: keep what it needs of memory, run
| the tests, and save the log under the name the program gives in result_name.
        .equ    STACK,  16384
        .text
        .globl  _start
        .weak   test_end
_start: move.l  4(sp),a5
        move.l  0x18(a5),d0
        add.l   0x1C(a5),d0         | end of the bss
        addi.l  #STACK+3,d0
        andi.b  #-4,d0
        move.l  d0,sp
        sub.l   a5,d0
        move.l  d0,-(sp)
        move.l  a5,-(sp)
        clr.w   -(sp)
        move.w  #0x4A,-(sp)         | Mshrink
        trap    #1
        lea     12(sp),sp
        jsr     test_main
        clr.w   -(sp)
        pea     result_name
        move.w  #0x3C,-(sp)         | Fcreate
        trap    #1
        addq.l  #8,sp
        move.w  d0,d7
        bmi.s   2f
        lea     test_log,a0
        moveq   #0,d0
        move.w  4(a0),d0
        pea     10(a0)
        move.l  d0,-(sp)
        move.w  d7,-(sp)
        move.w  #0x40,-(sp)         | Fwrite
        trap    #1
        lea     12(sp),sp
        move.w  d7,-(sp)
        move.w  #0x3E,-(sp)         | Fclose
        trap    #1
        addq.l  #4,sp
1:      move.l  #test_end,d0        | a program may have something to do when the log is saved
        beq.s   3f
        move.l  d0,a0
        jsr     (a0)
3:      clr.w   -(sp)               | Pterm0
        trap    #1
2:      pea     sorry(pc)
        move.w  #9,-(sp)            | Cconws
        trap    #1
        addq.l  #6,sp
        bra.s   1b
sorry:  .asciz  "\r\nThe results could not be saved:\r\nthe disk cannot be written to.\r\n"
        .even
