| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - disk cache
|
| Pieces of nine sectors, a whole track on an ordinary floppy, so that reading one
| sector brings in its neighbours for the same turn of the disk.  The piece that
| was not used for the longest time makes room.  The size depends on the RAM and
| is settled at boot.  Only for reading: writes go straight to the disk.

        .include "src/hw.inc"
        .text
        .globl  cache_init,cache_get,cache_has,cache_forget,cache_bytes,disk_read,disk_read_quietly

        .equ    PIECE,      9               | sectors
        .equ    C_KEY,      0               | drive * 65536 + piece; -1 = empty
        .equ    C_USED,     4               | when, in uses of the cache
        .equ    C_VALID,    8               | a bit for each sector
        .equ    C_DATA,     10
        .equ    C_SIZE,     14
        .equ    MOST,       56              | pieces

| void cache_init(void)                     takes its memory from the top
| 16 KB below 1 MB, then a sixteenth of the RAM: 256 KB of 4 MB, less a little
| because pieces are 4.5 KB.
cache_init:
        movem.l d2-d3,-(sp)
        moveq   #4,d0
        move.l  phystop.w,d1
        cmpi.l  #0x100000,d1
        blo     1f
        lsr.l   #4,d1
        divu    #PIECE*512,d1
        moveq   #0,d0
        move.w  d1,d0
        cmpi.w  #MOST,d0
        bls     1f
        moveq   #MOST,d0
1:      move.w  d0,pieces
        mulu    #PIECE*512,d0
        move.l  d0,cache_bytes
        move.l  _memtop.w,d1
        sub.l   d0,d1
        clr.b   d1                          | on a round address
        move.l  d1,_memtop.w
        lea     table,a0
        move.w  pieces,d2
        subq.w  #1,d2
2:      moveq   #-1,d3
        move.l  d3,(a0)
        clr.l   C_USED(a0)
        move.l  d1,C_DATA(a0)
        addi.l  #PIECE*512,d1
        lea     C_SIZE(a0),a0
        dbra    d2,2b
        clr.l   uses
        move.l  #table,recent
        movem.l (sp)+,d2-d3
        rts

| d0.w = drive: nothing kept of it is right any more.   changes d1/a0
cache_forget:
        lea     table,a0
        move.w  pieces,d1
        subq.w  #1,d1
1:      cmp.w   (a0),d0
        bne     2f
        move.l  #-1,(a0)
2:      lea     C_SIZE(a0),a0
        dbra    d1,1b
        rts

| Find sector d1.w of drive d0.w.
| -> ne: a0 = piece, d2 = sector in it, d1 = its valid sectors    eq: not there
| keeps d0; changes d1-d2/a0-a1
find:   move.l  d3,-(sp)
        moveq   #0,d2
        move.w  d1,d2
        divu    #PIECE,d2
        move.w  d0,d3
        swap    d3
        move.w  d2,d3                       | d3 = key
        swap    d2
        move.l  recent,a0                   | mostly the same one again
        cmp.l   (a0),d3
        beq     2f
        lea     table,a0
        move.w  pieces,d1
        subq.w  #1,d1
1:      cmp.l   (a0),d3
        beq     2f
        lea     C_SIZE(a0),a0
        dbra    d1,1b
        move.l  (sp)+,d3
        moveq   #0,d1
        rts
2:      move.w  C_VALID(a0),d1
        move.l  (sp)+,d3
        btst    d2,d1
        rts

| Is sector d1.w of drive d0.w in the cache?     -> ne if so
| changes d1-d2/a0-a1
cache_has:
        bra     find

| Sector d1.w of drive d0.w, read if need be; d2.w = sectors on the disk.
| -> a0 = data, d2 = sectors there in a row, d0 = 0   or d0 = error (flags set)
| changes d1/a1
cache_get:
        movem.l d3-d6/a2-a3,-(sp)
        move.w  d0,d3
        move.w  d1,d4
        move.w  d2,d6
        bsr     find
        bne     5f
        move.w  d2,d5                       | d5 = sector in the piece

        | A piece may be there without this sector, after an error; else take
        | the one that was used longest ago.
        moveq   #0,d1
        move.w  d4,d1
        divu    #PIECE,d1
        move.w  d3,d0
        swap    d0
        move.w  d1,d0                       | d0 = key
        lea     table,a0
        move.l  a0,a2
        move.w  pieces,d1
        subq.w  #1,d1
1:      cmp.l   (a0),d0
        beq     2f
        move.l  C_USED(a0),d2
        cmp.l   C_USED(a2),d2
        bhs     11f
        move.l  a0,a2
11:     lea     C_SIZE(a0),a0
        dbra    d1,1b
        move.l  d0,(a2)
        clr.w   C_VALID(a2)
        | All of it, unless the disk ends before
        sub.w   d5,d4
        moveq   #PIECE,d0
        move.w  d6,d1
        sub.w   d4,d1
        cmp.w   d0,d1
        bhs     12f
        move.w  d1,d0
12:     move.w  d0,d6
        move.l  C_DATA(a2),a0
        move.w  d4,d1
        move.w  d3,d2
        bsr     disk_read_quietly
        bne     13f
        moveq   #1,d0
        lsl.w   d6,d0
        subq.w  #1,d0
        move.w  d0,C_VALID(a2)
        move.l  a2,a0
        bra     4f
13:     add.w   d5,d4                       | something in it is bad: this one alone
        move.l  a2,a0
2:      move.l  a0,a2
        move.w  d5,d0
        mulu    #512,d0
        move.l  C_DATA(a2),a0
        adda.l  d0,a0
        moveq   #1,d0
        move.w  d4,d1
        move.w  d3,d2
        bsr     disk_read
        bne     9f
        move.w  C_VALID(a2),d0
        bset    d5,d0
        move.w  d0,C_VALID(a2)
        move.l  a2,a0
4:      move.w  d5,d2

        | a0 = piece, d2 = sector in it
5:      move.l  a0,recent
        addq.l  #1,uses
        move.l  uses,C_USED(a0)
        move.w  C_VALID(a0),d1
        lsr.w   d2,d1
        moveq   #0,d0
51:     addq.w  #1,d0                       | valid ones from here on
        lsr.w   #1,d1
        btst    #0,d1
        bne     51b
        mulu    #512,d2
        move.l  C_DATA(a0),a0
        adda.l  d2,a0
        move.w  d0,d2
        moveq   #0,d0
9:      movem.l (sp)+,d3-d6/a2-a3
        rts

| d0.w sectors from d1.w of drive d2.w to a0.  -> d0 = 0 or an error, flags set
| Reports an error to the program's critical error handler, which may say "again".
| changes d1-d2/a0-a1
disk_read:
        movem.l d0-d2/a0,-(sp)
        bsr     disk_read_quietly
        beq     1f
        move.l  a2,-(sp)
        move.w  4+10(sp),-(sp)
        move.w  d0,-(sp)
        move.l  etv_critic.w,a0
        jsr     (a0)
        addq.l  #4,sp
        move.l  (sp)+,a2
        cmpi.l  #0x10000,d0
        bne     1f
        movem.l (sp)+,d0-d2/a0
        bra     disk_read
1:      lea     16(sp),sp
        tst.l   d0
        rts
| The same without asking the handler.
disk_read_quietly:
        move.l  a2,-(sp)                    | drivers may use it
        move.w  d2,-(sp)
        move.w  d1,-(sp)
        move.w  d0,-(sp)
        move.l  a0,-(sp)
        move.w  #2,-(sp)                    | changes are looked for elsewhere
        move.l  hdv_rw.w,a0
        jsr     (a0)
        lea     12(sp),sp
        move.l  (sp)+,a2
        tst.l   d0
        rts

        .lcomm  pieces,2
        .comm   cache_bytes,4
        .lcomm  uses,4
        .lcomm  recent,4
        .lcomm  table,MOST*C_SIZE
