| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - boot display
|
| Everything is laid out on a 320x200 grid.  A colour monitor shows it as is;
| a mono monitor gets the same picture doubled to 640x400, with colours
| turned into patterns.  Both modes use 160 bytes per logical line.
|
| Text is not doubled: as on the ST, colour uses the 8x8 font and mono the
| 8x16 one, so a mono character is half as wide on the grid.  Text positions
| therefore count steps of 4 grid pixels: a character advances 2 steps in
| colour and 1 in mono.

        .include "src/hw.inc"
        .text
        .globl  font6x6,font8x8,font8x16
        .globl  video_init,fill,puts,putc,puthex,putdec

| Palette entries are written 0x0RGB with 0-15 levels; the STE keeps each
| gun's lowest bit in bit 3.
        .macro  RGB r,g,b
        .word   ((((\r)>>1)+(((\r)&1)<<3))<<8)+((((\g)>>1)+(((\g)&1)<<3))<<4)+((\b)>>1)+(((\b)&1)<<3)
        .endm
palette:
        RGB 14,14,14                | background
        RGB 2,2,3                   | text
        RGB 7,7,8                   | secondary text, rules
        RGB 10,11,11                | circuit board
        RGB 5,5,6                   | chip, untested
        RGB 3,10,5                  | chip, verified
        RGB 13,2,2                  | chip, failed
        RGB 12,10,5                 | contacts
        RGB 13,10,4                 | chip, written
        RGB 4,8,12                  | chip, march test
        RGB 14,14,14
        RGB 14,14,14
        RGB 14,14,14
        RGB 14,14,14
        RGB 14,14,14
        RGB 0,0,0
| Two alternating lines per colour for mono
patterns:
        .word   0x0000,0x0000, 0xFFFF,0xFFFF, 0xAAAA,0x5555, 0x8888,0x2222
        .word   0x0000,0x0000, 0xFFFF,0xFFFF, 0xF0F0,0x0F0F, 0xFFFF,0xFFFF
        .word   0xAAAA,0x5555, 0xEEEE,0xBBBB

| void video_init(void)
| Pick the mode from the monitor, clear the screen at _v_bas_ad, show it.
video_init:
        move.l  _v_bas_ad.w,a0
        move.w  #8000-1,d0
1:      clr.l   (a0)+
        dbra    d0,1b
        move.l  _v_bas_ad.w,d0
        bsr     set_physbase
        btst    #7,MFP_GPIP.w
        seq     v_mono
        beq.s   3f
        lea     palette(pc),a0
        lea     PALETTE.w,a1
        moveq   #15,d0
2:      move.w  (a0)+,(a1)+
        dbra    d0,2b
        move.b  #0,SHIFTMODE.w
        clr.b   sshiftmd.w
        rts
3:      move.w  #0x777,PALETTE.w
        move.b  #2,SHIFTMODE.w
        move.b  #2,sshiftmd.w
        rts

| Fill part of one 16-pixel column.
| in: d0.w column 0-19, d1.w y, d2.w height, d3.w pixel mask, d4.w colour
| keeps all registers
fill:   movem.l d0-d7/a0-a1,-(sp)
        move.l  _v_bas_ad.w,a0
        mulu    #160,d1
        adda.l  d1,a0
        lsl.w   #2,d0
        subq.w  #1,d2
        bmi.s   9f
        tst.b   v_mono
        bne.s   5f
        add.w   d0,d0
        adda.w  d0,a0
        move.w  d3,d5
        not.w   d5                  | d5 = pixels to keep
1:      move.w  d4,d6
        moveq   #3,d7
2:      and.w   d5,(a0)
        lsr.w   #1,d6
        bcc.s   3f
        or.w    d3,(a0)
3:      addq.l  #2,a0
        dbra    d7,2b
        lea     160-8(a0),a0
        dbra    d2,1b
        bra.s   9f
5:      adda.w  d0,a0
        bsr     double_word         | d3.l = doubled mask
        move.l  d3,d5
        not.l   d5
        lea     patterns(pc),a1
        lsl.w   #2,d4
        adda.w  d4,a1
        move.w  (a1),d6
        swap    d6
        move.w  (a1)+,d6
        and.l   d3,d6               | even line
        move.w  (a1),d7
        swap    d7
        move.w  (a1),d7
        and.l   d3,d7               | odd line
6:      and.l   d5,(a0)
        or.l    d6,(a0)
        and.l   d5,80(a0)
        or.l    d7,80(a0)
        lea     160(a0),a0
        dbra    d2,6b
9:      movem.l (sp)+,d0-d7/a0-a1
        rts

| d3.w -> d3.l with every bit doubled
double_word:
        movem.l d0-d1/a1,-(sp)
        lea     doubled(pc),a1
        moveq   #0,d0
        move.b  d3,d0
        add.w   d0,d0
        moveq   #0,d1
        move.w  d3,d1
        lsr.w   #8,d1
        add.w   d1,d1
        move.w  (a1,d1.w),d3
        swap    d3
        move.w  (a1,d0.w),d3
        movem.l (sp)+,d0-d1/a1
        rts

| Draw one character on the background colour.
| in: d0.w text step (even in colour), d1.w y, d2.b character, d3.w colour
| out: d0 = next text step.  keeps all other registers
putc:   movem.l d0-d7/a0-a1,-(sp)
        move.l  _v_bas_ad.w,a0
        mulu    #160,d1
        adda.l  d1,a0
        andi.w  #0x7F,d2
        subi.w  #32,d2
        bpl.s   1f
        moveq   #0,d2
1:      lsl.w   #3,d2
        tst.b   v_mono
        bne.s   5f
        lea     font8x8(pc),a1
        adda.w  d2,a1
        moveq   #7,d7
        lsr.w   #1,d0               | byte column
        move.w  d0,d4
        andi.w  #1,d0
        andi.w  #0xFFFE,d4
        lsl.w   #2,d4
        add.w   d4,d0
        adda.w  d0,a0
2:      move.b  (a1)+,d4
        move.w  d3,d5
        moveq   #3,d6
3:      moveq   #0,d2
        lsr.w   #1,d5
        bcc.s   4f
        move.b  d4,d2
4:      move.b  d2,(a0)
        addq.l  #2,a0
        dbra    d6,3b
        lea     160-8(a0),a0
        dbra    d7,2b
        movem.l (sp)+,d0-d7/a0-a1
        addq.w  #2,d0
        rts
5:      add.w   d2,d2
        lea     font8x16(pc),a1
        adda.w  d2,a1
        adda.w  d0,a0
        moveq   #15,d7
6:      move.b  (a1)+,(a0)
        lea     80(a0),a0
        dbra    d7,6b
        movem.l (sp)+,d0-d7/a0-a1
        addq.w  #1,d0
        rts

| Draw a zero-terminated string.
| in: a0 text, d0.w text step, d1.w y, d3.w colour
| out: d0 = next text step, a0 past the terminator, d2 changed
puts:
1:      move.b  (a0)+,d2
        beq.s   2f
        bsr     putc
        bra.s   1b
2:      rts

| Draw the low d4.w hex digits of d5.l.   in: d0 text step, d1 y, d3 colour
| out: d0 = next text step.  changes d2
puthex: movem.l d4-d6,-(sp)
        move.w  d4,d6
        neg.w   d6
        addq.w  #8,d6
        lsl.w   #2,d6               | bits to discard at the top
        lsl.l   d6,d5
        subq.w  #1,d4
1:      rol.l   #4,d5
        moveq   #15,d2
        and.w   d5,d2
        addi.b  #'0',d2
        cmpi.b  #'9',d2
        bls.s   2f
        addq.b  #7,d2
2:      bsr     putc
        dbra    d4,1b
        movem.l (sp)+,d4-d6
        rts

| Draw d5.w in decimal.   in: d0 text step, d1 y, d3 colour
| out: d0 = next text step.  changes d2
putdec: movem.l d4-d5,-(sp)
        moveq   #0,d4
        andi.l  #0xFFFF,d5
1:      divu    #10,d5
        swap    d5
        move.w  d5,-(sp)
        addq.w  #1,d4
        clr.w   d5
        swap    d5
        bne.s   1b
2:      move.w  (sp)+,d2
        addi.b  #'0',d2
        bsr     putc
        subq.w  #1,d4
        bne.s   2b
        movem.l (sp)+,d4-d5
        rts

        .include "build/tables.inc"
