| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| Start of a program, the way Atari documents it: keep what the program needs
| and hand the rest of memory back.  long main(struct page *page)
        .equ    STACK,  2048
        .text
        .globl  _start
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
        move.l  a5,-(sp)
        jsr     main
        move.w  d0,-(sp)
        move.w  #0x4C,-(sp)         | Pterm
        trap    #1
