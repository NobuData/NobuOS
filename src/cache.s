| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - disk cache
|
| Pieces of nine sectors, a whole track on an ordinary floppy, so that reading one
| sector brings in its neighbours for the same turn of the disk.  The piece that
| was not used for the longest time makes room.  The size depends on the RAM and
| is settled at boot.
|
| Changed sectors wait here until their piece is complete, is needed for something
| else, or the call that changed them ends; files.s says when (see `flush` there).

        .include "src/hw.inc"
        .text
        .globl  cache_init,cache_get,cache_new,cache_has,cache_changed,cache_push,cache_flush
        .globl  cache_drop,cache_forget,cache_bytes,disk_read,disk_read_quietly,disk_write

        .equ    PIECE,      9               | sectors
        .equ    C_KEY,      0               | drive in the first byte, piece; -1 = empty
        .equ    C_USED,     4               | when, in uses of the cache
        .equ    C_VALID,    8               | a bit for each sector
        .equ    C_CHANGED,  10              | the same, for those the disk does not have
        .equ    C_DATA,     12
        .equ    C_FIRST,    16              | its first sector on the disk
        .equ    C_SIZE,     20
        .equ    MOST,       56              | pieces

| void cache_init(void)                     takes its memory from the top
| 18 KB below 1 MB, then a sixteenth of the RAM: 256 KB of 4 MB, less a little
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
        clr.l   C_VALID(a0)                 | and C_CHANGED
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
1:      cmp.b   (a0),d0
        bne     2f
        move.l  #-1,(a0)
        clr.l   C_USED(a0)                  | the first to be taken again
        clr.l   C_VALID(a0)                 | and C_CHANGED
2:      lea     C_SIZE(a0),a0
        dbra    d1,1b
        rts

| Sector d1.l -> d1.l = its piece, d2.l = its place in it
split:  cmpi.l  #PIECE*65536,d1
        bhs     1f
        divu    #PIECE,d1
        moveq   #0,d2
        swap    d1
        move.w  d1,d2
        clr.w   d1
        swap    d1
        rts
1:      move.l  d1,d2                       | too large for one division
        clr.w   d2
        swap    d2
        divu    #PIECE,d2
        move.w  d2,-(sp)
        move.w  d1,d2                       | (behind the remainder)
        divu    #PIECE,d2
        move.w  (sp)+,d1
        swap    d1
        move.w  d2,d1
        clr.w   d2
        swap    d2
        rts

| Find sector d1.l of drive d0.w.
| -> ne: a0 = piece, d2 = sector in it, d1 = its valid sectors    eq: not there
| keeps d0; changes d1-d2/a0-a1
find:   move.l  recent,a0                   | mostly the same one again
        cmp.b   (a0),d0
        bne     3f
        move.l  d1,d2
        sub.l   C_FIRST(a0),d2
        cmpi.l  #PIECE,d2
        bhs     3f
        move.w  C_VALID(a0),d1
        btst    d2,d1
        rts
3:      move.l  d3,-(sp)
        bsr     split
        move.w  d0,d3
        ror.l   #8,d3
        andi.l  #0xFF000000,d3
        or.l    d1,d3                       | d3 = key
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

| Is sector d1.l of drive d0.w in the cache?     -> ne if so
| changes d1-d2/a0-a1
cache_has:
        bra     find

| Sector d1.l of drive d0.w, read if need be; d2.l = sectors on the disk.
| -> a0 = data, d2 = sectors there in a row, d0 = 0   or d0 = error (flags set)
| changes d1/a1
cache_get:
        movem.l d3-d7/a2-a3,-(sp)
        move.w  d0,d3
        move.l  d1,d4
        move.l  d2,d6
        bsr     find
        bne     got
        bsr     claim
        bne     9f

        | All of a new piece, or the row of missing sectors that begins here
        move.w  C_VALID(a2),d1
        moveq   #0,d0                       | d0 = first one to read
        moveq   #PIECE,d7                   | d7 = how many
        tst.w   d1
        beq     2f
        move.w  d5,d0
        moveq   #0,d7
1:      addq.w  #1,d7
        move.w  d5,d2
        add.w   d7,d2
        cmpi.w  #PIECE,d2
        beq     2f
        btst    d2,d1
        beq     1b
2:      ext.l   d0                          | but no further than the disk goes
        move.l  C_FIRST(a2),d1
        add.l   d0,d1                       | d1 = its number on the disk
        sub.l   d1,d6
        cmp.l   d7,d6
        bhs     3f
        move.w  d6,d7
3:      move.w  d0,d6
        moveq   #9,d2
        ext.l   d0
        lsl.l   d2,d0
        move.l  C_DATA(a2),a0
        adda.l  d0,a0
        move.w  d7,d0
        move.w  d3,d2
        bsr     disk_read_quietly
        bne     4f
        moveq   #1,d0
        lsl.w   d7,d0
        subq.w  #1,d0
        lsl.w   d6,d0
        or.w    d0,C_VALID(a2)
        bra     5f

4:      move.w  d5,d0                       | something there is bad: this one alone
        mulu    #512,d0
        move.l  C_DATA(a2),a0
        adda.l  d0,a0
        moveq   #1,d0
        move.l  d4,d1
        move.w  d3,d2
        bsr     disk_read
        bne     9f
        move.w  C_VALID(a2),d0
        bset    d5,d0
        move.w  d0,C_VALID(a2)
5:      move.l  a2,a0
        move.w  d5,d2

        | a0 = piece, d2 = sector in it
got:    move.l  a0,recent
        move.w  d2,recent_sector
        addq.l  #1,uses
        move.l  uses,C_USED(a0)
        move.w  C_VALID(a0),d1
        lsr.w   d2,d1
        moveq   #0,d0
1:      addq.w  #1,d0                       | valid ones from here on
        lsr.w   #1,d1
        btst    #0,d1
        bne     1b
        mulu    #512,d2
        move.l  C_DATA(a0),a0
        adda.l  d2,a0
        move.w  d0,d2
        moveq   #0,d0
9:      movem.l (sp)+,d3-d7/a2-a3
        rts

| The same for a sector that will be overwritten as a whole: nothing is read, and
| what a0 points to is garbage.
cache_new:
        movem.l d3-d7/a2-a3,-(sp)
        move.w  d0,d3
        move.l  d1,d4
        bsr     find
        bne     got
        bsr     claim
        bne     9b
        move.w  C_VALID(a2),d0
        bset    d5,d0
        move.w  d0,C_VALID(a2)
        bra     5b

| The piece for sector d4.l of drive d3.w: the one it is in already, or the one that
| was used longest ago, emptied.
| -> a2 = piece, d5 = the sector's place in it, d0 = 0 or an error (flags set)
| changes d1-d2/a0-a1
claim:  move.l  d4,d1
        bsr     split
        move.w  d2,d5
        move.w  d3,d0
        ror.l   #8,d0
        andi.l  #0xFF000000,d0
        or.l    d1,d0                       | d0 = key
        lea     table,a0
        move.l  a0,a2
        move.w  pieces,d1
        subq.w  #1,d1
1:      cmp.l   (a0),d0
        beq     3f
        move.l  C_USED(a0),d2
        cmp.l   C_USED(a2),d2
        bhs     2f
        move.l  a0,a2
2:      lea     C_SIZE(a0),a0
        dbra    d1,1b
        move.l  d0,-(sp)
        bsr     write_piece
        movem.l (sp)+,d1                    | (keeps the flags)
        bne     9f
        move.l  d1,(a2)
        moveq   #0,d0
        move.w  d5,d0
        move.l  d4,C_FIRST(a2)
        sub.l   d0,C_FIRST(a2)
        clr.l   C_VALID(a2)                 | and C_CHANGED
        moveq   #0,d0
        rts
3:      move.l  a0,a2
        moveq   #0,d0
9:      rts

| -------------------------------------------------------------- changing ---

| The sector that cache_get or cache_new gave last was changed.  Keeps a0.
| changes d0-d1/a1
cache_changed:
        move.l  recent,a1
        move.w  recent_sector,d1
        move.w  C_CHANGED(a1),d0
        bset    d1,d0
        move.w  d0,C_CHANGED(a1)
        rts

| That sector is finished.  If it is the last of its piece, the piece goes to the
| disk, so that a long file is written track by track.
| -> d0 = 0 or an error (flags set)         changes d1-d2/a0-a1
cache_push:
        moveq   #0,d0
        cmpi.w  #PIECE-1,recent_sector
        bne     9f
        move.l  a2,-(sp)
        move.l  recent,a2
        bsr     write_piece
        move.l  (sp)+,a2
9:      tst.l   d0
        rts

| Write everything of drive d0.w that was changed: files first, and the start of the
| disk with the FAT and the root folder last.
| -> d0 = 0 or an error (flags set)         changes d1-d2/a0-a1
cache_flush:
        movem.l d3-d5/a2,-(sp)
        move.w  d0,d3
        moveq   #2*PIECE,d4                 | from this sector on
1:      lea     table,a2
        move.w  pieces,d5
        subq.w  #1,d5
2:      cmp.b   (a2),d3
        bne     3f
        cmp.l   C_FIRST(a2),d4
        bhi     3f
        bsr     write_piece
        bne     9f
3:      lea     C_SIZE(a2),a2
        dbra    d5,2b
        subi.l  #2*PIECE,d4                 | then the rest
        beq     1b
        moveq   #0,d0
9:      movem.l (sp)+,d3-d5/a2
        rts

| Write the changed sectors of piece a2.  If that fails, the piece is forgotten: it
| would only stand in the way.
| -> d0 = 0 or an error (flags set)         changes d1-d2/a0-a1
write_piece:
        tst.w   C_CHANGED(a2)
        bne     1f
        moveq   #0,d0
        rts
1:      movem.l d3-d5,-(sp)
        move.w  C_CHANGED(a2),d3

        | What lies between changed sectors goes with them if it is here: one turn of
        | the disk instead of several.  The two FATs of a floppy are such a case.
        move.w  d3,d0                       | d0 = all bits up to the highest one
        moveq   #PIECE-1,d1
11:     lsr.w   #1,d0
        or.w    d0,d3
        dbra    d1,11b
        move.w  C_CHANGED(a2),d0            | without those below the lowest one
        neg.w   d0
        and.w   C_CHANGED(a2),d0
        neg.w   d0
        and.w   d0,d3
        move.w  C_VALID(a2),d0
        not.w   d0
        and.w   d3,d0
        beq     12f
        move.w  C_CHANGED(a2),d3
12:     moveq   #-1,d4
2:      addq.w  #1,d4                       | d4 = first of a row
        lsr.w   #1,d3
        bcc     2b
        moveq   #0,d5
3:      addq.w  #1,d5                       | d5 = its length
        lsr.w   #1,d3
        bcs     3b
        move.w  d4,d0
        mulu    #512,d0
        move.l  C_DATA(a2),a0
        adda.l  d0,a0
        moveq   #0,d1
        move.w  d4,d1
        add.l   C_FIRST(a2),d1
        moveq   #0,d2
        move.b  (a2),d2
        move.w  d5,d0
        bsr     disk_write
        bne     8f
        add.w   d5,d4                       | (and the one that ended the row)
        tst.w   d3
        bne     2b
        clr.w   C_CHANGED(a2)
        moveq   #0,d0
        tst.l   C_FIRST(a2)
        bne     9f
        bsr     start_written               | the disk is known by what is there
        moveq   #0,d0
        bra     9f
8:      move.l  #-1,(a2)
        clr.l   C_USED(a2)
        clr.l   C_VALID(a2)
9:      movem.l (sp)+,d3-d5
        tst.l   d0
        rts

| d2.w sectors from d1.l of drive d0.w are written around the cache: what it has of
| them is out of date.                      changes d1-d2/a0-a1
cache_drop:
        movem.l d3-d7,-(sp)
        move.l  d1,d4
        moveq   #0,d5
        move.w  d2,d5
        add.l   d4,d5                       | d4 to d5: the sectors
        lea     table,a0
        move.w  pieces,d3
        subq.w  #1,d3
1:      cmp.b   (a0),d0
        bne     5f
        move.l  C_FIRST(a0),d1
        cmp.l   d5,d1
        bhs     5f
        moveq   #0,d6
2:      cmp.l   d4,d1
        blo     3f
        cmp.l   d5,d1
        bhs     3f
        move.w  C_VALID(a0),d7
        bclr    d6,d7
        move.w  d7,C_VALID(a0)
        move.w  C_CHANGED(a0),d7
        bclr    d6,d7
        move.w  d7,C_CHANGED(a0)
3:      addq.l  #1,d1
        addq.w  #1,d6
        cmpi.w  #PIECE,d6
        bne     2b
5:      lea     C_SIZE(a0),a0
        dbra    d3,1b
        movem.l (sp)+,d3-d7
        rts

| ------------------------------------------------------------------ disk ---

| d0.w sectors from d1.l of drive d2.w to a0.  -> d0 = 0 or an error, flags set
| Reports an error to the program's critical error handler, which may say "again".
| changes d1-d2/a0-a1
disk_read:
        andi.l  #0xFFFF,d0
        bra     1f
| The same from a0 to the disk.
disk_write:
        andi.l  #0xFFFF,d0
        ori.l   #0x10000,d0
1:      movem.l d0-d2/a0,-(sp)
        bsr     transfer
        beq     2f
        move.l  a2,-(sp)
        move.w  4+10(sp),-(sp)
        move.w  d0,-(sp)
        move.l  etv_critic.w,a0
        jsr     (a0)
        addq.l  #4,sp
        move.l  (sp)+,a2
        cmpi.l  #0x10000,d0
        bne     2f
        movem.l (sp)+,d0-d2/a0
        bra     1b
2:      lea     16(sp),sp
        tst.l   d0
        rts
| Reading without asking the handler.
disk_read_quietly:
        andi.l  #0xFFFF,d0
| d0 = sectors, and 1 in the high word to write
transfer:
        cmpi.w  #2,d2
        blo     1f
        move.l  hdv_rw.w,a1                 | a hard disk, and no other driver has
        cmpa.l  #do_rw,a1                   |   taken over: straight there
        beq     hard_transfer
1:      move.l  a2,-(sp)                    | drivers may use it
        move.l  d1,-(sp)                    | a large number goes here, with -1 in
        move.w  d2,-(sp)                    |   its old place
        cmpi.l  #0xFFFF,d1
        blo     2f
        moveq   #-1,d1
2:      move.w  d1,-(sp)
        move.w  d0,-(sp)
        move.l  a0,-(sp)
        swap    d0
        ori.w   #2,d0                       | changes are looked for elsewhere
        move.w  d0,-(sp)
        move.l  hdv_rw.w,a0
        jsr     (a0)
        lea     16(sp),sp
        move.l  (sp)+,a2
        tst.l   d0
        rts

        .lcomm  pieces,2
        .comm   cache_bytes,4
        .lcomm  uses,4
        .lcomm  recent,4
        .lcomm  recent_sector,2
        .lcomm  table,MOST*C_SIZE
