| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| Start of a desk accessory, the way Atari documents it: the base page is in a0, the memory
| ends with the bss, and the stack is the accessory's own business.  If a0 is 0 the same file
| has been started as a program.  long main(struct page *page, long accessory)
        .equ    STACK,  2048
        .text
        .globl  _start
_start: move.l  a0,d3
        bne     1f
        move.l  4(sp),a5
        lea     stack+STACK,sp
        move.l  0x18(a5),d0
        add.l   0x1C(a5),d0         | end of the bss
        sub.l   a5,d0
        move.l  d0,-(sp)
        move.l  a5,-(sp)
        clr.w   -(sp)
        move.w  #0x4A,-(sp)         | Mshrink
        trap    #1
        lea     12(sp),sp
        clr.l   -(sp)
        move.l  a5,-(sp)
        bra     2f
1:      lea     stack+STACK,sp
        move.l  d3,-(sp)
        move.l  d3,-(sp)
2:      bsr     main
        move.w  d0,-(sp)
        move.w  #0x4C,-(sp)         | Pterm
        trap    #1

        .bss
        .balign 4
stack:  .space  STACK
