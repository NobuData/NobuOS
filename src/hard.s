| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - hard disks and memory cards on the ACSI port
|
| TOS loads a driver for them from the disk itself; this one is in the ROM.  Drives
| C to P are the partitions that are found at boot, from Atari's own tables (GEM and
| BGM, also inside XGM) and from those of a PC (FAT16, also in extended partitions).
|
| Commands are those of SCSI, sent byte by byte; the device answers each one with
| the interrupt line it shares with the floppy controller.  Data goes by DMA.

        .include "src/hw.inc"
        .text
        .globl  hard_init,hard_rw,hard_bpb,hard_mediach,hard_transfer,dmaread,dmawrite

        .equ    DATA,       0xFFFF8604
        .equ    DMA_MODE,   0xFFFF8606
        .equ    DMA_HIGH,   0xFFFF8609
        .equ    DMA_MID,    0xFFFF860B
        .equ    DMA_LOW,    0xFFFF860D
        .equ    M_WRITE,    0x100

        .equ    EDRVNR,     -2
        .equ    EBADRQ,     -5
        .equ    ESECNF,     -8
        .equ    EWRITF,     -10
        .equ    EREADF,     -11
        .equ    EWRPRO,     -13
        .equ    E_CHNG,     -14
        .equ    EUNDEV,     -15

        | A partition
        .equ    U_START,    0               | first sector on the device
        .equ    U_SECTORS,  4               | of 512 bytes
        .equ    U_ID,       8               | number of the device
        .equ    U_SCALE,    10              | sectors of 512 bytes in one of its own; 0 = not
                                            |   known yet
        .equ    U_SIZE,     12
        .equ    MOST,       14              | drives C to P
        .equ    AT_ONCE,    128             | sectors in one command

| void hard_init(void)                      find the devices and their partitions
hard_init:
        movem.l d2-d7/a2-a6,-(sp)
        clr.w   count
        clr.b   gone
        moveq   #0,d3                       | d3 = device
1:      bsr     awake
        bne     2f
        bsr     partitions
2:      addq.w  #1,d3
        cmpi.w  #8,d3
        bne     1b
        move.w  count,d0
        beq     4f
        move.l  _drvbits.w,d1
        moveq   #2,d2
3:      bset    d2,d1
        addq.w  #1,d2
        subq.w  #1,d0
        bne     3b
        move.l  d1,_drvbits.w
4:      movem.l (sp)+,d2-d7/a2-a6
        rts

| Is device d3 there, and ready?  One that is still starting gets ten seconds.
| -> eq if so                               changes d0-d2/d4/a0-a2
awake:  move.l  _hz_200.w,-(sp)
1:      lea     ready(pc),a2
        moveq   #6,d2
        lea     sense,a0
        moveq   #1,d1
        moveq   #0,d4
        bsr     command
        tst.w   d0
        beq     3f
        bmi     3f                          | nobody there
        bsr     why
        cmpi.w  #6,d0                       | "I was switched on": fine, ask again
        beq     2f
        cmpi.w  #2,d0
        bne     3f
2:      move.l  _hz_200.w,d0
        sub.l   (sp),d0
        cmpi.l  #2000,d0
        blo     1b
        moveq   #-1,d0
3:      addq.l  #4,sp
        tst.w   d0
        rts
ready:  .byte   0,0,0,0,0,0
asking: .byte   3,0,0,0,16,0

| ------------------------------------------------------------- partitions ---

        | Little-endian longword \at bytes from a3 -> \reg
        .macro  LITTLE_LONG at,reg
        move.b  \at+3(a3),\reg
        lsl.w   #8,\reg
        move.b  \at+2(a3),\reg
        swap    \reg
        move.b  \at+1(a3),\reg
        lsl.w   #8,\reg
        move.b  \at(a3),\reg
        .endm

| Add the partitions of device d3.          changes d0-d2/d4-d7/a0-a6
| d5 = where the table at hand is, d6 = where the chain of extended ones began
partitions:
        moveq   #0,d5
        moveq   #0,d6
        move.w  #32,left                    | tables, in case a chain bites its tail
1:      subq.w  #1,left
        beq     9f
        lea     disk_buffer,a4
        moveq   #1,d0
        move.l  d5,d1
        moveq   #0,d4
        bsr     sectors
        bne     9f
        moveq   #0,d7                       | d7 = the next table
        lea     disk_buffer+0x1C6,a3
        bsr     atari_table
        beq     5f
        lea     disk_buffer+0x1BE,a3
        cmpi.w  #0x55AA,disk_buffer+0x1FE
        bne     9f

        | A PC's: type at 4, start at 8, sectors at 12, low byte first
        moveq   #4-1,d2
2:      LITTLE_LONG 8,d0
        LITTLE_LONG 12,d1
        move.b  4(a3),d4
        cmpi.b  #0x05,d4
        beq     3f
        cmpi.b  #0x0F,d4
        beq     3f
        cmpi.b  #0x04,d4
        beq     21f
        cmpi.b  #0x06,d4
        beq     21f
        cmpi.b  #0x0E,d4
        bne     4f
21:     add.l   d5,d0
        bsr     add
        bra     4f
3:      add.l   d6,d0
        move.l  d0,d7
4:      lea     16(a3),a3
        dbra    d2,2b
        bra     8f

        | Atari's: flag, three letters, start, sectors
5:      moveq   #4-1,d2
6:      move.l  (a3),d4
        btst    #24,d4                      | is there one?
        beq     7f
        andi.l  #0xFFFFFF,d4
        movem.l 4(a3),d0-d1
        cmpi.l  #0x47454D,d4                | GEM
        beq     61f
        cmpi.l  #0x42474D,d4                | BGM
        beq     61f
        cmpi.l  #0x58474D,d4                | XGM
        bne     7f
        add.l   d6,d0
        move.l  d0,d7
        bra     7f
61:     add.l   d5,d0
        bsr     add
7:      lea     12(a3),a3
        dbra    d2,6b

8:      move.l  d7,d5
        beq     9f
        tst.l   d6
        bne     1b
        move.l  d7,d6
        bra     1b
9:      rts

| Does a3 point to four entries of an Atari table?   -> eq if so    changes d0-d1/a0
atari_table:
        move.l  a3,a0
        moveq   #4-1,d1
1:      move.l  (a0),d0
        btst    #24,d0
        beq     2f
        andi.l  #0xFFFFFF,d0
        cmpi.l  #0x47454D,d0
        beq     3f
        cmpi.l  #0x42474D,d0
        beq     3f
        cmpi.l  #0x58474D,d0
        beq     3f
2:      lea     12(a0),a0
        dbra    d1,1b
        moveq   #1,d0
3:      rts

| One more drive: from sector d0 on, d1 sectors.   changes d0/d4/a0
add:    move.w  count,-(sp)
        cmpi.w  #MOST,(sp)
        bhs     1f
        tst.l   d1
        beq     1f
        lea     units,a0
        addq.w  #1,count
        move.w  (sp),d4
        mulu    #U_SIZE,d4
        adda.w  d4,a0
        move.l  d0,(a0)+
        move.l  d1,(a0)+
        move.w  d3,(a0)+
        clr.w   (a0)
1:      addq.l  #2,sp
        rts

| ---------------------------------------------------------------- commands ---

| Wait until the device pulls the interrupt line, d0.l ticks of 5 ms at most.
| -> eq if it did                           changes d0
answer: add.l   _hz_200.w,d0
1:      btst    #5,MFP_GPIP.w
        beq     2f
        cmp.l   _hz_200.w,d0
        bhi     1b
        btst    #5,MFP_GPIP.w
2:      rts

| Send command a2 of d2.w bytes to device d3.  Data: d1.w sectors at even address a0,
| to the device if d4 = M_WRITE, from it if d4 = 0.
| -> d0.w = its status, 0 if all is well; or -1 if there is no answer
| changes d1-d2/a0-a2
command:
        move.w  sr,-(sp)
        move.w  #0x2300,sr                  | the timeouts need the clock
        st      flock.w
        move.l  a0,d0
        move.b  d0,DMA_LOW.w
        lsr.l   #8,d0
        move.b  d0,DMA_MID.w
        lsr.l   #8,d0
        move.b  d0,DMA_HIGH.w
        move.w  #0x98,d0                    | changing the direction clears the DMA chip
        or.w    d4,d0
        eori.w  #M_WRITE,d0
        move.w  d0,DMA_MODE.w
        eori.w  #M_WRITE,d0
        move.w  d0,DMA_MODE.w
        move.w  d1,DATA.w

        move.w  #0x88,d0                    | the first byte is marked as such
        or.w    d4,d0
        move.w  d0,DMA_MODE.w
        move.w  d3,d1
        lsl.w   #5,d1
        or.b    (a2)+,d1
        bra     2f
1:      moveq   #0,d1
        move.b  (a2)+,d1
2:      swap    d1
        move.w  #0x8A,d1
        subq.w  #1,d2
        bne     3f
        moveq   #0,d0                       | with the last one, the data may come
        move.w  d0,d1
3:      or.w    d4,d1
        move.l  d1,DATA.w                   | the byte, and then the next mode
        tst.w   d2
        beq     4f
        moveq   #20,d0
        bsr     answer
        beq     1b
        bra     8f
4:      move.l  #2000,d0
        bsr     answer
        bne     8f
        move.w  #0x8A,DMA_MODE.w
        move.w  DATA.w,d0
        andi.w  #0xFF,d0
        bra     9f
8:      moveq   #-1,d0
9:      move.w  #0x80,DMA_MODE.w            | back to the floppy controller
        clr.w   flock.w
        move.w  (sp)+,sr
        rts

| Ask device d3 what was wrong.  -> d0 = 2 not ready, 6 changed, 7 protected, ...
| changes d1-d2/a0-a2
why:    move.w  d4,-(sp)
        clr.b   sense+2
        lea     asking(pc),a2
        moveq   #6,d2
        lea     sense,a0
        moveq   #1,d1
        moveq   #0,d4
        bsr     command
        moveq   #15,d0
        and.b   sense+2,d0
        move.w  (sp)+,d4
        rts

| Move d0.l sectors between a4 and sector d1.l on of device d3; d4 = M_WRITE or 0.
| -> d0 = 0 or an error (flags set)         changes d1-d2/a0-a2/a4
sectors:
        movem.l d5-d7,-(sp)
        move.l  d0,d6                       | d6 = left to do
        move.l  d1,d5                       | d5 = where
1:      tst.l   d6
        beq     7f
        btst    d3,gone
        bne     6f
        moveq   #0,d7                       | d7 = now
        move.w  #AT_ONCE,d7
        move.w  a4,d0
        btst    #0,d0
        beq     2f
        moveq   #2,d7                       | odd address: through the buffer
2:      cmp.l   d6,d7
        bls     3f
        move.l  d6,d7
3:      move.w  a4,d0
        btst    #0,d0
        beq     4f
        tst.w   d4
        beq     4f
        move.l  a4,a0
        move.l  _dskbufp.w,a1
        bsr     by_bytes
4:      move.w  #3,tries

        | The short form of the command reaches 1 GB.  The long one is wrapped in
        | the way of the ICD host adapter, which all newer devices know.
5:      lea     block,a2
        move.l  d5,d0
        add.l   d7,d0
        cmpi.l  #0x200000,d0
        bhi     51f
        move.l  d5,(a2)
        move.b  #0x08,(a2)
        move.b  d7,4(a2)
        clr.b   5(a2)
        moveq   #6,d2
        moveq   #0,d1
        bra     52f
51:     move.b  #0x1F,(a2)
        move.b  #0x28,1(a2)
        clr.b   2(a2)
        move.b  d5,6(a2)
        move.l  d5,d0
        lsr.l   #8,d0
        move.b  d0,5(a2)
        lsr.l   #8,d0
        move.b  d0,4(a2)
        lsr.l   #8,d0
        move.b  d0,3(a2)
        clr.b   7(a2)
        clr.b   8(a2)
        move.b  d7,9(a2)
        clr.b   10(a2)
        moveq   #11,d2
        moveq   #1,d1
52:     tst.w   d4
        beq     53f
        addq.b  #2,(a2,d1.w)                | the same for writing
53:     move.l  a4,a0
        move.w  a4,d0
        btst    #0,d0
        beq     54f
        move.l  _dskbufp.w,a0
54:     move.w  d7,d1
        bsr     command
        tst.w   d0
        beq     56f
        bmi     55f
        bsr     why
        moveq   #EWRPRO,d1
        cmpi.w  #7,d0
        beq     8f
        cmpi.w  #6,d0                       | another card, or a device that was off:
        bne     55f                         |   its drives are not what they were
        bset    d3,gone
        bra     6f
55:     moveq   #EREADF,d1
        tst.w   d4
        beq     551f
        moveq   #EWRITF,d1
551:    subq.w  #1,tries
        bne     5b
        bra     8f

56:     move.w  a4,d0
        btst    #0,d0
        beq     57f
        tst.w   d4
        bne     57f
        move.l  _dskbufp.w,a0
        move.l  a4,a1
        bsr     by_bytes
57:     add.l   d7,d5
        sub.l   d7,d6
        moveq   #9,d0
        lsl.l   d0,d7
        adda.l  d7,a4
        bra     1b
6:      moveq   #E_CHNG,d1
        bra     8f
7:      moveq   #0,d1
8:      move.l  d1,d0
        movem.l (sp)+,d5-d7
        tst.l   d0
        rts
| d7 sectors from a0 to a1                  changes d0/a0-a1
by_bytes:
        move.w  d7,d0
        lsl.w   #7,d0                       | four bytes a round
        subq.w  #1,d0
1:      move.b  (a0)+,(a1)+
        move.b  (a0)+,(a1)+
        move.b  (a0)+,(a1)+
        move.b  (a0)+,(a1)+
        dbra    d0,1b
        rts

| ------------------------------------------------------------------ drives ---

| d0.w = drive -> a5 = its partition, d3 = its device; eq if there is one
unit:   subq.w  #2,d0
        cmp.w   count,d0
        bhs     1f
        mulu    #U_SIZE,d0
        lea     units,a5
        adda.w  d0,a5
        move.w  U_ID(a5),d3
        moveq   #0,d0
        rts
1:      moveq   #EUNDEV,d0
        rts

| Sectors of 512 bytes, as the cache asks for them: d0 = how many, and 1 in the high
| word to write; d1.l = first one, d2.w = drive, a0 = memory.
| -> d0 = 0 or an error (flags set)         changes d1-d2/a0-a1
hard_transfer:
        movem.l d3-d5/a2/a4-a5,-(sp)
        move.l  a0,a4
        move.l  d0,d5
        move.w  d2,d0
        bsr     unit
        bne     9f
        moveq   #0,d4
        btst    #16,d5
        beq     1f
        move.w  #M_WRITE,d4
1:      moveq   #0,d0
        move.w  d5,d0
        bsr     inside
9:      movem.l (sp)+,d3-d5/a2/a4-a5
        tst.l   d0
        rts

| As `sectors`, with d1.l counted from the start of partition a5, and not past its end
inside: move.l  d1,d2
        add.l   d0,d2
        bcs     8f
        cmp.l   U_SECTORS(a5),d2
        bhi     8f
        add.l   U_START(a5),d1
        bra     sectors
8:      moveq   #ESECNF,d0
        rts

| For Rwabs, with its arguments at 4(sp) and a number above 65534 behind them.  They
| count the partition's own sectors, which may be larger.
hard_rw:
        movem.l d2-d5/a2/a4-a5,-(sp)
        move.w  28+14(sp),d0
        bsr     unit
        bne     9f
        move.l  28+6(sp),a4
        moveq   #0,d1
        move.w  28+12(sp),d1
        cmpi.w  #-1,d1
        bne     1f
        move.l  28+16(sp),d1
1:      move.w  U_SCALE(a5),d2
        bne     11f
        move.l  d1,d5
        move.w  28+14(sp),-(sp)
        bsr     hard_bpb
        addq.l  #2,sp
        move.l  d5,d1
        moveq   #1,d2                       | no file system: 512
        tst.l   d0
        beq     11f
        move.w  U_SCALE(a5),d2
11:     moveq   #0,d0
        move.w  28+10(sp),d0
2:      lsr.w   #1,d2                       | a power of two
        beq     3f
        lsl.l   #1,d0
        lsl.l   #1,d1
        bra     2b
3:      moveq   #0,d4
        btst    #0,28+5(sp)
        beq     4f
        move.w  #M_WRITE,d4
4:      bsr     inside
9:      movem.l (sp)+,d2-d5/a2/a4-a5
        rts

| 4(sp) = drive -> the description of its partition, or 0
hard_bpb:
        movem.l d2-d7/a2-a6,-(sp)
        move.w  44+4(sp),d0
        bsr     unit
        bne     8f
        move.l  _dskbufp.w,a4
        moveq   #1,d0
        moveq   #0,d1
        moveq   #0,d4
        bsr     inside
        bne     8f
        move.w  44+4(sp),d0
        subq.w  #2,d0
        mulu    #32,d0
        lea     hard_bpbs,a3
        adda.w  d0,a3
        move.l  _dskbufp.w,a4
        bsr     parse_bpb
        bne     8f
        ori.w   #1,16(a3)                   | always 16 bits, however small
        move.w  (a3),d0
        moveq   #9,d1
        lsr.w   d1,d0
        move.w  d0,U_SCALE(a5)
        move.l  a3,d0
        bra     9f
8:      moveq   #0,d0
9:      movem.l (sp)+,d2-d7/a2-a6
        rts

| 4(sp) = drive -> 0 the same as before, 2 its card was changed
hard_mediach:
        movem.l d3/a5,-(sp)
        move.w  8+4(sp),d0
        bsr     unit
        bne     9f
        btst    d3,gone
        beq     9f
        moveq   #2,d0
9:      movem.l (sp)+,d3/a5
        rts

| long Dmaread(long sector, int count, void *buffer, int device)    0 to 7: ACSI
dmaread:
        moveq   #0,d1
        bra     1f
| long Dmawrite(long sector, int count, const void *buffer, int device)
dmawrite:
        move.w  #M_WRITE,d1
1:      bsr     files_sync
        movem.l d3-d4/a2/a4,-(sp)
        move.w  d1,d4
        move.w  10(a0),d3
        cmpi.w  #8,d3
        bhs     8f
        move.l  6(a0),a4
        move.l  (a0),d1
        moveq   #0,d0
        move.w  4(a0),d0
        bsr     sectors
        tst.w   d4
        beq     9f
        move.l  d0,-(sp)
        moveq   #2,d0                       | any drive may have been written to
2:      bsr     cache_forget
        addq.w  #1,d0
        cmpi.w  #16,d0
        bne     2b
        move.l  (sp)+,d0
        bra     9f
8:      moveq   #EUNDEV,d0
9:      movem.l (sp)+,d3-d4/a2/a4
        rts

        .lcomm  units,MOST*U_SIZE
        .lcomm  hard_bpbs,MOST*32
        .lcomm  count,2
        .lcomm  left,2
        .lcomm  tries,2
        .lcomm  gone,2                      | a bit for each device whose card was changed
        .lcomm  block,12
        .lcomm  sense,16
