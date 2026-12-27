| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS tests - program start: run the tests, save the log as RESULT.TXT
        .text
        .globl  _start
_start: bsr     test_main
        clr.w   -(sp)
        pea     name(pc)
        move.w  #0x3C,-(sp)         | Fcreate
        trap    #1
        addq.l  #8,sp
        move.w  d0,d7
        bmi.s   1f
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
1:      clr.w   -(sp)               | Pterm0
        trap    #1
name:   .asciz  "RESULT.TXT"
        .even
