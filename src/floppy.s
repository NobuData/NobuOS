| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - floppy disks: the controller, and the BIOS disk calls on top of it
|
| Reading uses the controller's multiple-sector command, so a whole track comes
| in during one turn of the disk.  The DMA chip counts the sectors; when the last
| byte has arrived, the command is cut off.
|
| Writing goes sector by sector, because only then does the controller say of each
| whether it went well.  The gap between two sectors lasts some two milliseconds,
| long enough to start the next one in, so a track still takes a single turn.
| Another turn reads it back, unless a program has cleared _fverify.  Formatting takes the
| same two turns: the next track is ready before its beginning comes by.

        .include "src/hw.inc"
        .text
        .globl  floppy_vectors,floppy_init,floppy_tick,floppy_same
        .globl  do_rw,parse_bpb
        .globl  floprd,flopwr,flopver,flopfmt,protobt,floprate,rwabs,getbpb,mediach

        .equ    FDC,        0xFFFF8604      | data: controller register, or sector count
        .equ    DMA_MODE,   0xFFFF8606      | which one; reading: status
        .equ    DMA_HIGH,   0xFFFF8609
        .equ    DMA_MID,    0xFFFF860B
        .equ    DMA_LOW,    0xFFFF860D

        | Mode words: controller registers, and the sector counter
        .equ    R_COMMAND,  0x80
        .equ    R_TRACK,    0x82
        .equ    R_SECTOR,   0x84
        .equ    R_DATA,     0x86
        .equ    R_COUNT,    0x90
        .equ    M_WRITE,    0x100

        | Controller status
        .equ    S_NOTFOUND, 4
        .equ    S_CRC,      3
        .equ    S_PROTECT,  6
        .equ    S_TRACK0,   2
        .equ    S_LOST,     2               | after reading or writing
        .equ    S_MOTOR,    7

        .equ    EDRVNR,     -2              | drive not ready
        .equ    E_CRC,      -4
        .equ    EBADRQ,     -5
        .equ    E_SEEK,     -6
        .equ    ESECNF,     -8
        .equ    EWRITF,     -10
        .equ    EWRPRO,     -13
        .equ    E_CHNG,     -14
        .equ    EUNDEV,     -15
        .equ    EBADSF,     -16             | bad sectors
        .equ    EOTHER,     -17             | another disk, please

| void floppy_vectors(void)                 the hooks hard disk drivers use too
floppy_vectors:
        lea     do_bpb(pc),a0
        move.l  a0,hdv_bpb.w
        lea     do_rw(pc),a0
        move.l  a0,hdv_rw.w
        lea     do_mediach(pc),a0
        move.l  a0,hdv_mediach.w
        lea     none(pc),a0
        move.l  a0,hdv_boot.w
        move.l  a0,hdv_init.w
        move.l  #disk_buffer,_dskbufp.w
        move.w  #3,seekrate.w
        move.w  #1,_fverify.w
        clr.w   _nflops.w
        clr.w   single
        clr.w   disk_in
        clr.w   _bootdev.w
        st      flock.w                     | nothing to watch yet
        lea     state,a0
        moveq   #STATE*2/2-1,d0
1:      clr.w   (a0)+
        dbra    d0,1b
        rts
none:   moveq   #0,d0
        rts

        | What is known of each drive
        .equ    T_TRACK,    0               | where the head is; -1 = no idea
        .equ    T_SECTORS,  2               | in a track; 0 = disk not looked at
        .equ    T_SIDES,    4
        .equ    T_PROTECT,  6               | the sensor saw light blocked: a disk
        .equ    T_USED,     8               |   may have been changed.  last use
        .equ    STATE,      12

| void floppy_init(void)                    find out which drives there are
floppy_init:
        movem.l d2-d7/a2-a6,-(sp)
        moveq   #0,d3
1:      bsr     drive_state
        move.w  #-1,T_TRACK(a5)
        move.w  #-1,T_PROTECT(a5)
        moveq   #0,d4
        bsr     select
        bsr     restore
        bne     2f
        addq.w  #1,_nflops.w
        moveq   #0,d0
        bset    d3,d0
        or.l    d0,_drvbits.w
2:      addq.w  #1,d3
        cmpi.w  #2,d3
        bne     1b
        cmpi.w  #1,_nflops.w
        bne     3f
        move.w  #1,single                   | drive B is another disk in the same drive
        ori.l   #3,_drvbits.w
3:      clr.w   flock.w
        movem.l (sp)+,d2-d7/a2-a6
        rts

| d0 = drive 0 or 1 as programs count them.  With a single drive both are the same one, and
| somebody has to change the disk if the other one is in it.
| -> d0 = 0 or an error (flags set)         changes d1/a0-a1
disk_for:
        tst.w   single
        bne     1f
        cmp.w   _nflops.w,d0
        bhs     8f
        moveq   #0,d0
        rts
1:      cmp.w   disk_in,d0
        beq     3f
        move.w  d0,-(sp)
        move.w  d0,-(sp)
        move.w  #EOTHER,-(sp)
        move.l  etv_critic.w,a0
        jsr     (a0)
        addq.l  #4,sp
        move.w  (sp)+,d1
        cmpi.l  #0x10000,d0
        bne     7f
        move.w  d1,disk_in
        lea     state,a0                    | the head stays where it is; all else is to
        lea     STATE(a0),a1                |   be looked at
        tst.w   d1
        bne     2f
        exg     a0,a1
2:      move.w  T_TRACK(a0),T_TRACK(a1)
        move.w  #1,T_PROTECT(a1)
        move.l  _hz_200.w,d0
        subi.l  #1000,d0
        move.l  d0,T_USED(a1)
3:      moveq   #0,d0
        rts
7:      moveq   #EOTHER,d0
        rts
8:      moveq   #EUNDEV,d0
        rts

| d3 = drive -> a5 = what is known of it
drive_state:
        lea     state,a5
        tst.w   d3
        beq     1f
        lea     STATE(a5),a5
1:      rts

| d3 = drive as the hardware counts -> whose disk is in it
real:   tst.w   single
        beq     1f
        move.w  disk_in,d3
1:      rts

| -------------------------------------------------------------- controller ---

| The chips need a pause between accesses, whatever the processor.  An access
| to the MFP takes the same time on all of them.
        .macro  PAUSE
        tst.b   MFP_GPIP.w
        tst.b   MFP_GPIP.w
        .endm

| Write d1 to register d0.
put:    move.w  d0,DMA_MODE.w
        PAUSE
        move.w  d1,FDC.w
        PAUSE
        rts

| -> d0 = status, which also takes back the controller's interrupt
fdc_status:
        move.w  #R_COMMAND,DMA_MODE.w
        PAUSE
        move.w  FDC.w,d0
        PAUSE
        andi.w  #0xFF,d0
        rts

| Select drive d3, side d4.                 changes d0-d1
select: moveq   #2,d1
        tst.w   single
        bne     1f
        lsl.w   d3,d1                       | lines are active low: bit 1 = A, 2 = B
1:
        eori.w  #7,d1
        move.w  d4,d0
        eor.w   d0,d1                       | bit 0: 1 = first side
lines:  move.w  sr,-(sp)
        ori.w   #0x0700,sr
        move.b  #14,PSG_SEL.w
        move.b  PSG_SEL.w,d0
        andi.b  #0xF8,d0
        or.b    d1,d0
        move.b  d0,PSG_DATA.w
        move.w  (sp)+,sr
        rts

| Wait for the controller to finish, d2 ticks of 5 ms at most.
| -> eq if it did.                          changes d0
wait:   move.l  _hz_200.w,d0
        ext.l   d2
        add.l   d0,d2
1:      btst    #5,MFP_GPIP.w
        beq     2f
        cmp.l   _hz_200.w,d2
        bhi     1b
        bsr     stop
        moveq   #1,d0
2:      rts

| Cut off whatever the controller is doing.   changes d0-d1
| Twice: only when it had nothing to do does its status show the sensors.
stop:   bsr     1f
1:      moveq   #0,d1
        move.b  #0xD0,d1
        move.w  #R_COMMAND,d0
        bsr     put
        moveq   #20-1,d0                    | it needs some 30 microseconds
2:      tst.b   MFP_GPIP.w
        dbra    d0,2b
        bra     fdc_status

| Head to track 0.  -> eq if it got there    changes d0-d2
restore:
        move.w  seekrate.w,d1
        move.w  #R_COMMAND,d0
        bsr     put
        move.w  #600,d2
        bsr     wait
        bne     8f
        bsr     fdc_status
        btst    #S_TRACK0,d0
        beq     8f
        clr.w   T_TRACK(a5)
        moveq   #0,d0
        rts
8:      move.w  #-1,T_TRACK(a5)
        moveq   #1,d0
        rts

| Head to track d5.  -> eq if all went well  changes d0-d2
seek:   move.w  T_TRACK(a5),d1
        bpl     1f
        bsr     restore
        bne     9f
        moveq   #0,d1
1:      move.w  #R_TRACK,d0                 | the other drive may have used it
        bsr     put
        cmp.w   d1,d5
        beq     9f
        move.w  d5,d1
        move.w  #R_DATA,d0
        bsr     put
        moveq   #0x10,d1
        or.w    seekrate.w,d1
        move.w  #R_COMMAND,d0
        bsr     put
        move.w  #600,d2
        bsr     wait
        bne     8f
        bsr     fdc_status
        move.w  d5,T_TRACK(a5)
        moveq   #0,d0
        rts
8:      move.w  #-1,T_TRACK(a5)
        moveq   #1,d0
9:      rts

| Read d7 sectors from one track into even address a4.
| d3 = drive, d4 = side, d5 = track, d6 = first sector, from 1 up
| -> d0 = 0 or an error                     changes d1-d2/a0-a1/a5
read_track:
        move.w  sr,-(sp)
        move.w  #0x2300,sr                  | the timeouts need the clock
        st      flock.w
        move.w  d3,last_drive
        bsr     drive_state
        move.w  #3,-(sp)                    | attempts
1:      bsr     select
        bsr     seek
        bne     7f

        | Address, then clear the DMA chip by changing its direction twice
        move.l  a4,d0
        move.b  d0,DMA_LOW.w
        lsr.l   #8,d0
        move.b  d0,DMA_MID.w
        lsr.l   #8,d0
        move.b  d0,DMA_HIGH.w
        move.w  #R_COUNT+M_WRITE,DMA_MODE.w
        PAUSE
        move.w  #R_COUNT,d0
        move.w  d7,d1
        bsr     put
        move.w  d6,d1
        move.w  #R_SECTOR,d0
        bsr     put
        move.w  #0x90,d1                    | read, several sectors
        move.w  #R_COMMAND,d0
        bsr     put

        | Done when the last byte is there.  Starting the motor takes up to
        | six turns, finding out that a sector is missing five more.
        moveq   #0,d0
        move.w  d7,d0
        moveq   #9,d1
        lsl.l   d1,d0
        add.l   a4,d0
        move.l  d0,a1                       | a1 = end
        move.l  _hz_200.w,d2
        addi.l  #700,d2
2:      btst    #5,MFP_GPIP.w               | it gave up
        beq     4f
        moveq   #0,d0
        move.b  DMA_HIGH.w,d0
        swap    d0
        move.b  DMA_MID.w,d0
        lsl.w   #8,d0
        move.b  DMA_LOW.w,d0
        cmpa.l  d0,a1
        beq     3f
        cmp.l   _hz_200.w,d2
        bhi     2b
        bsr     stop
        moveq   #EDRVNR,d2                  | no disk: trying again would take as long
        bra     6f
        | A bad last sector is only reported after its data.
3:      moveq   #100-1,d0
31:     btst    #5,MFP_GPIP.w
        beq     4f
        dbra    d0,31b
        bsr     stop
        moveq   #0,d2
        bra     6f
4:      bsr     fdc_status
        moveq   #E_CRC,d2
        btst    #S_CRC,d0
        bne     41f
        moveq   #ESECNF,d2
41:     bsr     stop                        | also makes the sensors readable again
5:      subq.w  #1,(sp)
        beq     6f
        move.w  #-1,T_TRACK(a5)             | the head may be off the track
        bra     1b
7:      moveq   #E_SEEK,d2
        subq.w  #1,(sp)
        bne     1b
        moveq   #EDRVNR,d2
6:      addq.l  #2,sp
        move.l  _hz_200.w,T_USED(a5)
        clr.w   flock.w
        move.w  (sp)+,sr
        move.l  d2,d0
        rts

| Write d7 sectors to one track from even address a4.   As for read_track.
write_track:
        move.w  sr,-(sp)
        move.w  #0x2300,sr
        st      flock.w
        move.w  d3,last_drive
        movem.l d6-d7/a2-a3,-(sp)
        bsr     drive_state
        move.w  #3,-(sp)                    | attempts
1:      move.w  2+2(sp),d6                  | as given: low words of d6 and d7
        move.w  2+6(sp),d7
        move.l  a4,a3
        bsr     select
        bsr     seek
        bne     7f
2:      move.l  a3,a0
        moveq   #M_WRITE>>8,d1
        bsr     one_sector
        bne     5f
        lea     512(a3),a3
        addq.w  #1,d6
        subq.w  #1,d7
        bne     2b

        tst.w   _fverify.w
        beq     4f
        move.w  2+2(sp),d6
        move.w  2+6(sp),d7
        move.l  a4,a3
3:      move.l  _dskbufp.w,a0
        lea     512(a0),a0
        move.l  a0,a2
        moveq   #0,d1
        bsr     one_sector
        bne     5f
        moveq   #512/16-1,d0
31:     cmpm.l  (a2)+,(a3)+
        bne     32f
        cmpm.l  (a2)+,(a3)+
        bne     32f
        cmpm.l  (a2)+,(a3)+
        bne     32f
        cmpm.l  (a2)+,(a3)+
        dbne    d0,31b
        bne     32f
        addq.w  #1,d6
        subq.w  #1,d7
        bne     3b
4:      moveq   #0,d2
        bra     6f
32:     moveq   #EWRITF,d2
5:      cmpi.w  #EWRPRO,d2                  | trying again would not help
        beq     6f
        cmpi.w  #EDRVNR,d2
        beq     6f
        subq.w  #1,(sp)
        beq     6f
        bsr     stop
        move.w  #-1,T_TRACK(a5)
        bra     1b
7:      moveq   #E_SEEK,d2
        subq.w  #1,(sp)
        bne     1b
        moveq   #EDRVNR,d2
6:      addq.l  #2,sp
        ext.l   d2
        move.l  d2,-(sp)
        bsr     stop                        | the sensors can be read again
        move.l  (sp)+,d2
        movem.l (sp)+,d6-d7/a2-a3
        move.l  _hz_200.w,T_USED(a5)
        clr.w   flock.w
        move.w  (sp)+,sr
        move.l  d2,d0
        rts

| Move sector d6 between the disk and even address a0; d1 = 1 to write, 0 to read.
| The head is on the track.  -> d2 = 0 or an error (flags set)    changes d0-d1/a1
one_sector:
        move.l  a0,d0
        move.b  d0,DMA_LOW.w
        lsr.l   #8,d0
        move.b  d0,DMA_MID.w
        lsr.l   #8,d0
        move.b  d0,DMA_HIGH.w
        lsl.w   #8,d1
        move.w  d1,a1                       | the direction, part of every mode word
        move.w  #R_COUNT,d0
        or.w    d1,d0
        eori.w  #M_WRITE,d0                 | changing it clears the DMA chip
        move.w  d0,DMA_MODE.w
        PAUSE
        eori.w  #M_WRITE,d0
        moveq   #1,d1
        bsr     put
        move.w  a1,d0
        ori.w   #R_SECTOR,d0
        move.w  d6,d1
        bsr     put
        move.w  a1,d0
        move.w  #0x80,d1                    | read
        tst.w   d0
        beq     1f
        move.w  #0xA0,d1                    | write
1:      ori.w   #R_COMMAND,d0
        bsr     put
        move.w  #700,d2
        bsr     wait
        bne     8f
        bsr     fdc_status
        moveq   #0,d2
        andi.w  #0x5C,d0                    | protected, not found, CRC, data lost
        beq     9f
        moveq   #EWRPRO,d2
        btst    #S_PROTECT,d0
        bne     9f
        moveq   #ESECNF,d2
        btst    #S_NOTFOUND,d0
        bne     9f
        moveq   #E_CRC,d2
        btst    #S_CRC,d0
        bne     9f
        moveq   #EWRITF,d2
        bra     9f
8:      moveq   #EDRVNR,d2
9:      tst.l   d2
        rts

| void floppy_tick(void)                    every vertical blank
| Let go of the drives once the motor has stopped, and watch for the disk being
| changed: sliding it in or out covers the write protection sensor.
floppy_tick:
        tst.w   flock.w
        bne     9f
        move.w  _frclock+2.w,d3
        andi.w  #7,d3
        bne     9f
        bsr     fdc_status
        btst    #S_MOTOR,d0
        beq     1f
        move.w  last_drive,d3               | still selected, and still turning
        btst    #S_PROTECT,d0
        beq     9f
        bsr     drive_state
        move.w  #1,T_PROTECT(a5)
        rts
1:      move.w  _frclock+2.w,d3
        lsr.w   #3,d3
        andi.w  #1,d3                       | one drive, then the other
        cmp.w   _nflops.w,d3
        bhs     8f
        bsr     real
        moveq   #0,d4
        bsr     select
        bsr     drive_state
        PAUSE
        bsr     fdc_status
        btst    #S_PROTECT,d0
        beq     8f
        move.w  #1,T_PROTECT(a5)
8:      moveq   #7,d1
        bsr     lines                       | no drive selected
9:      rts

| ------------------------------------------------------------- BIOS, XBIOS ---

| long Floprd(void *buffer, long unused, int drive, int sector, int track,
|             int side, int count)
floprd: lea     read_track(pc),a1
        bra     1f
| long Flopwr(...)                          the same arguments
flopwr: lea     write_track(pc),a1
1:      bsr     files_sync
        movem.l d3-d7/a3-a6,-(sp)
        move.l  a1,a3
        move.l  (a0)+,a4
        addq.l  #4,a0
        movem.w (a0),d3/d6
        move.w  4(a0),d5
        movem.w 6(a0),d4/d7
        cmp.w   _nflops.w,d3
        bhs     1f
        bsr     real
        move.w  a4,d0
        btst    #0,d0
        bne     1f
        jsr     (a3)
        lea     write_track(pc),a0
        cmpa.l  a0,a3
        bne     2f
        move.l  d0,-(sp)
        move.w  d3,d0
        bsr     cache_forget
        move.l  (sp)+,d0
        bra     2f
1:      moveq   #EBADRQ,d0
2:      movem.l (sp)+,d3-d7/a3-a6
        rts

| long Flopver(int *bad, long unused, int drive, int sector, int track, int side,
|              int count)                   read sectors only to see if they are good
| Leaves a list of those that are not, ending with 0.
flopver:
        bsr     files_sync
        movem.l d3-d7/a3-a6,-(sp)
        move.l  (a0)+,a3
        addq.l  #4,a0
        movem.w (a0),d3/d6
        move.w  4(a0),d5
        movem.w 6(a0),d4/d7
        cmp.w   _nflops.w,d3
        bhs     8f
        bsr     real
        move.w  d7,a6                       | read_track wants a count of 1 in d7
        bra     3f
1:      moveq   #1,d7
        move.l  _dskbufp.w,a4
        bsr     read_track
        tst.l   d0
        beq     2f
        moveq   #EDRVNR,d1
        cmp.l   d1,d0
        beq     9f
        move.w  d6,(a3)+
2:      addq.w  #1,d6
        subq.w  #1,a6
3:      move.w  a6,d0
        bne     1b
        clr.w   (a3)
        moveq   #0,d0
        bra     9f
8:      moveq   #EBADRQ,d0
9:      movem.l (sp)+,d3-d7/a3-a6
        rts

| -------------------------------------------------------------- formatting ---

        | A track as the controller wants it.  $F5 becomes a sync mark, $F7 a checksum.
        .equ    TRACK_BYTES, 6656           | more than a turn, also when the drive is slow
        .equ    MOST_SECTORS, 10

| Build a track at a4: d4 = side, d5 = track, d6 = sectors, d7 = contents, a2 = their order.
| Words and longs only, so it is ready before the disk has turned to its beginning again.
|                                           changes d0-d2/a0-a1
build_track:
        move.l  a4,a0
        move.l  #0x4E4E4E4E,d2
        moveq   #60/4-1,d0
1:      move.l  d2,(a0)+
        dbra    d0,1b
        move.l  a2,a1
        movem.l d3/d6-d7,-(sp)
        move.w  d7,d3
        ror.w   #8,d7
        move.w  d7,d1                       | the contents start at an odd address: turned round
        swap    d7
        move.w  d1,d7
2:      moveq   #0,d0
        move.l  d0,(a0)+
        move.l  d0,(a0)+
        move.l  d0,(a0)+
        move.l  #0xF5F5F5FE,(a0)+
        move.b  d5,(a0)+
        move.b  d4,(a0)+
        move.b  (a1)+,(a0)+
        move.b  #2,(a0)+                    | 512 bytes
        move.w  #0xF74E,(a0)+
        move.l  d2,(a0)+
        move.l  d2,(a0)+
        move.l  d2,(a0)+
        move.l  d2,(a0)+
        move.l  d2,(a0)+
        move.w  #0x4E00,(a0)+
        move.l  d0,(a0)+
        move.l  d0,(a0)+
        move.w  d0,(a0)+
        move.l  #0x00F5F5F5,(a0)+
        move.w  d3,d1
        lsr.w   #8,d1
        ori.w   #0xFB00,d1
        move.w  d1,(a0)+
        moveq   #508/4/8-1,d0               | 510 of the other 511 bytes
3:      .rept   8
        move.l  d7,(a0)+
        .endr
        dbra    d0,3b
        .rept   (510-508/4/8*32)/4
        move.l  d7,(a0)+
        .endr
        move.w  d7,(a0)+
        move.b  d3,(a0)+
        move.b  #0xF7,(a0)+
        moveq   #40/4-1,d0
4:      move.l  d2,(a0)+
        dbra    d0,4b
        subq.w  #1,d6
        bne     2b
        lea     TRACK_BYTES(a4),a1
        move.l  a1,d0
        sub.l   a0,d0
        lsr.w   #2,d0
        subq.w  #1,d0
5:      move.l  d2,(a0)+
        dbra    d0,5b
        movem.l (sp)+,d3/d6-d7
        rts

| long Flopfmt(void *buffer, int *order, int drive, int sectors, int track, int side,
|              int interleave, long magic, int contents)
| Write a track from scratch and read it back.  The buffer needs 8 KB; it comes back with the
| list of bad sectors, ending with 0.  An interleave of -1 takes the sectors in the `order`
| given, as words.  The disk counts as changed.
flopfmt:
        bsr     files_sync
        movem.l d3-d7/a2-a6,-(sp)
        move.l  (a0)+,a4
        move.l  (a0)+,a1
        move.w  (a0)+,d3
        move.w  (a0)+,d6
        move.w  (a0)+,d5
        move.w  (a0)+,d4
        move.w  (a0)+,d2                    | interleave
        cmpi.l  #0x87654321,(a0)+
        bne     90f
        move.w  (a0),d7
        cmp.w   _nflops.w,d3
        bhs     90f
        cmpi.w  #1,d4
        bhi     90f
        cmpi.w  #85,d5
        bhi     90f
        move.w  d6,d0
        subq.w  #1,d0
        cmpi.w  #MOST_SECTORS,d0
        bhs     90f
        move.w  a4,d1
        btst    #0,d1
        bne     90f
        bsr     real

        | Which sector is where
        lea     order,a2
        move.l  a2,a0
        tst.w   d2
        bpl     2f
        move.l  a1,d1
        beq     2f
1:      move.w  (a1)+,d1
        move.b  d1,(a0)+
        dbra    d0,1b
        bra     5f
2:      cmp.w   d6,d2
        bhs     21f                         | also those below 0
        tst.w   d2
        bne     22f
21:     moveq   #1,d2
22:     clr.l   (a2)
        clr.l   4(a2)
        clr.w   8(a2)
        moveq   #1,d1                       | the sector
        moveq   #0,d0                       | the place
3:      tst.b   0(a2,d0.w)
        beq     4f
        addq.w  #1,d0
        cmp.w   d6,d0
        blo     3b
        moveq   #0,d0
        bra     3b
4:      move.b  d1,0(a2,d0.w)
        add.w   d2,d0
        cmp.w   d6,d0
        blo     41f
        sub.w   d6,d0
41:     addq.w  #1,d1
        cmp.w   d6,d1
        bls     3b

5:      move.w  sr,-(sp)
        move.w  #0x2300,sr
        st      flock.w
        move.w  d3,last_drive
        bsr     drive_state
        clr.w   T_SECTORS(a5)               | whatever was known of the disk is over
        move.w  d5,d0
        or.w    d4,d0
        bne     51f
        move.w  #-1,T_TRACK(a5)             | the first one: find out where the head is
51:     bsr     select
        move.w  T_TRACK(a5),-(sp)
        bsr     build_track
        bsr     seek
        bne     84f

        move.l  a4,d0
        move.b  d0,DMA_LOW.w
        lsr.l   #8,d0
        move.b  d0,DMA_MID.w
        lsr.l   #8,d0
        move.b  d0,DMA_HIGH.w
        move.w  #R_COUNT,DMA_MODE.w
        PAUSE
        move.w  #R_COUNT+M_WRITE,d0
        moveq   #TRACK_BYTES/512,d1
        bsr     put
        moveq   #0xF0-0x100,d1              | write a track
        cmp.w   (sp)+,d5
        beq     6f
        moveq   #0xF4-0x100,d1              | the head has moved: let it come to rest
6:      andi.w  #0xFF,d1
        move.w  #R_COMMAND+M_WRITE,d0
        bsr     put
        move.w  #700,d2
        bsr     wait
        bne     85f
        bsr     fdc_status
        moveq   #EWRPRO,d2
        btst    #S_PROTECT,d0
        bne     86f
        moveq   #EWRITF,d2
        btst    #S_LOST,d0
        bne     86f

        | Read it back in the order in which the sectors pass by
        move.l  a4,a3                       | the list
        move.w  d6,d7
7:      moveq   #0,d6
        move.b  (a2)+,d6
        move.l  _dskbufp.w,a0
        moveq   #0,d1
        bsr     one_sector
        beq     8f
        cmpi.w  #EDRVNR,d2
        beq     86f
        move.w  d6,(a3)+
8:      subq.w  #1,d7
        bne     7b
        moveq   #0,d2
        cmpa.l  a3,a4
        beq     87f
        moveq   #EBADSF,d2
        bra     87f
84:     addq.l  #2,sp
85:     moveq   #EDRVNR,d2
        move.w  #-1,T_TRACK(a5)
86:     move.l  a4,a3
87:     clr.w   (a3)
        ext.l   d2
        move.l  d2,-(sp)
        bsr     stop
        move.l  _hz_200.w,T_USED(a5)
        clr.w   flock.w
        move.w  d3,d0
        bsr     cache_forget
        move.l  (sp)+,d0
        move.w  (sp)+,sr
        bra     91f
90:     moveq   #EBADRQ,d0
91:     movem.l (sp)+,d3-d7/a2-a6
        rts

| void Protobt(void *buffer, long serial, int kind, int executable)
| Make a boot sector: a serial number (above $FFFFFF: any), the numbers of a kind of disk
| (0 and 1 have 40 tracks, 2 and 3 have 80; 1 and 3 have two sides), and whether it is to be
| started.  Whatever is -1 stays as it is.
protobt:
        movem.l d3-d4/a2,-(sp)
        move.l  (a0)+,a2
        move.l  (a0)+,d0
        move.w  (a0)+,d3
        move.w  (a0),d4
        bpl     1f
        move.l  d0,-(sp)
        bsr     boot_sum                    | as it was
        moveq   #0,d4
        cmpi.w  #0x1234,d0
        seq     d4
        move.l  (sp)+,d0
1:      tst.l   d0
        bmi     3f
        cmpi.l  #0xFFFFFF,d0
        bls     2f
        jsr     random
2:      move.b  d0,8(a2)
        lsr.l   #8,d0
        move.b  d0,9(a2)
        lsr.w   #8,d0
        move.b  d0,10(a2)
3:      cmpi.w  #3,d3
        bhi     5f
        mulu    #19,d3
        lea     kinds(pc),a0
        adda.w  d3,a0
        lea     0x0B(a2),a1
        moveq   #19-1,d0
4:      move.b  (a0)+,(a1)+
        dbra    d0,4b
5:      bsr     boot_sum
        move.w  #0x1234,d1
        sub.w   d0,d1                       | what is missing from a sector that is started
        tst.w   d4
        bne     6f
        tst.w   d1
        bne     8f
        moveq   #1,d1
6:      add.b   d1,511(a2)
        bcc     7f
        addq.b  #1,510(a2)
7:      lsr.w   #8,d1
        add.b   d1,510(a2)
8:      movem.l (sp)+,d3-d4/a2
        rts

| The sum of the words of a sector at a2, also at an odd address.  -> d0.w     changes d1-d2/a0
boot_sum:
        move.l  a2,a0
        moveq   #0,d0
        move.w  #256-1,d2
1:      move.b  (a0)+,d1
        lsl.w   #8,d1
        move.b  (a0)+,d1
        add.w   d1,d0
        dbra    d2,1b
        rts

        | From byte 11 on: bytes in a sector, sectors in a cluster, before the FATs, FATs, names,
        | sectors, kind, in a FAT, in a track, sides, hidden; low bytes first
        .macro  DISK cluster,names,sectors,kind,fat,sides
        .byte   0,2, \cluster, 1,0, 2, \names,0, \sectors&255,\sectors>>8, \kind, \fat,0, 9,0, \sides,0, 0,0
        .endm
kinds:  DISK    1,64,360,0xFC,2,1
        DISK    2,112,720,0xFD,2,2
        DISK    2,112,720,0xF8,5,1
        DISK    2,112,1440,0xF9,5,2
        .balign 2

| int Floprate(int drive, int rate)         step rate of both drives; -1 asks
floprate:
        moveq   #0,d0
        move.w  seekrate.w,d0
        move.w  2(a0),d1
        bmi     1f
        andi.w  #3,d1
        move.w  d1,seekrate.w
1:      rts

| The BIOS calls go through the vectors, with their arguments on the stack.
| long Rwabs(int flags, void *buffer, int count, int first, int drive)
rwabs:  bsr     files_sync                  | the disk as the program should see it
        move.l  hdv_rw.w,a1
        move.w  10(a0),-(sp)                | drive and flags, for later
        move.w  (a0),-(sp)
        move.l  12(a0),-(sp)                | for sector numbers above 65534
        move.w  10(a0),-(sp)
        move.l  6(a0),-(sp)
        move.l  2(a0),-(sp)
        move.w  (a0),-(sp)
        jsr     (a1)
        lea     16(sp),sp
        btst    #0,1(sp)
        beq     1f
        move.l  d0,-(sp)
        move.w  4+2(sp),d0
        bsr     cache_forget                | the files may not be what they were
        move.l  (sp)+,d0
1:      addq.l  #4,sp
        rts
| struct bpb *Getbpb(int drive)
getbpb: move.l  hdv_bpb.w,a1
        bra     1f
| long Mediach(int drive)                   0 no, 1 perhaps, 2 yes
mediach:
        move.l  hdv_mediach.w,a1
1:      move.w  (a0),-(sp)
        jsr     (a1)
        addq.l  #2,sp
        rts

do_mediach:
        move.w  4(sp),d0
        cmpi.w  #2,d0
        bhs     hard_mediach
        bsr     disk_for
        bmi     3f
        move.w  4(sp),d0
        move.l  a5,-(sp)
        move.l  d3,-(sp)
        move.w  d0,d3
        bsr     drive_state
        moveq   #2,d0
        tst.w   T_SECTORS(a5)
        beq     2f
        moveq   #0,d0
        tst.w   T_PROTECT(a5)
        beq     2f
        move.l  _hz_200.w,d1                | nobody changes a disk in a second
        sub.l   T_USED(a5),d1
        cmpi.l  #200,d1
        blo     2f
        moveq   #1,d0
2:      move.l  (sp)+,d3
        move.l  (sp)+,a5
        rts
3:      rts

| void floppy_same(int drive)               it was looked at: no change after all
floppy_same:
        move.w  4(sp),d0
        cmpi.w  #2,d0
        bhs     1f
        mulu    #STATE,d0
        lea     state,a0
        clr.w   T_PROTECT(a0,d0.w)
1:      rts

| 4(sp) = flags, buffer, count, first, drive.  flags: 1 write, 2 even if changed
do_rw:  move.w  14(sp),d0
        cmpi.w  #2,d0
        bhs     hard_rw
        bsr     disk_for
        bmi     8f
        btst    #1,5(sp)
        bne     1f
        move.w  14(sp),-(sp)
        bsr     do_mediach
        addq.l  #2,sp
        subq.l  #2,d0
        beq     6f
1:      movem.l d2-d7/a2-a6,-(sp)
        move.w  44+14(sp),d3
        move.l  44+6(sp),a4
        moveq   #0,d5
        move.w  44+12(sp),d5
        lea     read_track(pc),a3
        btst    #0,44+5(sp)
        beq     11f
        lea     write_track(pc),a3
11:     bsr     drive_state
        move.w  T_SECTORS(a5),d2
        bne     2f
        moveq   #9,d2                       | not looked at: only for the first ones
2:      divu    d2,d5                       | sector and track, sides counted as tracks
        move.l  d5,d6
        swap    d6
        addq.w  #1,d6
        moveq   #0,d4
        cmpi.w  #1,T_SIDES(a5)
        bls     3f
        lsr.w   #1,d5
        addx.w  d4,d4
3:      ext.l   d5
        move.w  44+10(sp),d0                | left to do
        beq     5f
        move.w  d2,d7
        sub.w   d6,d7
        addq.w  #1,d7                       | as far as the end of the track
        cmp.w   d0,d7
        bls     4f
        move.w  d0,d7
4:      move.w  a4,d0
        btst    #0,d0
        bne     51f
        jsr     (a3)
        tst.l   d0
        bmi     50f
        moveq   #0,d0
        move.w  d7,d0
        moveq   #9,d1
        lsl.l   d1,d0
        adda.l  d0,a4
        bra     52f
51:     moveq   #1,d7                       | odd address: one at a time
        move.l  a4,-(sp)
        btst    #0,4+44+5(sp)
        beq     512f
        move.l  a4,a0                       | writing: there first
        move.l  _dskbufp.w,a1
        moveq   #512/4-1,d0
511:    move.b  (a0)+,(a1)+
        move.b  (a0)+,(a1)+
        move.b  (a0)+,(a1)+
        move.b  (a0)+,(a1)+
        dbra    d0,511b
512:    move.l  _dskbufp.w,a4
        jsr     (a3)
        move.l  a4,a0
        move.l  (sp)+,a4
        tst.l   d0
        bmi     50f
        btst    #0,44+5(sp)
        beq     513f
        lea     512(a4),a4
        bra     52f
513:    moveq   #512/4-1,d0
514:    move.b  (a0)+,(a4)+
        move.b  (a0)+,(a4)+
        move.b  (a0)+,(a4)+
        move.b  (a0)+,(a4)+
        dbra    d0,514b
52:     sub.w   d7,44+10(sp)
        moveq   #0,d5
        move.w  44+12(sp),d5
        add.w   d7,d5
        move.w  d5,44+12(sp)
        bsr     drive_state
        move.w  T_SECTORS(a5),d2
        bne     2b
        moveq   #9,d2
        bra     2b
5:      moveq   #0,d0
50:     movem.l (sp)+,d2-d7/a2-a6
        rts
6:      moveq   #E_CHNG,d0
8:      rts

        | Numbers in the boot sector have their low byte first.  Leaves eq if it is 0.
        .macro  LITTLE at,reg
        moveq   #0,\reg
        move.b  \at+1(a4),\reg
        lsl.w   #8,\reg
        move.b  \at(a4),\reg
        tst.w   \reg
        .endm

| Boot sector a4 -> what Getbpb says of the disk at a3.   -> eq if it makes sense
| changes d0-d2/d5-d7/a2
parse_bpb:
        move.l  a3,a2
        LITTLE  0x0B,d0                     | bytes in a sector: 512 to 16384
        move.w  d0,d1
        subq.w  #1,d1
        and.w   d0,d1
        bne     8f                          | no power of two
        cmpi.w  #512,d0
        blo     8f
        cmpi.w  #16384,d0
        bhi     8f
        move.w  d0,(a2)+
        moveq   #0,d1
        move.b  0x0D(a4),d1                 | sectors in a cluster
        beq     8f
        move.w  d1,(a2)+
        mulu    d1,d0
        move.w  d0,(a2)+
        LITTLE  0x11,d2                     | root folder
        lsl.l   #5,d2
        divu    (a3),d2
        move.w  d2,(a2)+
        LITTLE  0x16,d5                     | FAT
        beq     8f
        move.w  d5,(a2)+
        LITTLE  0x0E,d6                     | sectors before it
        bne     1f
        moveq   #1,d6
1:      moveq   #0,d7
        move.b  0x10(a4),d7                 | FATs
        cmpi.w  #1,d7
        beq     2f
        moveq   #2,d7
        add.w   d5,d6
2:      move.w  d6,(a2)+                    | where the last one is
        add.w   d5,d6
        add.w   d2,d6
        move.w  d6,(a2)+                    | first cluster
        LITTLE  0x13,d0
        bne     3f
        LITTLE  0x22,d0                     | more than 65535 sectors
        swap    d0
        move.b  0x21(a4),d0
        lsl.w   #8,d0
        move.b  0x20(a4),d0
3:      sub.l   d6,d0
        bls     8f
        divu    d1,d0
        bvs     8f
        cmpi.w  #65524,d0
        bhi     8f
        moveq   #0,d6
        cmpi.w  #1,d7
        bne     4f
        moveq   #2,d6                       | bit 1: only one FAT
4:      cmpi.w  #4085,d0
        bls     5f
        addq.w  #1,d6                       | bit 0: 16-bit entries
        mulu    (a3),d5                     | never more than the FAT has entries for
        lsr.l   #1,d5
        subq.l  #2,d5
        andi.l  #0xFFFF,d0
        cmp.l   d5,d0
        bls     5f
        move.w  d5,d0
5:      move.w  d0,(a2)+                    | clusters
        move.w  d6,(a2)
        moveq   #0,d0
        rts
8:      moveq   #1,d0
        rts

| 4(sp) = drive -> the description of its disk, or 0
do_bpb: cmpi.w  #2,4(sp)
        bhs     hard_bpb
        movem.l d2-d7/a2-a6,-(sp)
        move.w  44+4(sp),d3
        move.w  d3,d0
        bsr     disk_for
        bmi     8f
        bsr     drive_state
        clr.w   T_SECTORS(a5)
        clr.w   T_PROTECT(a5)
        move.l  _dskbufp.w,a4
        moveq   #0,d4
        moveq   #0,d5
        moveq   #1,d6
        moveq   #1,d7
        bsr     read_track
        tst.l   d0
        bmi     8f
        bsr     drive_state
        move.w  d3,d0
        mulu    #32,d0
        lea     bpbs,a3
        adda.w  d0,a3
        bsr     parse_bpb
        bne     8f
        cmpi.w  #512,(a3)
        bne     8f
        LITTLE  0x1A,d0
        beq     8f
        move.w  d0,T_SIDES(a5)
        LITTLE  0x18,d0
        beq     8f
        move.w  d0,T_SECTORS(a5)
        move.l  a3,d0
        bra     9f
8:      moveq   #0,d0
9:      movem.l (sp)+,d2-d7/a2-a6
        rts

        .lcomm  state,STATE*2
        .lcomm  last_drive,2
        .lcomm  single,2                    | there is only one: it is A and B
        .lcomm  disk_in,2                   | then: which of them is in it
        .lcomm  bpbs,64
        .lcomm  order,MOST_SECTORS          | of the sectors in a track
        .comm   disk_buffer,1024
