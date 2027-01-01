| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - MFP set-up, 200 Hz clock and vertical blank

        .include "src/hw.inc"
        .text
        .globl  interrupts_init

| void interrupts_init(void)
| Start the system clocks and drop to interrupt level 3.
interrupts_init:
        lea     MFP_AER.w,a0
        moveq   #0,d0
        moveq   #10-1,d1            | AER ... IMRB
1:      move.b  d0,(a0)
        addq.l  #2,a0
        dbra    d1,1b
        move.b  #0x48,MFP_VR.w      | vectors at 0x100, software end-of-interrupt
        move.b  d0,MFP_TACR.w
        move.b  d0,MFP_TBCR.w

        pea     MSTE_CTL.w          | a Mega STE holds all interrupts back until it is told
        jsr     probe_byte
        addq.l  #4,sp
        tst.l   d0
        beq     1f
        move.b  #0x14,SCU_SYSTEM.w  | vertical and horizontal blank
        move.b  #0x60,SCU_VME.w     | MFP and serial chip
1:
        lea     quiet(pc),a0
        move.l  a0,etv_timer.w
        move.w  #20,_timer_ms.w
        move.w  #0x1111,tick4
        clr.l   _hz_200.w
        clr.l   _vbclock.w
        clr.l   _frclock.w
        clr.l   colorptr.w
        clr.l   screenpt.w
        move.w  #1,vblsem.w
        move.w  #8,nvbls.w
        lea     vbl_slots,a0
        move.l  a0,_vblqueue.w
        moveq   #8-1,d1
2:      clr.l   (a0)+
        dbra    d1,2b

        lea     clock(pc),a0
        move.l  a0,0x114.w
        lea     vbl(pc),a0
        move.l  a0,0x70.w
        move.b  #192,MFP_TCDR.w     | 2.4576 MHz / 64 / 192 = 200 Hz
        move.b  #0x50,MFP_TCDCR.w
        bset    #5,MFP_IMRB.w
        bset    #5,MFP_IERB.w
        move.w  #0x2300,sr
quiet:  rts

| 200 Hz.  Three ticks out of four touch no register at all.
clock:  addq.l  #1,_hz_200.w
        rol.w   tick4
        bcs.s   1f
        move.b  #0xDF,MFP_ISRB.w
        rte
1:      movem.l d0-d7/a0-a6,-(sp)
        bsr     keyboard_tick
        move.w  _timer_ms.w,-(sp)
        move.l  etv_timer.w,a0
        jsr     (a0)
        addq.l  #2,sp
        movem.l (sp)+,d0-d7/a0-a6
        move.b  #0xDF,MFP_ISRB.w
        rte

| Vertical blank: clocks, deferred palette and screen address, then the queue.
vbl:    addq.l  #1,_frclock.w
        subq.w  #1,vblsem.w
        bmi.s   9f
        movem.l d0-d7/a0-a6,-(sp)
        addq.l  #1,_vbclock.w
        bsr     mouse_tick
        tst.w   aes_tape                    | something is written down or played
        beq.s   0f
        jsr     aes_tick
0:      bsr     floppy_tick
        bsr     console_tick
        move.l  colorptr.w,d0
        beq.s   1f
        move.l  d0,a0
        lea     PALETTE.w,a1
        .rept   8
        move.l  (a0)+,(a1)+
        .endr
        clr.l   colorptr.w
1:      move.l  screenpt.w,d0
        beq.s   2f
        move.l  d0,_v_bas_ad.w
        bsr     set_physbase
        clr.l   screenpt.w
2:      move.w  nvbls.w,d7
        subq.w  #1,d7
        bmi.s   5f
        move.l  _vblqueue.w,a5
3:      move.l  (a5)+,d0
        beq.s   4f
        move.l  d0,a0
        movem.l d7/a5,-(sp)
        jsr     (a0)
        movem.l (sp)+,d7/a5
4:      dbra    d7,3b
5:      movem.l (sp)+,d0-d7/a0-a6
9:      addq.w  #1,vblsem.w
        rte

| Point the Shifter at d0.l.  The STE's low byte must come last: writing
| either of the others clears it.   changes d0
        .globl  set_physbase
set_physbase:
        move.w  d0,-(sp)
        swap    d0
        move.b  d0,VBASE_HI.w
        move.b  (sp),VBASE_MID.w
        move.w  (sp)+,d0
        move.b  d0,VBASE_LO.w
        rts

        .lcomm  vbl_slots,32
        .lcomm  tick4,2

| void screen_at(long address)              set_physbase for C
        .globl  screen_at
screen_at:
        move.l  4(sp),d0
        bra     set_physbase
