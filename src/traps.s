| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - trap entry and the system calls that are entirely hardware or
| system-variable work.  Written from the published BIOS, XBIOS and GEMDOS
| documentation.
|
| Calling convention inside: a0 points at the caller's arguments, just past
| the function number, on whichever stack the caller used.  A call returns
| its result in d0 and may use d0-d2/a0-a2, which is all that programs may
| expect to lose.  Nothing is copied and nothing else is saved, so the
| overhead is one bounds check and one table jump.

        .include "src/hw.inc"
        .text
        .globl  traps_init,unimplemented,note,note_call

        .equ    EINVFN,-32

| Trap entry for `limit` calls in `table`; `frame` is the size of the
| exception frame, 6 bytes on the 68000 and 8 on later processors.
        .macro  ENTRY frame,table,limit,bad
        lea     \frame(sp),a0
        btst    #5,(sp)             | called from supervisor mode?
        bne.s   1f
        move.l  usp,a0
1:      move.w  (a0)+,d0
        cmpi.w  #\limit,d0
        bhs     \bad
        add.w   d0,d0
        add.w   d0,d0
        lea     \table(pc),a1
        move.l  (a1,d0.w),a1
        jsr     (a1)
        rte
        .endm

bios6:  ENTRY   6,bios_calls,BIOS_N,bad_bios
xbios6: ENTRY   6,xbios_calls,XBIOS_N,bad_xbios
dos6:   ENTRY   6,gemdos_calls,GEMDOS_N,bad_gemdos
bios8:  ENTRY   8,bios_calls,BIOS_N,bad_bios
xbios8: ENTRY   8,xbios_calls,XBIOS_N,bad_xbios
dos8:   ENTRY   8,gemdos_calls,GEMDOS_N,bad_gemdos

| void traps_init(int cpu)    cpu as cpu_type() reports it
traps_init:
        move.l  a2,-(sp)
        lea     bios6(pc),a0
        lea     xbios6(pc),a1
        lea     dos6(pc),a2
        clr.w   _longframe.w
        tst.l   8(sp)
        beq.s   1f
        lea     bios8(pc),a0
        lea     xbios8(pc),a1
        lea     dos8(pc),a2
        move.w  #1,_longframe.w
1:      move.l  a0,0xB4.w
        move.l  a1,0xB8.w
        move.l  a2,0x84.w
        lea     gem(pc),a0
        move.l  a0,0x88.w
        clr.w   unimplemented
        clr.l   seed
        move.l  (sp)+,a2
        rts

| ------------------------------------------------- calls that do not exist ---
| Each is counted and the last one kept, as trap number and function number,
| so that running a program shows what to write next.

bad_bios:
        moveq   #13,d1
        bra.s   1f
bad_xbios:
        cmpi.w  #200,d0
        beq.s   ikbd_in
        moveq   #14,d1
1:      bsr     note
        rte                         | d0 = function number, as TOS does

| long Ikbdin(int byte)                     XBIOS 200, NobuOS only
| A byte as if the keyboard controller had sent it: keys, and the packets of the
| mouse and the joysticks.  -1 sends nothing.  -> where the mouse pointer is
| then, x in the upper word and y in the lower.  For programs that test others
| by working the mouse and the keys; it may be called from an interrupt.
ikbd_in:
        move.w  (a0),d0
        bmi.s   1f
        move.w  sr,-(sp)
        ori.w   #0x0700,sr          | as in the interrupt of the controller
        ext.l   d0
        move.l  d0,-(sp)
        jsr     keyboard_byte
        addq.l  #4,sp
        move.w  (sp)+,sr
1:      move.l  mouse_x,d0
        rte
bad_gemdos:
        moveq   #1,d1
        bsr     note
        moveq   #EINVFN,d0
        rte
no_bios:
        moveq   #13,d1
        bra.s   2f
no_xbios:
        moveq   #14,d1
2:      lsr.w   #2,d0
        bra     note
no_gemdos:
        moveq   #1,d1
        lsr.w   #2,d0
        bsr     note
        moveq   #EINVFN,d0
        rts
| d1 = trap, d0.w = function: count it and remember it.  Extends d0; changes a0
| void note_call(int call)                  the same from the AES: 3
note_call:
        move.l  4(sp),d0
        moveq   #3,d1
| Remember call d0.w of kind d1.w as one there is not.   -> d0 = its number
note:   lea     unimplemented,a0
        addq.w  #1,(a0)+
        move.w  d1,(a0)+
        move.w  d0,(a0)
        ext.l   d0
        rts

| ------------------------------------------------------------------ tables ---
        .macro  CALLS none,from,to
        .rept   \to-\from+1
        .long   \none
        .endr
        .endm

bios_calls:
        CALLS   no_bios,0,0
        .long   bconstat            |  1
        .long   bconin              |  2
        .long   bconout             |  3
        .long   rwabs               |  4
        .long   setexc              |  5
        .long   tickcal             |  6
        .long   getbpb              |  7
        .long   bcostat             |  8
        .long   mediach             |  9
        .long   drvmap              | 10
        .long   kbshift             | 11
        .equ    BIOS_N,(.-bios_calls)/4

xbios_calls:
        CALLS   no_xbios,0,1
        .long   physbase            |  2
        .long   logbase             |  3
        .long   getrez              |  4
        .long   setscreen           |  5
        .long   setpalette          |  6
        .long   setcolor            |  7
        .long   floprd              |  8
        .long   flopwr              |  9
        .long   flopfmt             | 10
        CALLS   no_xbios,11,11
        .long   midiws              | 12
        .long   mfpint              | 13
        .long   iorec               | 14
        CALLS   no_xbios,15,15
        .long   keytbl              | 16
        .long   random              | 17
        .long   protobt             | 18
        .long   flopver             | 19
        CALLS   no_xbios,20,20
        .long   cursconf            | 21
        .long   settime             | 22
        .long   gettime             | 23
        .long   bioskeys            | 24
        .long   ikbdws              | 25
        .long   jdisint             | 26
        .long   jenabint            | 27
        .long   giaccess            | 28
        .long   offgibit            | 29
        .long   ongibit             | 30
        .long   xbtimer             | 31
        CALLS   no_xbios,32,33
        .long   kbdvbase            | 34
        .long   kbrate              | 35
        CALLS   no_xbios,36,36
        .long   vsync               | 37
        .long   supexec             | 38
        CALLS   no_xbios,39,40
        .long   floprate            | 41
        .long   dmaread             | 42
        .long   dmawrite            | 43
        CALLS   no_xbios,44,63
        .long   blitmode            | 64
        .equ    XBIOS_N,(.-xbios_calls)/4

gemdos_calls:
        .long   pterm0              | 0x00
        .long   cconin              | 0x01
        .long   cconout             | 0x02
        CALLS   no_gemdos,3,5
        .long   crawio              | 0x06
        .long   crawcin             | 0x07
        .long   cnecin              | 0x08
        .long   cconws              | 0x09
        .long   cconrs              | 0x0A
        .long   cconis              | 0x0B
        CALLS   no_gemdos,0x0C,0x0D
        .long   dsetdrv             | 0x0E
        CALLS   no_gemdos,0x0F,0x0F
        .long   cconos              | 0x10
        CALLS   no_gemdos,0x11,0x18
        .long   dgetdrv             | 0x19
        .long   fsetdta             | 0x1A
        CALLS   no_gemdos,0x1B,0x1F
        .long   super               | 0x20
        CALLS   no_gemdos,0x21,0x29
        .long   tgetdate            | 0x2A
        .long   tsetdate            | 0x2B
        .long   tgettime            | 0x2C
        .long   tsettime            | 0x2D
        CALLS   no_gemdos,0x2E,0x2E
        .long   fgetdta             | 0x2F
        .long   sversion            | 0x30
        .long   ptermres            | 0x31
        CALLS   no_gemdos,0x32,0x35
        .long   dfree               | 0x36
        CALLS   no_gemdos,0x37,0x38
        .long   dcreate             | 0x39
        .long   ddelete             | 0x3A
        .long   dsetpath            | 0x3B
        .long   fcreate             | 0x3C
        .long   fopen               | 0x3D
        .long   fclose              | 0x3E
        .long   fread               | 0x3F
        .long   fwrite              | 0x40
        .long   fdelete             | 0x41
        .long   fseek               | 0x42
        .long   fattrib             | 0x43
        CALLS   no_gemdos,0x44,0x44
        .long   fdup                | 0x45
        .long   fforce              | 0x46
        .long   dgetpath            | 0x47
        .long   malloc              | 0x48
        .long   mfree               | 0x49
        .long   mshrink             | 0x4A
        .long   pexec               | 0x4B
        .long   pterm               | 0x4C
        CALLS   no_gemdos,0x4D,0x4D
        .long   fsfirst             | 0x4E
        .long   fsnext              | 0x4F
        CALLS   no_gemdos,0x50,0x55
        .long   frename             | 0x56
        .long   fdatime             | 0x57
        .equ    GEMDOS_N,(.-gemdos_calls)/4

| ==================================================================== BIOS ===

| long Setexc(int number, long vector)      returns the old vector
| -1 only asks.  Works for the etv_ vectors at 0x100-0x102 too.
setexc: move.w  (a0)+,d1
        add.w   d1,d1
        add.w   d1,d1
        move.l  (a0),d2
        move.w  d1,a1
        move.l  (a1),d0
        tst.l   d2
        bmi.s   1f
        move.l  d2,(a1)
1:      rts

| long Tickcal(void)                        milliseconds per etv_timer tick
tickcal:
        moveq   #0,d0
        move.w  _timer_ms.w,d0
        rts

| long Drvmap(void)                         bit 0 = drive A
drvmap: move.l  _drvbits.w,d0
        rts

| =================================================================== XBIOS ===

| long Physbase(void)
physbase:
        moveq   #0,d0
        move.b  VBASE_HI.w,d0
        swap    d0
        move.b  VBASE_MID.w,d0
        lsl.w   #8,d0
        move.b  VBASE_LO.w,d0
        rts

| long Logbase(void)
logbase:
        move.l  _v_bas_ad.w,d0
        rts

| int Getrez(void)
getrez: moveq   #3,d0
        and.b   SHIFTMODE.w,d0
        rts

| void Setscreen(long logical, long physical, int rez)     negative = keep
setscreen:
        move.l  (a0)+,d0
        bmi.s   1f
        move.l  d0,_v_bas_ad.w
1:      move.l  (a0)+,d0
        bmi.s   2f
        bsr     set_physbase
2:      move.w  (a0),d0
        bmi.s   3f
        move.w  d0,-(sp)
        bsr   vsync               | change mode off screen
        move.w  (sp)+,d0
        cmpi.w  #2,d0
        bhi.s   3f                  | not a resolution of this machine
        move.b  d0,sshiftmd.w
        move.b  d0,SHIFTMODE.w
        bsr     console_init
3:      moveq   #0,d0
        rts

| void Setpalette(short *palette)           takes effect at the next VBL
setpalette:
        move.l  (a0),colorptr.w
        rts

| int Setcolor(int index, int colour)       returns the old colour; negative asks
setcolor:
        moveq   #15,d1
        and.w   (a0)+,d1
        add.w   d1,d1
        lea     PALETTE.w,a1
        adda.w  d1,a1
        moveq   #0,d0
        move.w  (a1),d0
        andi.w  #0x0FFF,d0
        move.w  (a0),d1
        bmi.s   1f
        move.w  d1,(a1)
1:      rts

| void Mfpint(int number, void (*vector)(void))
| Installs the vector and enables the interrupt.
mfpint: moveq   #15,d0
        and.w   (a0)+,d0
        move.l  (a0),a2
| d0 = MFP interrupt 0-15, a2 = vector
install:
        bsr.s   disable
        move.w  d0,d1
        add.w   d1,d1
        add.w   d1,d1
        lea     0x100.w,a1
        move.l  a2,(a1,d1.w)
        bra.s   enable

| void Jdisint(int number)
jdisint:
        moveq   #15,d0
        and.w   (a0),d0
| Mask, disable, and drop anything pending or in service.
| d0 = interrupt; keeps d0/a2
disable:
        bsr.s   mfpbit
        bclr    d1,MFP_IMRA-MFP_IERA(a1)
        bclr    d1,(a1)
        moveq   #-1,d2
        bclr    d1,d2
        move.b  d2,MFP_IPRA-MFP_IERA(a1)
        move.b  d2,MFP_ISRA-MFP_IERA(a1)
        rts

| void Jenabint(int number)
jenabint:
        moveq   #15,d0
        and.w   (a0),d0
enable: bsr.s   mfpbit
        bset    d1,(a1)
        bset    d1,MFP_IMRA-MFP_IERA(a1)
        rts

| d0 = interrupt 0-15 -> a1 = its IER, d1 = its bit.  8-15 are the A registers.
mfpbit: lea     MFP_IERA.w,a1
        move.w  d0,d1
        bclr    #3,d1
        bne.s   1f
        addq.l  #2,a1
1:      rts

| void Xbtimer(int timer, int control, int data, void (*vector)(void))
| Timers 0-3 are A-D.  A negative vector leaves the interrupt alone.
xbtimer:
        move.w  (a0)+,d0
        cmpi.w  #3,d0
        bhi.s   9f
        move.w  (a0)+,d2            | control
        lea     MFP_TACR.w,a1
        add.w   d0,d0
        move.w  sr,-(sp)
        ori.w   #0x0700,sr
        cmpi.w  #4,d0
        bhs.s   1f
        adda.w  d0,a1               | timer A or B: a control register each
        clr.b   (a1)
        move.b  1(a0),MFP_TADR-MFP_TACR(a1)
        move.b  d2,(a1)
        bra.s   4f
1:      andi.w  #7,d2               | C and D share one: 0ccc0ddd
        cmpi.w  #4,d0
        bne.s   3f
        lsl.w   #4,d2
        andi.b  #0x07,MFP_TCDCR.w
        move.b  1(a0),MFP_TCDR.w
        or.b    d2,MFP_TCDCR.w
        bra.s   4f
3:      andi.b  #0x70,MFP_TCDCR.w
        move.b  1(a0),MFP_TDDR.w
        or.b    d2,MFP_TCDCR.w
4:      move.w  (sp)+,sr
        addq.l  #2,a0
        move.l  (a0),d1
        bmi.s   9f
        move.l  d1,a2
        lsr.w   #1,d0
        move.b  timer_int(pc,d0.w),d0
        bra     install
9:      rts
timer_int:
        .byte   13,8,5,4

| int Giaccess(int data, int register)      register + 128 writes
giaccess:
        move.w  (a0)+,d1
        moveq   #0,d0
        move.w  (a0),d2
        move.w  sr,-(sp)
        ori.w   #0x0700,sr          | select and access must stay together
        lea     PSG_SEL.w,a1
        move.b  d2,d0
        andi.b  #15,d0
        move.b  d0,(a1)
        tst.b   d2
        bpl.s   1f
        move.b  d1,2(a1)
1:      move.b  (a1),d0
        move.w  (sp)+,sr
        rts

| void Offgibit(int mask)                   port A &= mask
offgibit:
        move.w  (a0),d1
        move.w  sr,-(sp)
        ori.w   #0x0700,sr
        lea     PSG_SEL.w,a1
        move.b  #14,(a1)
        and.b   (a1),d1
        bra.s   1f
| void Ongibit(int mask)                    port A |= mask
ongibit:
        move.w  (a0),d1
        move.w  sr,-(sp)
        ori.w   #0x0700,sr
        lea     PSG_SEL.w,a1
        move.b  #14,(a1)
        or.b    (a1),d1
1:      move.b  d1,2(a1)
        move.w  (sp)+,sr
        rts

| void Vsync(void)
vsync:  move.w  sr,-(sp)
        andi.w  #0xFBFF,sr          | let the VBL in
        move.l  _frclock.w,d0
1:      cmp.l   _frclock.w,d0
        beq.s   1b
        move.w  (sp)+,sr
        rts

| long Supexec(long (*function)(void))
| The function is ordinary compiled code and may use registers that a trap
| must keep, so this is the one call that saves them.
supexec:
        movem.l d3-d7/a3-a6,-(sp)
        move.l  (a0),a0
        jsr     (a0)
        movem.l (sp)+,d3-d7/a3-a6
        rts

| long Random(void)                         24 bits
| seed = seed * 3141592621 + 1, result seed >> 8, as documented.
        .globl  random
random: move.l  seed,d1
        bne.s   1f
        move.l  _hz_200.w,d1        | first call
        swap    d1
        or.l    _hz_200.w,d1
1:      move.w  d1,d0
        mulu    #0xE62D,d0          | low x low
        move.w  d1,d2
        mulu    #0xBB40,d2
        swap    d1
        mulu    #0xE62D,d1
        add.w   d1,d2
        swap    d2
        clr.w   d2
        add.l   d2,d0
        addq.l  #1,d0
        move.l  d0,seed
        lsr.l   #8,d0
        rts

| int Blitmode(int mode)                    bit 0 in use, bit 1 fitted; -1 asks
blitmode:
        moveq   #0,d0
        move.w  blit_state,d0
        move.w  (a0),d1
        bmi.s   1f
        andi.w  #1,d1
        btst    #1,d0
        beq.s   1f                  | nothing to switch on
        or.w    #2,d1
        move.w  d1,blit_state
1:      rts

| ================================================================== GEMDOS ===

| int Sversion(void)                        GEMDOS 0.32, bytes swapped
sversion:
        move.l  #0x2000,d0
        rts

| long Super(void *stack)
|   0      enter supervisor mode on the caller's own stack
|   1      ask: -1 in supervisor mode, 0 in user mode
|   other  user mode: enter with that stack.  supervisor mode: go back to
|          user mode with that supervisor stack.
| Returns the old supervisor stack when entering.
|
| The frame has to move to the new stack, so this never returns to ENTRY.
super:  addq.l  #4,sp               | drop ENTRY's return address
        move.l  (a0),d1
        cmpi.l  #1,d1
        beq     8f
        move.l  sp,a1
        move.w  (a1)+,d2            | sr
        move.l  (a1)+,a2            | pc
        tst.w   _longframe.w
        beq.s   1f
        addq.l  #2,a1
1:      btst    #13,d2
        bne.s   4f

        move.l  a1,d0               | old ssp, as it will be after the rte
        tst.l   d1
        bne.s   2f
        move.l  usp,a0
        move.l  a0,d1
2:      move.l  d1,a0
        bset    #13,d2
3:      tst.w   _longframe.w
        beq.s   5f
        clr.w   -(a0)
5:      move.l  a2,-(a0)
        move.w  d2,-(a0)
        move.l  a0,sp
        rte

4:      moveq   #0,d0
        tst.l   d1
        beq.s   9f                  | already there, nothing to restore
        move.l  a1,usp              | carry on with this stack in user mode
        move.l  d1,a0
        bclr    #13,d2
        bra.s   3b

8:      moveq   #0,d0
        btst    #5,(sp)
        beq.s   9f
        moveq   #-1,d0
9:      rte

        .globl  blit_state
        .lcomm  seed,4
        .comm   blit_state,2
        .comm   unimplemented,6     | count, last trap, last function
