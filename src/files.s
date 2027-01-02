| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - files: folders, paths, reading, writing, and the GEMDOS calls for them
|
| Written from the published descriptions of the FAT format and of GEMDOS.
|
| Inside: a5 = the drive, d3 = first cluster of a folder (0 = the root folder),
| d4 = number of an entry in it.  Routines return d0 = 0 or a negative error.
|
| What reaches the disk when: a long write goes there at once.  Short ones gather in
| the cache until they fill a track.  Everything else, such as the rest of a file,
| the FAT and the folders, is written before the call that changed it returns; for a
| file that is being written that call is Fclose, or the end of the program.
|
| Changed sectors are only ever kept for one drive, the one in `changed_drive`, and
| `drive` has made sure in the same call that it still holds the same disk.

        .include "src/hw.inc"
        .text
        .globl  files_init,files_end
        .globl  dsetdrv,dgetdrv,fsetdta,fgetdta,dfree,dsetpath,dgetpath,fopen,fclose,fread
        .globl  fwrite,fseek,fattrib,fdup,fforce,fsfirst,fsnext,fdatime
        .globl  file_open,file_read,files_sync,start_written
        .globl  fcreate,fdelete,frename,dcreate,ddelete

        .equ    P_DTA,      0x20            | in the base page
        .equ    P_FOLDERS,  0x40            | 16 words: current folder of each drive
        .equ    P_STDFH,    0x30
        .equ    P_CURDRV,   0x37

        .equ    E_CHNG,     -14
        .equ    EINVFN,     -32
        .equ    EFILNF,     -33
        .equ    EPTHNF,     -34
        .equ    ENHNDL,     -35
        .equ    EACCDN,     -36
        .equ    EIHNDL,     -37
        .equ    EDRIVE,     -46
        .equ    ENSAME,     -48
        .equ    ENMFIL,     -49
        .equ    ERANGE,     -64

        | A drive.  Sectors have 512 bytes here, whatever the disk says: partitions
        | above 32 MB claim to have larger ones.
        .equ    D_READY,    0               | the rest is valid
        .equ    D_NUMBER,   2
        .equ    D_FAT,      4               | first sector of the FAT to read
        .equ    D_ROOT,     6               | first sector of the root folder
        .equ    D_ENTRIES,  8               | entries in the root folder
        .equ    D_DATA,     10              | first sector of cluster 2
        .equ    D_CLUSTER,  12              | sectors in a cluster
        .equ    D_CLUSTERS, 14              | on the disk
        .equ    D_WIDE,     16              | 16-bit FAT
        .equ    D_FATS,     18              | copies of the FAT: 1 or 2
        .equ    D_SUM,      20              | of the first two sectors, to know it again
        .equ    D_SECTORS,  24              | on the disk
        .equ    D_LOW,      28              | first and last sector of the FAT that was
        .equ    D_HIGH,     30              |   changed, and not in the copy; low > high: none
        .equ    D_HINT,     32              | no cluster below this one is free
        .equ    D_FATSIZE,  34              | sectors
        .equ    D_FREE,     36              | free clusters; -1 = not counted yet
        .equ    D_SIZE,     40
        .equ    DRIVES,     16

        | An open file
        .equ    F_OWNER,    0               | base page; 0 = free
        .equ    F_DRIVE,    4
        .equ    F_FIRST,    8               | cluster
        .equ    F_CLUSTER,  10              | where F_AT is
        .equ    F_INDEX,    12              | which one that is in the file
        .equ    F_DEVICE,   14              | negative: not a file at all
        .equ    F_LENGTH,   16
        .equ    F_AT,       20
        .equ    F_TIME,     24              | time and date
        .equ    F_USERS,    28              | handles that share it
        .equ    F_EOFFSET,  30              | where its entry is: offset, sector
        .equ    F_ESECTOR,  32
        .equ    F_CHANGED,  36              | the entry has to be written
        .equ    F_STAMPED,  38              | with the time that Fdatime set
        .equ    F_MODE,     40              | as for Fopen
        .equ    F_SIZE,     44
        .equ    FILES,      40
        .equ    FIRST,      6               | handles below are the standard ones

        | An entry in a folder
        .equ    E_NAME,     0
        .equ    E_ATTR,     11
        .equ    E_TIME,     22
        .equ    E_CLUSTER,  26
        .equ    E_LENGTH,   28
        .equ    ENTRY,      32
        .equ    A_READONLY, 0
        .equ    A_LABEL,    3
        .equ    A_FOLDER,   4

| void files_init(void)
files_init:
        lea     drives,a0
        move.w  #DRIVES*D_SIZE/2-1,d0
1:      clr.w   (a0)+
        dbra    d0,1b
        lea     open_files,a0
        move.w  #FILES*F_SIZE/4-1,d0
2:      clr.l   (a0)+
        dbra    d0,2b
        lea     root_page,a0
        move.l  #0xFFFFFEFD,P_STDFH(a0)     | console twice, serial, printer
        move.w  #0xFFFF,P_STDFH+4(a0)
        clr.l   changed_drive
        rts

| Close all files of the program d0.
files_end:
        movem.l d0-d7/a0-a6,-(sp)
        move.l  d0,d3
        lea     open_files,a4
        moveq   #FILES-1,d4
1:      cmp.l   F_OWNER(a4),d3
        bne     2f
        bsr     close_file
2:      lea     F_SIZE(a4),a4
        dbra    d4,1b
        movem.l (sp)+,d0-d7/a0-a6
        rts

| Little-endian word at \from -> \reg.w
        .macro  LITTLE from,reg
        move.w  \from,\reg
        ror.w   #8,\reg
        .endm

| ------------------------------------------------------------------ drives ---

| d0.w = drive -> a5 = the drive, ready to use, d0 = 0 or an error (flags set)
| changes d1-d2/a0-a2
drive:  move.l  changed_drive,d1            | changes on another one: write them first
        beq     1f
        move.l  d1,a5
        cmp.w   D_NUMBER(a5),d0
        beq     1f
        bsr     files_sync
1:      cmpi.w  #DRIVES,d0
        bhs     8f
        move.l  _drvbits.w,d1
        btst    d0,d1
        beq     8f
        move.w  d0,d1
        mulu    #D_SIZE,d1
        lea     drives,a5
        adda.w  d1,a5
        move.w  d0,D_NUMBER(a5)
        move.w  d0,-(sp)
        move.l  hdv_mediach.w,a0
        jsr     (a0)
        addq.l  #2,sp
        tst.l   d0
        bmi     9f
        tst.w   D_READY(a5)
        beq     mount
        tst.l   d0
        beq     9f

        | Perhaps another disk: compare the start of it.
        bsr     sum
        tst.l   d1
        bmi     gone
        cmp.l   D_SUM(a5),d0
        bne     mount
        move.w  D_NUMBER(a5),-(sp)
        bsr     floppy_same
        addq.l  #2,sp
        moveq   #0,d0
9:      rts
8:      moveq   #EDRIVE,d0
        rts

| -> d0 = sum over the first two sectors: the serial number, the layout, and the
| start of the FAT.  d1 negative after an error.   changes d2/a0-a2
sum:    move.w  D_NUMBER(a5),d2
        lea     disk_buffer,a0
        moveq   #2,d0
        moveq   #0,d1
        bsr     disk_read_quietly
        bne     2f
        lea     disk_buffer,a0
add_up: moveq   #0,d0
        move.w  #1024/4-1,d1
1:      rol.l   #1,d0
        add.l   (a0)+,d0
        dbra    d1,1b
        moveq   #0,d1
        rts
2:      move.l  d0,d1
        rts

| The first piece a2 of a disk was written: from now on it is known by this.
| changes d0-d2/a0-a1
start_written:
        move.l  a5,-(sp)
        moveq   #0,d0
        move.b  (a2),d0                     | drive
        mulu    #D_SIZE,d0
        lea     drives,a5
        adda.l  d0,a5
        moveq   #3,d0
        and.w   8(a2),d0                    | has it both sectors?
        subq.w  #3,d0
        bne     1f
        move.l  12(a2),a0
        bsr     add_up
        bra     2f
1:      move.l  a2,-(sp)
        bsr     sum
        move.l  (sp)+,a2
        tst.l   d1
        bmi     3f
2:      move.l  d0,D_SUM(a5)
3:      move.l  (sp)+,a5
        rts

| Look at a new disk: nothing that was known of the old one holds.
mount:  bsr     forget
        move.w  D_NUMBER(a5),-(sp)
        move.l  hdv_bpb.w,a0
        jsr     (a0)
        addq.l  #2,sp
        tst.l   d0
        beq     8f
        move.l  d0,a0
        moveq   #0,d2
        move.w  (a0),d2
        moveq   #9,d1
        lsr.w   d1,d2                       | d2 = sectors of 512 bytes in one of its
        beq     8f
        cmpi.w  #1,d2
        beq     1f
        cmpi.w  #2,D_NUMBER(a5)             | only the driver of this ROM is asked for
        blo     8f                          |   parts of them
        move.l  hdv_rw.w,a1
        cmpa.l  #do_rw,a1
        bne     8f
1:      move.w  2(a0),d0
        mulu    d2,d0
        move.w  d0,D_CLUSTER(a5)
        move.w  6(a0),d0                    | sectors of the root folder
        mulu    d2,d0
        move.w  12(a0),d1
        mulu    d2,d1
        move.w  d1,D_DATA(a5)
        sub.w   d0,d1
        move.w  d1,D_ROOT(a5)
        lsl.w   #4,d0
        move.w  d0,D_ENTRIES(a5)
        move.w  8(a0),d0
        mulu    d2,d0
        move.w  d0,D_FATSIZE(a5)
        move.w  10(a0),d1                   | last FAT
        mulu    d2,d1
        move.w  #1,D_FATS(a5)
        move.w  16(a0),d0
        btst    #1,d0
        bne     4f
        sub.w   D_FATSIZE(a5),d1            | the first of two
        move.w  #2,D_FATS(a5)
4:      move.w  d1,D_FAT(a5)
        andi.w  #1,d0
        move.w  d0,D_WIDE(a5)
        move.w  14(a0),d0
        move.w  d0,D_CLUSTERS(a5)
        mulu    D_CLUSTER(a5),d0
        moveq   #0,d1
        move.w  D_DATA(a5),d1
        add.l   d1,d0
        move.l  d0,D_SECTORS(a5)
        moveq   #-1,d0
        move.l  d0,D_FREE(a5)
        bsr     sum
        tst.l   d1
        bmi     8f
        move.l  d0,D_SUM(a5)
        move.w  #1,D_READY(a5)
        moveq   #0,d0
        rts
not_ready:
8:      move.w  D_NUMBER(a5),-(sp)
        move.w  #-2,-(sp)                   | "drive not ready"
        move.l  etv_critic.w,a0
        jsr     (a0)
        addq.l  #4,sp
        cmpi.l  #0x10000,d0
        beq     mount
        tst.l   d0
        bmi     9f
        moveq   #-2,d0
9:      rts

| No disk, or it cannot be read.
gone:   bsr     forget
        bra     not_ready
| changes d0-d1/a0
forget: clr.w   D_READY(a5)
        bsr     no_changes
        move.w  D_NUMBER(a5),d0
        bsr     cache_forget
        lea     open_files,a0               | files on it are gone
        moveq   #FILES-1,d1
1:      cmpa.l  F_DRIVE(a0),a5
        bne     2f
        move.w  #-1,F_FIRST(a0)             | F_CHANGED stays: Fclose has to tell
2:      lea     F_SIZE(a0),a0
        dbra    d1,1b
        move.w  D_NUMBER(a5),d1             | every running program: root folder
        add.w   d1,d1
        move.l  run,a0
3:      clr.w   P_FOLDERS(a0,d1.w)
        move.l  0x24(a0),d0
        move.l  d0,a0
        bne     3b
        rts
| changes d0
no_changes:
        cmpa.l  changed_drive,a5
        bne     1f
        clr.l   changed_drive
1:      move.w  #-1,D_LOW(a5)
        clr.w   D_HIGH(a5)
        move.w  #2,D_HINT(a5)
        moveq   #-1,d0
        move.l  d0,D_FREE(a5)
        rts

| Sector d1.l of drive a5 -> a0 = data, d2 = sectors in a row   (d0, flags: error)
sector: move.w  D_NUMBER(a5),d0
        move.l  D_SECTORS(a5),d2
        bra     cache_get

| d0.w = cluster -> d0.w = the next one, 0 after the last; or negative long
| changes d1-d2/a0-a1.  last_raw = what the FAT said: 0 if the cluster is free
next_cluster:
        move.l  d3,-(sp)
        moveq   #0,d3
        move.w  d0,d3
        subq.w  #2,d0
        cmp.w   D_CLUSTERS(a5),d0
        bhs     7f                          | not a cluster: the FAT is damaged
        tst.w   D_WIDE(a5)
        beq     1f
        moveq   #0,d1
        move.w  d3,d1
        lsr.w   #8,d1
        add.w   D_FAT(a5),d1
        bsr     sector
        bmi     8f
        andi.w  #0xFF,d3
        add.w   d3,d3
        moveq   #0,d0
        move.w  (a0,d3.w),d0
        ror.w   #8,d0
        move.w  d0,last_raw
        cmpi.w  #0xFFF8,d0
        blo     8f
        moveq   #0,d0
        bra     8f

        | Twelve bits: one and a half bytes each, sometimes across two sectors
1:      move.w  d3,d0
        lsr.w   #1,d0
        add.w   d3,d0                       | d0 = offset in the FAT
        lsr.w   #1,d3                       | (keep whether it is odd)
        scs     d3
        swap    d3
        move.w  d0,d3
        bsr     3f
        bmi     8f
        move.b  d0,-(sp)
        addq.w  #1,d3
        bsr     3f
        bmi     6f
        lsl.w   #8,d0
        move.b  (sp)+,d0
        swap    d3
        tst.b   d3
        beq     2f
        lsr.w   #4,d0
2:      andi.l  #0xFFF,d0
        move.w  d0,last_raw
        cmpi.w  #0xFF8,d0
        blo     8f
        moveq   #0,d0
        bra     8f
3:      moveq   #0,d1
        move.w  d3,d1                       | byte d3.w of the FAT -> d0
        lsr.w   #8,d1
        lsr.w   #1,d1
        add.w   D_FAT(a5),d1
        bsr     sector
        bmi     4f
        move.w  d3,d1
        andi.w  #511,d1
        moveq   #0,d0
        move.b  (a0,d1.w),d0
        tst.l   d0                          | the byte alone could look negative
4:      rts
6:      addq.l  #2,sp
        bra     8f
7:      moveq   #0,d0
8:      movem.l (sp)+,d3
        tst.l   d0
        rts

| d0.w = cluster -> d1.l = its first sector
first_sector:
        move.w  d0,d1
        subq.w  #2,d1
        mulu    D_CLUSTER(a5),d1
        move.l  d2,-(sp)
        moveq   #0,d2
        move.w  D_DATA(a5),d2
        add.l   d2,d1
        move.l  (sp)+,d2
        rts

| ----------------------------------------------------------------- changes ---

| The sector that cache_get or cache_new gave last was changed.  Keeps a0.
| changes d0-d1/a1
changed:
        move.l  a5,changed_drive
        bra     cache_changed

| Everything that was changed on drive a5 goes to the disk.
| -> d0 = 0 or an error (flags set), and then nothing is left of the changes
| changes d1-d2/a0-a2
flush:  move.w  D_LOW(a5),d1                | the second FAT gets what the first got
        cmpi.w  #2,D_FATS(a5)
        bne     3f
1:      cmp.w   D_HIGH(a5),d1
        bhi     3f
        move.w  d1,-(sp)
        add.w   D_FAT(a5),d1
        andi.l  #0xFFFF,d1
        bsr     sector
        bmi     8f
        move.l  a0,a2                       | stays: it is the one used last
        moveq   #0,d1
        move.w  (sp),d1
        add.w   D_FAT(a5),d1
        add.w   D_FATSIZE(a5),d1
        move.w  D_NUMBER(a5),d0
        bsr     cache_new
        bne     8f
        pea     512.w
        move.l  a0,-(sp)
        move.l  a2,-(sp)
        bsr     mem_copy
        lea     12(sp),sp
        bsr     changed
        move.w  (sp)+,d1
        addq.w  #1,d1
        bra     1b
3:      move.w  D_NUMBER(a5),d0
        bsr     cache_flush
        bne     abandon
        move.w  #-1,D_LOW(a5)
        clr.w   D_HIGH(a5)
        clr.l   changed_drive
        moveq   #0,d0
        rts
8:      addq.l  #2,sp

| The disk cannot be written, error d0: go back to what is on it.  Files that were
| being written there cannot be used any more, because their clusters may not be theirs.
| -> d0 (flags set)                         changes d1-d2/a0-a1
abandon:
        move.l  d0,-(sp)
        move.w  D_NUMBER(a5),d0
        bsr     cache_forget
        bsr     no_changes
        lea     open_files,a0
        moveq   #FILES-1,d1
1:      cmpa.l  F_DRIVE(a0),a5
        bne     2f
        tst.w   F_CHANGED(a0)
        beq     2f
        move.w  #-1,F_FIRST(a0)             | F_CHANGED stays: Fclose has to tell
2:      lea     F_SIZE(a0),a0
        dbra    d1,1b
        move.l  (sp)+,d0
        rts

| End of a call that changes the disk, with d0 as its result so far: write what it did,
| or take it back if the disk failed.
| -> d0 (flags set)                         changes d1-d2/a0-a2
finish: bsr     check_disk
        move.l  d0,-(sp)
        tst.l   changed_drive
        beq     1f
        bsr     flush
        bmi     2f
1:      move.l  (sp)+,d0
        rts
2:      addq.l  #4,sp
        tst.l   d0
        rts

| d0 = result: if it is an error of the disk, forget the changes.  -> d0 (flags set)
check_disk:
        tst.l   d0
        bpl     1f
        cmpi.l  #EINVFN,d0                  | -32 and below: only GEMDOS said no
        ble     1f
        cmpi.l  #E_CHNG,d0
        beq     1f
        bra     abandon
1:      tst.l   d0
        rts

| Before anything goes past the cache: write what is waiting.   keeps all registers
files_sync:
        tst.l   changed_drive
        beq     1f
        movem.l d0-d2/a0-a2/a5,-(sp)
        move.l  changed_drive,a5
        move.w  D_NUMBER(a5),d0
        bsr     drive                       | is it still the same disk?
        bne     2f
        tst.l   changed_drive
        beq     2f
        bsr     flush
2:      movem.l (sp)+,d0-d2/a0-a2/a5
1:      rts

| Entry d0.w of the FAT becomes d1.w (0xFFFF: the last cluster of a file).
| -> d0 = 0 or an error (flags set)         changes d1-d2/a0-a1
set_cluster:
        movem.l d3-d5,-(sp)
        move.w  d0,d3
        move.w  d1,d4
        tst.w   D_WIDE(a5)
        beq     1f
        move.w  d3,d1
        lsr.w   #8,d1
        bsr     fat_sector
        bmi     9f
        andi.w  #0xFF,d3
        add.w   d3,d3
        ror.w   #8,d4
        move.w  d4,(a0,d3.w)
        bra     8f

        | Twelve bits.  The first byte has the low eight, or the low four on top;
        | the second one has the rest.
1:      move.w  d3,d5
        lsr.w   #1,d5
        add.w   d3,d5                       | d5 = offset
        andi.w  #0xFFF,d4
        btst    #0,d3
        bne     2f
        move.w  d4,d2
        lsr.w   #8,d2
        andi.w  #0xFF,d4
        move.w  d2,-(sp)
        move.w  #0x00F0,-(sp)               | what stays of the first and the second
        bra     3f
2:      move.w  d4,d2
        lsr.w   #4,d2
        lsl.w   #4,d4
        andi.w  #0xF0,d4
        move.w  d2,-(sp)
        move.w  #0x0F00,-(sp)
3:      move.b  (sp),d3
        bsr     4f
        bmi     7f
        addq.w  #1,d5
        move.b  1(sp),d3
        move.w  2(sp),d4
        bsr     4f
        bmi     7f
        addq.l  #4,sp
        moveq   #0,d0
        bra     9f
7:      addq.l  #4,sp
        tst.l   d0
        bra     9f

4:      move.w  d5,d1                       | byte d5: keep the bits d3, add d4
        lsr.w   #8,d1
        lsr.w   #1,d1
        bsr     fat_sector
        bmi     5f
        move.w  d5,d1
        andi.w  #511,d1
        and.b   (a0,d1.w),d3
        or.b    d4,d3
        move.b  d3,(a0,d1.w)
        bsr     changed
        moveq   #0,d0
5:      rts

8:      bsr     changed
        moveq   #0,d0
9:      movem.l (sp)+,d3-d5
        rts

| Sector d1.w of the FAT, to be changed -> as for `sector`
fat_sector:
        cmp.w   D_LOW(a5),d1
        bhs     1f
        move.w  d1,D_LOW(a5)
1:      cmp.w   D_HIGH(a5),d1
        bls     2f
        move.w  d1,D_HIGH(a5)
2:      add.w   D_FAT(a5),d1
        andi.l  #0xFFFF,d1
        bra     sector

| Take a free cluster and put it behind cluster d1.w; d1 = 0: it begins something new.
| Files stay in one piece where they can: the next cluster is tried first.
| -> d0 = cluster, 0 if the disk is full, or an error (flags set)
| changes d1-d2/a0-a1
allocate:
        movem.l d3-d5,-(sp)
        move.w  d1,d5
        move.w  d1,d3
        addq.w  #1,d3
        tst.w   d5
        bne     1f
        move.w  D_HINT(a5),d3
1:      move.w  D_CLUSTERS(a5),d4
2:      move.w  d3,d0
        subq.w  #2,d0
        cmp.w   D_CLUSTERS(a5),d0
        blo     3f
        moveq   #2,d3                       | go on from the first one
3:      tst.w   D_WIDE(a5)
        bne     7f
        bsr     raw_entry
        bmi     9f
        beq     4f
        addq.w  #1,d3
        subq.w  #1,d4
        bne     2b
        moveq   #0,d0
        bra     9f
4:      move.w  d3,d0
        moveq   #-1,d1
        bsr     set_cluster
        bmi     9f
        tst.w   d5
        bne     5f
        move.w  d3,D_HINT(a5)
        addq.w  #1,D_HINT(a5)
        bra     6f
5:      move.w  d5,d0
        move.w  d3,d1
        bsr     set_cluster
        bmi     9f
6:      tst.l   D_FREE(a5)
        ble     61f
        subq.l  #1,D_FREE(a5)
61:     moveq   #0,d0
        move.w  d3,d0
        tst.l   d0                          | (the word alone could look negative)
9:      movem.l (sp)+,d3-d5
        rts

7:      moveq   #0,d1                       | 16 bits: look through a sector at a time
        move.w  d3,d1
        lsr.w   #8,d1
        add.w   D_FAT(a5),d1
        bsr     sector
        bmi     9b
        move.w  D_CLUSTERS(a5),d1
        addq.w  #2,d1
        moveq   #0,d0
        move.b  d3,d0
        add.w   d0,d0
        adda.w  d0,a0
71:     tst.w   (a0)+
        beq     4b
        addq.w  #1,d3
        subq.w  #1,d4
        beq     72f
        cmp.w   d1,d3
        beq     2b
        tst.b   d3
        bne     71b
        bra     2b
72:     moveq   #0,d0
        bra     9b

| Give back cluster d0.w and all that follow it.  -> d0 = 0 or an error (flags set)
| changes d1-d2/a0-a1
release:
        movem.l d3-d4,-(sp)
        move.w  d0,d3
1:      move.w  d3,d0
        subq.w  #2,d0
        cmp.w   D_CLUSTERS(a5),d0
        bhs     8f                          | the end, or the FAT is damaged
        move.w  d3,d0
        bsr     next_cluster
        bmi     9f
        move.w  d0,d4
        cmp.w   D_HINT(a5),d3
        bhs     2f
        move.w  d3,D_HINT(a5)
2:      move.w  d3,d0
        moveq   #0,d1
        bsr     set_cluster
        bmi     9f
        tst.l   D_FREE(a5)
        bmi     3f
        addq.l  #1,D_FREE(a5)
3:      move.w  d4,d3
        bra     1b
8:      moveq   #0,d0
9:      movem.l (sp)+,d3-d4
        rts

| Fill cluster d0.w with zeros.             -> d0 = 0 or an error (flags set)
| Clear the sector at a0: the Blitter does that in less than half the time.
| Keeps a0.                                 changes d0-d2/a1
blank:  move.l  a0,-(sp)
        pea     512.w
        move.l  a0,-(sp)
        bsr     mem_clear
        addq.l  #8,sp
        move.l  (sp)+,a0
        rts

| changes d1-d2/a0-a1
blank_cluster:
        movem.l d3-d4,-(sp)
        bsr     first_sector
        move.l  d1,d3
        move.w  D_CLUSTER(a5),d4
1:      move.w  D_NUMBER(a5),d0
        move.l  d3,d1
        bsr     cache_new
        bne     9f
        bsr     blank
        bsr     changed
        addq.l  #1,d3
        subq.w  #1,d4
        bne     1b
        moveq   #0,d0
9:      movem.l (sp)+,d3-d4
        rts

| ----------------------------------------------------------------- folders ---

| Entry d4 of the part of a folder that begins at cluster d3 (0 = root folder).
| Moves d3 and d4 on when it lies in a later cluster.
| -> a0 = entry, d0 = 0; or d0 = 1 at the end, or an error   (flags set)
| changes d1-d2/a1
entry:  tst.w   d3
        bne     1f
        cmp.w   D_ENTRIES(a5),d4
        bhs     8f
        moveq   #0,d1
        move.w  D_ROOT(a5),d1
        bra     3f
1:      move.w  D_CLUSTER(a5),d1
        lsl.w   #4,d1
        cmp.w   d1,d4
        blo     2f
        sub.w   d1,d4
        move.w  d3,d0
        bsr     next_cluster
        bmi     9f
        beq     8f
        move.w  d0,d3
        bra     1b
2:      move.w  d3,d0
        bsr     first_sector
3:      moveq   #0,d0
        move.w  d4,d0
        lsr.w   #4,d0
        add.l   d0,d1
        move.l  d1,entry_sector
        bsr     sector
        bmi     9f
        moveq   #15,d1
        and.w   d4,d1
        lsl.w   #5,d1
        move.w  d1,entry_offset
        adda.w  d1,a0
        moveq   #0,d0
        rts
8:      moveq   #1,d0
9:      rts

| Look for an entry from d3/d4 on that fits the pattern a3 and the attributes d5.
| d5: 0x08 alone finds the disk's label; else hidden files, system files and
| folders are found only if their bit is set.
| -> as for `entry`: a0 = the entry, d4 = its number
search: bsr     entry
        bne     9f
        move.b  (a0),d0
        beq     8f                          | none was ever used from here on
        cmpi.b  #0xE5,d0
        beq     5f                          | deleted
        move.b  E_ATTR(a0),d1
        cmpi.b  #0x0F,d1
        beq     5f                          | part of a long name
        cmpi.w  #8,d5
        bne     1f
        btst    #A_LABEL,d1
        beq     5f
        bra     2f
1:      btst    #A_LABEL,d1
        bne     5f
        andi.b  #0x16,d1
        move.b  d5,d2
        not.b   d2
        and.b   d2,d1
        bne     5f
2:      move.l  a3,a1
        move.l  a0,a2
        moveq   #11-1,d2
3:      move.b  (a1)+,d1
        cmpi.b  #'?',d1
        beq     4f
        cmp.b   (a2),d1
        bne     5f
4:      addq.l  #1,a2
        dbra    d2,3b
        moveq   #0,d0
        rts
5:      addq.w  #1,d4
        bra     search
8:      moveq   #1,d0
9:      rts

| Room for one more entry in folder d3, which grows if it has to; the root folder
| cannot.  -> a0 = entry, d0 = 0 or an error (flags set)    changes d1-d4/a1-a2
free_entry:
        moveq   #0,d4
1:      bsr     entry
        bmi     9f
        bne     3f
        move.b  (a0),d0
        beq     2f
        cmpi.b  #0xE5,d0
        beq     8f                          | deleted
        addq.w  #1,d4
        bra     1b

        | The first one never used.  The next marks the end from now on.
2:      movem.w d3-d4,-(sp)
        addq.w  #1,d4
        bsr     entry
        bmi     21f
        bne     21f
        tst.b   (a0)
        beq     21f
        clr.b   (a0)
        bsr     changed
        moveq   #0,d0
21:     movem.w (sp)+,d3-d4
        tst.l   d0
        bmi     9f
        bsr     entry
        rts

3:      tst.w   d3                          | full.  d3 = its last cluster, d4 = 0
        beq     7f
        move.w  d3,d1
        bsr     allocate
        bmi     9f
        beq     7f
        move.w  d0,d3
        bsr     blank_cluster
        bmi     9f
        bra     free_entry
7:      moveq   #EACCDN,d0
        rts
8:      moveq   #0,d0
9:      rts

| Is the name at a3 fit for something new?  -> d0 = 0 or an error (flags set)
| changes d1/a0
good_name:
        cmpi.b  #' ',(a3)
        beq     8f
        cmpi.b  #'.',(a3)
        beq     8f
        move.l  a3,a0
        moveq   #11-1,d1
1:      move.b  (a0)+,d0
        cmpi.b  #'?',d0
        beq     8f
        cmpi.b  #':',d0
        beq     8f
        cmpi.b  #' ',d0
        blo     8f
        dbra    d1,1b
        moveq   #0,d0
        rts
8:      moveq   #EACCDN,d0
        rts

| Write entry a0 anew: name a3, attributes d0.b, first cluster d1.w, no length, the
| time of now.  Keeps a0.                   changes d0-d2/a1-a2
make_entry:
        move.w  d1,-(sp)
        move.w  d0,-(sp)
        move.l  a0,-(sp)
        bsr     clock_now
        move.l  (sp),a0
        move.l  a3,a1
        moveq   #11-1,d1
1:      move.b  (a1)+,(a0)+
        dbra    d1,1b
        move.b  5(sp),(a0)+
        clr.l   (a0)+
        clr.l   (a0)+
        clr.w   (a0)+
        swap    d0
        ror.w   #8,d0
        move.w  d0,(a0)+
        swap    d0
        ror.w   #8,d0
        move.w  d0,(a0)+
        move.w  6(sp),d1
        ror.w   #8,d1
        move.w  d1,(a0)+
        clr.l   (a0)
        move.l  (sp)+,a0
        addq.l  #4,sp
        bra     changed

| Is there an open file whose entry is the one looked at last?
| -> eq: none.  ne: a1 = the first such     changes d1-d2
in_use: lea     open_files,a1
        moveq   #FILES-1,d1
1:      tst.l   F_OWNER(a1)
        beq     2f
        tst.w   F_DEVICE(a1)
        bmi     2f
        cmpa.l  F_DRIVE(a1),a5
        bne     2f
        cmpi.w  #-1,F_FIRST(a1)
        beq     2f
        move.l  F_ESECTOR(a1),d2
        cmp.l   entry_sector,d2
        bne     2f
        move.w  F_EOFFSET(a1),d2
        cmp.w   entry_offset,d2
        beq     3f
2:      lea     F_SIZE(a1),a1
        dbra    d1,1b
        moveq   #0,d1
        rts
3:      moveq   #1,d1
        rts

| The entry looked at last, once more: it may have left the cache since.
| -> a0, d0 = 0 or an error (flags set)     changes d1-d2/a1
same_entry:
        move.l  entry_sector,d1
        bsr     sector
        bmi     1f
        adda.w  entry_offset,a0
        moveq   #0,d0
1:      rts

| One name of a path, at a1, to 11 characters at a3.
| -> a1 behind it, d1 = the character that ended it (0 or \)
| changes d0/d2/a0
name:   move.l  a3,a0
        moveq   #11-1,d0
1:      move.b  #' ',(a0)+
        dbra    d0,1b
        cmpi.b  #'.',(a1)                   | "." and ".." are stored as they are
        bne     3f
        move.l  a3,a0
        moveq   #2-1,d0
2:      cmpi.b  #'.',(a1)
        bne     21f
        move.b  (a1)+,(a0)+
        dbra    d0,2b
21:     bra     8f
3:      move.l  a3,a0
        moveq   #8,d2                       | room
4:      move.b  (a1)+,d1
        beq     9f
        cmpi.b  #'\\',d1
        beq     9f
        cmpi.b  #'.',d1
        beq     7f
        cmpi.b  #'*',d1
        beq     6f
        cmpi.b  #'a',d1
        blo     5f
        cmpi.b  #'z',d1
        bhi     5f
        subi.b  #32,d1
5:      tst.w   d2
        beq     4b                          | too long: the rest is ignored
        move.b  d1,(a0)+
        subq.w  #1,d2
        bra     4b
6:      tst.w   d2                          | * is as many ? as there is room
        beq     4b
        move.b  #'?',(a0)+
        subq.w  #1,d2
        bra     6b
7:      lea     8(a3),a0                    | extension
        moveq   #3,d2
        bra     4b
8:      move.b  (a1)+,d1
        beq     9f
        cmpi.b  #'\\',d1
        bne     8b
9:      rts

| a1 = path -> a5 = drive, d3 = folder, pattern = its last name (a3 points to it)
| d0 = 0 or an error (flags set).  d6 = 1 if there is no last name.
| changes d1-d2/d4-d5/a0-a2
walk:   move.l  run,a2
        moveq   #0,d0
        move.b  P_CURDRV(a2),d0
        tst.b   (a1)
        beq     1f
        cmpi.b  #':',1(a1)
        bne     1f
        move.b  (a1),d0
        andi.b  #0xDF,d0
        subi.b  #'A',d0
        addq.l  #2,a1
1:      move.l  a1,-(sp)
        bsr     drive
        movem.l (sp)+,a1
        bne     9f
        move.w  D_NUMBER(a5),d0
        add.w   d0,d0
        move.l  run,a2
        move.w  P_FOLDERS(a2,d0.w),d3
        cmpi.b  #'\\',(a1)
        bne     2f
        moveq   #0,d3
        addq.l  #1,a1
2:      lea     pattern,a3
        moveq   #1,d6
        tst.b   (a1)
        beq     8f
        moveq   #0,d6
        bsr     name
        tst.b   d1
        beq     8f                          | that was the last one
        move.l  a1,-(sp)
        cmpi.b  #'.',(a3)
        bne     3f
        cmpi.b  #'.',1(a3)
        bne     4f                          | "." is where we are
        tst.w   d3
        beq     7f                          | nothing above the root folder
3:      moveq   #0,d4
        moveq   #0x16,d5
        bsr     search
        bmi     6f
        bne     7f
        btst    #A_FOLDER,E_ATTR(a0)
        beq     7f
        LITTLE  E_CLUSTER(a0),d3
4:      move.l  (sp)+,a1
        bra     2b
7:      moveq   #EPTHNF,d0
6:      addq.l  #4,sp
        tst.l   d0
        rts
8:      moveq   #0,d0
9:      rts

| ------------------------------------------------------------ drive calls ---

| long Dsetdrv(int drive)                   -> the drives there are
dsetdrv:
        move.l  run,a1
        move.w  (a0),d0
        cmpi.w  #DRIVES,d0
        bhs     1f
        move.b  d0,P_CURDRV(a1)
1:      move.l  _drvbits.w,d0
        rts
| int Dgetdrv(void)
dgetdrv:
        move.l  run,a1
        moveq   #0,d0
        move.b  P_CURDRV(a1),d0
        rts

| long Dfree(long info[4], int drive)       0 = current, 1 = A
| free clusters, clusters, bytes in a sector, sectors in a cluster
dfree:  movem.l d3-d4/a4-a5,-(sp)
        move.l  (a0)+,a4
        bsr     numbered
        bne     9f
        move.l  D_FREE(a5),d4               | counted once, then kept
        bpl     4f
        moveq   #0,d4
        move.w  #2,d3
        move.w  D_CLUSTERS(a5),-(sp)
        tst.w   D_WIDE(a5)
        bne     5f
1:      tst.w   (sp)
        beq     3f
        bsr     raw_entry
        bmi     8f
        bne     2f
        addq.l  #1,d4
2:      addq.w  #1,d3
        subq.w  #1,(sp)
        bra     1b
5:      moveq   #0,d1                       | 16 bits: a sector at a time
        move.w  d3,d1
        lsr.w   #8,d1
        add.w   D_FAT(a5),d1
        bsr     sector
        bmi     8f
        moveq   #0,d0
        move.b  d3,d0
        add.w   d0,d0
        adda.w  d0,a0
6:      tst.w   (a0)+
        bne     7f
        addq.l  #1,d4
7:      subq.w  #1,(sp)
        beq     3f
        addq.w  #1,d3
        tst.b   d3
        bne     6b
        bra     5b
3:      addq.l  #2,sp
        move.l  d4,D_FREE(a5)
4:      move.l  d4,(a4)+
        moveq   #0,d0
        move.w  D_CLUSTERS(a5),d0
        move.l  d0,(a4)+
        move.l  #512,(a4)+
        move.w  D_CLUSTER(a5),d0
        move.l  d0,(a4)
        moveq   #0,d0
        bra     9f
8:      addq.l  #2,sp
9:      movem.l (sp)+,d3-d4/a4-a5
        rts
| What the FAT says about cluster d3: d0 = 0 free, else used; or an error
raw_entry:
        move.w  d3,d0
        bsr     next_cluster
        bmi     1f
        bne     1f
        moveq   #1,d0                       | 0 was "last one" or "free"
        tst.w   last_raw
        bne     1f
        moveq   #0,d0
1:      rts

| (a0) = drive number as in Dfree and Dgetpath -> as for `drive`
numbered:
        move.w  (a0),d0
        subq.w  #1,d0
        bpl     drive
        move.l  run,a1
        moveq   #0,d0
        move.b  P_CURDRV(a1),d0
        bra     drive

| long Dsetpath(const char *path)
dsetpath:
        movem.l d3-d6/a3-a5,-(sp)
        move.l  (a0),a1
        bsr     walk
        bne     9f
        tst.w   d6
        bne     5f                          | ended with \, or was empty
        cmpi.b  #'.',(a3)
        bne     3f
        cmpi.b  #'.',1(a3)
        bne     5f
        tst.w   d3
        beq     8f
3:      moveq   #0,d4
        moveq   #0x16,d5
        bsr     search
        bmi     9f
        bne     8f
        btst    #A_FOLDER,E_ATTR(a0)
        beq     8f
        LITTLE  E_CLUSTER(a0),d3
5:      move.w  D_NUMBER(a5),d0
        add.w   d0,d0
        move.l  run,a0
        move.w  d3,P_FOLDERS(a0,d0.w)
        moveq   #0,d0
        bra     9f
8:      moveq   #EPTHNF,d0
9:      movem.l (sp)+,d3-d6/a3-a5
        rts

| long Dcreate(const char *path)
dcreate:
        movem.l d3-d7/a3-a5,-(sp)
        move.l  (a0),a1
        bsr     walk
        bne     9f
        tst.w   d6
        bne     8f
        bsr     good_name
        bmi     9f
        move.w  d3,d7                       | d7 = the folder it goes into
        moveq   #0,d4
        moveq   #0x16,d5
        bsr     search
        bmi     9f
        beq     8f                          | there is one of that name
        move.w  d7,d3
        bsr     free_entry
        bmi     7f
        moveq   #0,d1
        bsr     allocate
        bmi     7f
        beq     8f
        move.w  d0,d6                       | d6 = its cluster
        move.l  entry_sector,-(sp)
        move.w  entry_offset,-(sp)
        bsr     blank_cluster
        bmi     6f
        move.w  d6,d0
        bsr     first_sector
        bsr     sector
        bmi     6f
        lea     dots(pc),a3
        moveq   #0x10,d0
        move.w  d6,d1
        bsr     make_entry
        lea     ENTRY(a0),a0
        lea     dots+11(pc),a3
        moveq   #0x10,d0
        move.w  d7,d1
        bsr     make_entry
        move.w  (sp)+,entry_offset
        move.l  (sp)+,entry_sector
        bsr     same_entry
        bmi     7f
        lea     pattern,a3
        moveq   #0x10,d0
        move.w  d6,d1
        bsr     make_entry
        moveq   #0,d0
7:      bsr     finish
        bra     9f
6:      addq.l  #6,sp
        bra     7b
8:      moveq   #EACCDN,d0
        bra     7b                          | (its folder may have grown)
9:      movem.l (sp)+,d3-d7/a3-a5
        rts
dots:   .ascii  ".          "
        .ascii  "..         "
        .even

| long Ddelete(const char *path)            only an empty one that nobody is in
ddelete:
        movem.l d3-d7/a3-a5,-(sp)
        move.l  (a0),a1
        bsr     walk
        bne     9f
        tst.w   d6
        bne     7f
        cmpi.b  #'.',(a3)
        beq     8f
        moveq   #0,d4
        moveq   #0x16,d5
        bsr     search
        bmi     9f
        bne     7f
        btst    #A_FOLDER,E_ATTR(a0)
        beq     7f
        LITTLE  E_CLUSTER(a0),d7            | d7 = its cluster
        move.w  D_NUMBER(a5),d0
        add.w   d0,d0
        move.l  run,a0
1:      cmp.w   P_FOLDERS(a0,d0.w),d7
        beq     8f
        move.l  0x24(a0),d1                 | the program that started this one
        move.l  d1,a0
        bne     1b
        move.l  entry_sector,-(sp)
        move.w  entry_offset,-(sp)
        move.w  d7,d3
        moveq   #2,d4                       | behind "." and ".."
2:      bsr     entry
        bmi     6f
        bne     4f
        move.b  (a0),d0
        beq     4f
        cmpi.b  #0xE5,d0
        beq     3f
        cmpi.b  #0x0F,E_ATTR(a0)
        bne     5f
3:      addq.w  #1,d4
        bra     2b
4:      move.w  (sp)+,entry_offset
        move.l  (sp)+,entry_sector
        bsr     same_entry
        bmi     9f
        bsr     delete
        bsr     finish
        bra     9f
5:      moveq   #EACCDN,d0
6:      addq.l  #6,sp
        bra     9f
7:      moveq   #EPTHNF,d0
        bra     9f
8:      moveq   #EACCDN,d0
9:      movem.l (sp)+,d3-d7/a3-a5
        rts

| Delete entry a0, just looked at, and what belongs to it.
| -> d0 = 0 or an error (flags set)         changes d1-d2/a0-a1
delete: LITTLE  E_CLUSTER(a0),d2
        move.b  #0xE5,(a0)
        move.w  d2,-(sp)
        bsr     changed
        move.w  (sp)+,d0
        bra     release

| long Dgetpath(char *path, int drive)      0 = current, 1 = A
| Only the first cluster of the folder is known, so the names are found by going
| up: each folder is looked for in the one above.
dgetpath:
        movem.l d3-d7/a3-a5,-(sp)
        move.l  (a0)+,a4
        clr.b   (a4)
        bsr     numbered
        bne     9f
        move.w  D_NUMBER(a5),d0
        add.w   d0,d0
        move.l  run,a0
        move.w  P_FOLDERS(a0,d0.w),d7       | d7 = folder to name
        lea     path_end,a3                 | built from its end
        clr.b   (a3)
1:      tst.w   d7
        beq     5f
        move.w  d7,d3
        moveq   #1,d4                       | the second entry is ".."
        bsr     entry
        bmi     9f
        bne     8f
        LITTLE  E_CLUSTER(a0),d3
        move.w  d3,d6                       | d6 = the one above
        moveq   #0,d4
2:      bsr     entry
        bmi     9f
        bne     8f
        move.b  (a0),d0
        beq     8f
        cmpi.b  #0xE5,d0
        beq     3f
        cmpi.b  #'.',d0
        beq     3f
        btst    #A_FOLDER,E_ATTR(a0)
        beq     3f
        LITTLE  E_CLUSTER(a0),d0
        cmp.w   d7,d0
        beq     4f
3:      addq.w  #1,d4
        bra     2b
4:      lea     -16(sp),sp
        move.l  sp,a1
        bsr     readable
        move.l  a1,d0
        sub.l   sp,d0                       | length and the 0
        lea     (sp,d0.w),a1
        subq.l  #1,a1
        subq.w  #2,d0
41:     move.b  -(a1),-(a3)
        dbra    d0,41b
        move.b  #'\\',-(a3)
        lea     16(sp),sp
        move.w  d6,d7
        cmpa.l  #path+20,a3
        bhi     1b
5:      move.b  (a3)+,(a4)+
        bne     5b
        moveq   #0,d0
        bra     9f
8:      moveq   #EPTHNF,d0
9:      movem.l (sp)+,d3-d7/a3-a5
        rts

| Name of the entry a0 as NAME.EXT with a 0 at a1; a1 ends behind the 0.
| changes d0-d2/a2
readable:
        move.l  a0,a2
        moveq   #8,d1
        bsr     1f
        cmpi.b  #' ',(a2)
        beq     4f
        move.b  #'.',(a1)+
        moveq   #3,d1
        bsr     1f
4:      clr.b   (a1)+
        rts
        | d1 characters without the spaces at their end; a2 goes behind them
1:      move.w  d1,d2
2:      cmpi.b  #' ',-1(a2,d2.w)
        bne     3f
        subq.w  #1,d2
        bne     2b
3:      adda.w  d1,a2
        move.w  d1,d0
        neg.w   d0                          | offset of the first one from a2
        bra     32f
31:     move.b  (a2,d0.w),(a1)+
        addq.w  #1,d0
32:     dbra    d2,31b
        rts

| ----------------------------------------------------------------- finding ---

| void Fsetdta(void *dta)
fsetdta:
        move.l  run,a1
        move.l  (a0),P_DTA(a1)
        rts
| void *Fgetdta(void)
fgetdta:
        move.l  run,a1
        move.l  P_DTA(a1),d0
        rts

        | The DTA; its first 21 bytes belong to the system
        .equ    T_PATTERN,  0
        .equ    T_ATTR,     11
        .equ    T_DRIVE,    12
        .equ    T_FOLDER,   14              | and the entry in it to go on with
        .equ    T_ENTRY,    16
        .equ    T_FOUND,    21              | attributes, time, date, length, name

| long Fsfirst(const char *path, int attributes)
fsfirst:
        movem.l d3-d6/a3-a5,-(sp)
        move.w  4(a0),-(sp)
        move.l  (a0),a1
        bsr     walk
        movem.w (sp)+,d5
        bne     9f
        tst.w   d6
        bne     8f
        move.l  run,a0
        move.l  P_DTA(a0),a4
        move.l  a4,a0
        moveq   #11-1,d0
1:      move.b  (a3)+,(a0)+
        dbra    d0,1b
        move.b  d5,T_ATTR(a4)
        move.w  D_NUMBER(a5),d0
        move.b  d0,T_DRIVE(a4)
        moveq   #0,d4
        bsr     found
        bmi     9f
        beq     9f
8:      moveq   #EFILNF,d0
9:      movem.l (sp)+,d3-d6/a3-a5
        rts

| long Fsnext(void)
fsnext: movem.l d3-d6/a3-a5,-(sp)
        move.l  run,a0
        move.l  P_DTA(a0),a4
        moveq   #0,d0
        move.b  T_DRIVE(a4),d0
        bsr     drive
        bne     9f
        movem.w T_FOLDER(a4),d3-d4
        moveq   #0,d5
        move.b  T_ATTR(a4),d5
        bsr     found
        bmi     9f
        beq     9f
        moveq   #ENMFIL,d0
9:      movem.l (sp)+,d3-d6/a3-a5
        rts

| Next entry for the DTA a4, from d3/d4 with the attributes d5
found:  move.l  a4,a3
        bsr     search
        bne     9f
        move.w  d4,d0
        addq.w  #1,d0
        move.w  d3,T_FOLDER(a4)
        move.w  d0,T_ENTRY(a4)
        lea     T_FOUND(a4),a1
        move.b  E_ATTR(a0),(a1)+
        LITTLE  E_TIME(a0),d0
        move.w  d0,(a1)+
        LITTLE  E_TIME+2(a0),d0
        move.w  d0,(a1)+
        LITTLE  E_LENGTH+2(a0),d0
        move.w  d0,(a1)+
        LITTLE  E_LENGTH(a0),d0
        move.w  d0,(a1)+
        bsr     readable
        moveq   #0,d0
9:      rts

| ------------------------------------------------------------------- files ---

| d0.w = handle -> a4 = open file, d0 = 0; or d0 = 1 and d1 = device (-1 console,
| -2 serial, -3 printer); or an error    (flags set)
handle: tst.w   d0
        bmi     2f
        cmpi.w  #FIRST,d0
        bhs     1f
        move.l  run,a4
        move.b  P_STDFH(a4,d0.w),d0         | wherever it leads now
        ext.w   d0
        bmi     2f
1:      subi.w  #FIRST,d0
        cmpi.w  #FILES,d0
        bhs     8f
        mulu    #F_SIZE,d0
        lea     open_files,a4
        adda.w  d0,a4
        tst.l   F_OWNER(a4)
        beq     8f
        move.w  F_DEVICE(a4),d1
        bmi     3f
        cmpi.w  #-1,F_FIRST(a4)
        beq     7f
        moveq   #0,d0
        rts
2:      move.w  d0,d1
3:      moveq   #1,d0
        rts
7:      moveq   #E_CHNG,d0                  | its disk was taken out
        rts
8:      moveq   #EIHNDL,d0
        rts

| -> a4 = a free file, d0 = its handle; or an error (flags set)   changes d1
new_file:
        lea     open_files,a4
        moveq   #FIRST,d0
        moveq   #FILES-1,d1
1:      tst.l   F_OWNER(a4)
        beq     2f
        lea     F_SIZE(a4),a4
        addq.w  #1,d0
        dbra    d1,1b
        moveq   #ENHNDL,d0
        rts
2:      move.l  run,F_OWNER(a4)
        clr.w   F_DEVICE(a4)
        clr.l   F_AT(a4)
        clr.l   F_CLUSTER(a4)               | and F_INDEX
        clr.l   F_CHANGED(a4)               | and F_STAMPED
        clr.l   F_DRIVE(a4)
        move.w  #1,F_USERS(a4)
        tst.w   d0
        rts

| long Fopen(const char *path, int mode)    0 read, 1 write, 2 both
fopen:  movem.l d3-d6/a3-a5,-(sp)
        move.w  4(a0),d1
        move.l  (a0),a1
        bsr     file_open
        movem.l (sp)+,d3-d6/a3-a5
        rts

| a1 = path, d1 = mode -> d0 = handle, a4 = file; or an error (flags set)
| changes d1-d6/a0-a3/a5
file_open:
        lea     devices(pc),a0              | CON: AUX: PRN:
        moveq   #-1,d0
1:      movem.l d1/a0-a1,-(sp)
        moveq   #4-1,d2
2:      move.b  (a1)+,d1
        cmpi.b  #'a',d1
        blo     21f
        andi.b  #0xDF,d1
21:     cmp.b   (a0)+,d1
        bne     3f
        dbra    d2,2b
        lea     12(sp),sp
        move.w  d0,d3
        bsr     new_file
        bmi     9f
        move.w  d3,F_DEVICE(a4)
        rts
3:      movem.l (sp)+,d1/a0-a1
        addq.l  #4,a0
        subq.w  #1,d0
        cmpi.w  #-4,d0
        bne     1b

        move.w  d1,-(sp)
        bsr     walk
        movem.w (sp)+,d2                    | (keeps the flags)
        bne     9f
        tst.w   d6
        bne     8f
        move.w  d2,-(sp)
        moveq   #0,d4
        moveq   #0x06,d5                    | hidden and system files too
        bsr     search
        movem.w (sp)+,d2
        bmi     9f
        bne     8f
        andi.w  #7,d2
        beq     4f
        btst    #A_READONLY,E_ATTR(a0)
        bne     7f
4:      bsr     new_file
        bmi     9f
        move.w  d2,F_MODE(a4)
        bsr     in_use
        beq     from_entry
        bsr     from_entry                  | the entry may be behind the times
        move.w  F_FIRST(a1),F_FIRST(a4)
        move.l  F_LENGTH(a1),F_LENGTH(a4)
        tst.w   d0
        rts
7:      moveq   #EACCDN,d0
        rts
8:      moveq   #EFILNF,d0
9:      rts
| File a4 is the one of entry a0.           keeps d0, changes d1
from_entry:
        move.l  a5,F_DRIVE(a4)
        move.l  entry_sector,F_ESECTOR(a4)
        move.w  entry_offset,F_EOFFSET(a4)
        LITTLE  E_CLUSTER(a0),d1
        move.w  d1,F_FIRST(a4)
        LITTLE  E_LENGTH+2(a0),d1
        swap    d1
        LITTLE  E_LENGTH(a0),d1
        move.l  d1,F_LENGTH(a4)
        LITTLE  E_TIME(a0),d1
        swap    d1
        LITTLE  E_TIME+2(a0),d1
        move.l  d1,F_TIME(a4)
        tst.w   d0
        rts
devices:
        .ascii  "CON:AUX:PRN:"

| long Fclose(int handle)
fclose: move.w  (a0),d0
        cmpi.w  #FIRST,d0
        blo     2f
        move.l  a4,-(sp)
        subi.w  #FIRST,d0
        cmpi.w  #FILES,d0
        bhs     8f
        mulu    #F_SIZE,d0
        lea     open_files,a4
        adda.w  d0,a4
        tst.l   F_OWNER(a4)
        beq     8f
        subq.w  #1,F_USERS(a4)
        bne     1f
        movem.l d3-d7/a3/a5-a6,-(sp)
        bsr     close_file
        movem.l (sp)+,d3-d7/a3/a5-a6
        move.l  (sp)+,a4
        rts
1:      moveq   #0,d0
        move.l  (sp)+,a4
        rts
8:      moveq   #EIHNDL,d0
        move.l  (sp)+,a4
        rts
2:      tst.w   d0                          | a standard one: back to what it was
        bmi     3f
        move.l  run,a1
        lea     P_STDFH(a1),a1
        move.b  standard(pc,d0.w),(a1,d0.w)
3:      moveq   #0,d0
        rts
standard:
        .byte   -1,-1,-2,-3,-1,-1

| Close file a4, writing what is left to write.  -> d0 = 0 or an error (flags set)
| changes d1-d2/a0-a2/a5
close_file:
        moveq   #0,d0
        tst.w   F_CHANGED(a4)
        beq     9f
        moveq   #E_CHNG,d0
        cmpi.w  #-1,F_FIRST(a4)
        beq     9f                          | lost already
        move.l  F_DRIVE(a4),a5
        move.w  D_NUMBER(a5),d0
        bsr     drive                       | is it still the same disk?
        bne     9f
        moveq   #E_CHNG,d0
        cmpi.w  #-1,F_FIRST(a4)
        beq     9f
        bsr     write_entry
        bsr     finish
9:      clr.l   F_OWNER(a4)
        clr.w   F_CHANGED(a4)
        tst.l   d0
        rts

| Bring the entry of file a4 up to date.    -> d0 = 0 or an error (flags set)
| changes d1-d2/a0-a1
write_entry:
        move.l  F_ESECTOR(a4),entry_sector
        move.w  F_EOFFSET(a4),entry_offset
        tst.w   F_STAMPED(a4)
        bne     1f
        bsr     clock_now
        move.l  d0,F_TIME(a4)
1:      bsr     same_entry
        bmi     9f
        bset    #5,E_ATTR(a0)               | to be archived
        LITTLE  F_FIRST(a4),d0
        move.w  d0,E_CLUSTER(a0)
        LITTLE  F_LENGTH+2(a4),d0
        move.w  d0,E_LENGTH(a0)
        LITTLE  F_LENGTH(a4),d0
        move.w  d0,E_LENGTH+2(a0)
        LITTLE  F_TIME(a4),d0
        move.w  d0,E_TIME(a0)
        LITTLE  F_TIME+2(a4),d0
        move.w  d0,E_TIME+2(a0)
        bsr     changed
        moveq   #0,d0
9:      rts

| long Fcreate(const char *path, int attributes)    0x08: the disk's label
| A file of that name is emptied.
fcreate:
        movem.l d3-d7/a3-a5,-(sp)
        moveq   #0x2F,d7
        and.w   4(a0),d7                    | d7 = attributes
        move.l  (a0),a1
        move.w  d7,-(sp)
        bsr     walk
        movem.w (sp)+,d7                    | (keeps the flags)
        bne     9f
        tst.w   d6
        bne     8f
        bsr     good_name
        bmi     9f
        move.w  d3,-(sp)
        moveq   #0,d4
        moveq   #0x16,d5
        btst    #A_LABEL,d7
        beq     1f
        moveq   #8,d5                       | any label there is
        lea     anything(pc),a3
1:      bsr     search
        movem.w (sp)+,d6                    | d6 = the folder it goes into
        lea     pattern,a3
        bmi     9f
        bne     3f

        | There is one: it loses its clusters.
        btst    #A_FOLDER,E_ATTR(a0)
        bne     8f
        btst    #A_READONLY,E_ATTR(a0)
        bne     8f
        bsr     in_use
        bne     8f
        bsr     new_file
        bmi     9f
        LITTLE  E_CLUSTER(a0),d6
        move.w  d7,d0
        ori.w   #0x20,d0
        moveq   #0,d1
        bsr     make_entry
        move.w  d6,d0
        bsr     release
        bmi     7f
        bra     5f

3:      bsr     new_file
        bmi     9f
        move.w  d6,d3
        bsr     free_entry
        bmi     7f
        move.w  d7,d0
        ori.w   #0x20,d0
        moveq   #0,d1
        bsr     make_entry
5:      bsr     same_entry
        bmi     7f
        bsr     from_entry
        move.w  #2,F_MODE(a4)
        moveq   #0,d0
7:      bsr     finish
        bmi     71f
        move.l  a4,d0                       | the handle
        subi.l  #open_files,d0
        divu    #F_SIZE,d0
        ext.l   d0
        addq.l  #FIRST,d0
        bra     9f
71:     clr.l   F_OWNER(a4)
        bra     9f
8:      moveq   #EACCDN,d0
9:      movem.l (sp)+,d3-d7/a3-a5
        rts
anything:
        .ascii  "???????????"
        .even

| long Fdelete(const char *path)            not if it is open
fdelete:
        movem.l d3-d6/a3-a5,-(sp)
        move.l  (a0),a1
        bsr     walk
        bne     9f
        tst.w   d6
        bne     7f
        bsr     good_name                   | one file, and not a pattern
        bmi     7f
        moveq   #0,d4
        moveq   #0x06,d5
        bsr     search
        bmi     9f
        bne     7f
        btst    #A_READONLY,E_ATTR(a0)
        bne     8f
        bsr     in_use
        bne     8f
        bsr     delete
        bsr     finish
        bra     9f
7:      moveq   #EFILNF,d0
        bra     9f
8:      moveq   #EACCDN,d0
9:      movem.l (sp)+,d3-d6/a3-a5
        rts

| long Frename(int unused, const char *from, const char *to)
| Files and folders may move to another folder of the same drive, but no folder into itself.
frename:
        movem.l d3-d7/a3-a6,-(sp)
        move.l  6(a0),a4                    | a4 = new path
        move.l  2(a0),a1
        bsr     walk
        bne     9f
        tst.w   d6
        bne     7f
        bsr     good_name
        bmi     7f
        move.w  d3,d7                       | d7 = folder
        moveq   #0,d4
        moveq   #0x16,d5
        bsr     search
        bmi     9f
        bne     7f
        btst    #A_READONLY,E_ATTR(a0)
        bne     8f
        lea     old_entry,a1
        moveq   #ENTRY/4-1,d0
1:      move.l  (a0)+,(a1)+
        dbra    d0,1b
        move.l  entry_sector,a6
        move.w  entry_offset,old_offset
        move.l  a5,-(sp)
        move.l  a4,a1
        bsr     walk
        movem.l (sp)+,a1
        bne     9f
        cmpa.l  a5,a1
        bne     6f
        tst.w   d6
        bne     8f
        bsr     good_name
        bmi     9f
        move.w  d3,d6                       | d6 = new folder
        moveq   #0,d4
        moveq   #0x16,d5
        bsr     search
        bmi     9f
        bne     2f
        cmpa.l  entry_sector,a6             | taken, or its own name
        bne     8f
        move.w  entry_offset,d0
        cmp.w   old_offset,d0
        bne     8f
        moveq   #0,d0
        bra     9f
2:      move.l  a6,entry_sector
        move.w  old_offset,entry_offset
        cmp.w   d6,d7
        beq     4f

        | Another folder: a new entry there with all the rest of the old one
        btst    #A_FOLDER,old_entry+E_ATTR
        bne     21f
        bsr     in_use
        bne     8f
        bra     23f
21:     LITTLE  old_entry+E_CLUSTER,d5      | d5 = the folder that moves
        move.w  d6,d3
        moveq   #64,d7
22:     tst.w   d3                          | from the new place up to the root folder:
        beq     23f                         |   it must not be on the way
        cmp.w   d3,d5
        beq     8f
        subq.w  #1,d7
        beq     8f                          | a damaged disk: it goes in circles
        moveq   #1,d4                       | ".."
        bsr     entry
        bmi     9f
        bne     8f
        LITTLE  E_CLUSTER(a0),d3
        bra     22b
23:     move.w  d6,d3
        bsr     free_entry
        bmi     5f
        lea     old_entry,a1
        move.l  a0,a2
        moveq   #ENTRY/4-1,d0
3:      move.l  (a1)+,(a2)+
        dbra    d0,3b
        bsr     put_name
        btst    #A_FOLDER,old_entry+E_ATTR
        beq     31f
        move.w  d5,d3                       | its ".." leads to the new place
        moveq   #1,d4
        bsr     entry
        bmi     5f
        bne     5f
        ror.w   #8,d6
        move.w  d6,E_CLUSTER(a0)
        bsr     changed
31:     move.l  a6,entry_sector
        move.w  old_offset,entry_offset
        bsr     same_entry
        bmi     5f
        move.b  #0xE5,(a0)
        bsr     changed
        moveq   #0,d0
        bra     5f

4:      bsr     same_entry
        bmi     5f
        bsr     put_name
        moveq   #0,d0
5:      bsr     finish
        bra     9f
6:      moveq   #ENSAME,d0
        bra     9f
7:      moveq   #EFILNF,d0
        bra     9f
8:      moveq   #EACCDN,d0
9:      movem.l (sp)+,d3-d7/a3-a6
        rts
| The name at a3 into entry a0              changes d0-d1/a0-a1
put_name:
        move.l  a3,a1
        moveq   #11-1,d0
1:      move.b  (a1)+,(a0)+
        dbra    d0,1b
        bra     changed

| long Fdup(int standard)                   a second handle for the same thing
fdup:   movem.l d3-d4/a3-a5,-(sp)
        move.w  (a0),d0
        cmpi.w  #FIRST,d0
        bhs     8f
        move.l  run,a4
        move.b  P_STDFH(a4,d0.w),d3
        ext.w   d3
        bmi     1f
        move.w  d3,d0
        bsr     handle
        bmi     9f
        addq.w  #1,F_USERS(a4)
        moveq   #0,d0
        move.w  d3,d0
        bra     9f
1:      bsr     new_file
        bmi     9f
        move.w  d3,F_DEVICE(a4)
        bra     9f
8:      moveq   #EIHNDL,d0
9:      movem.l (sp)+,d3-d4/a3-a5
        rts

| long Fforce(int standard, int handle)     the standard one leads there from now on
fforce: move.w  (a0)+,d2
        cmpi.w  #FIRST,d2
        bhs     8f
        move.w  (a0),d0
        move.l  a4,-(sp)
        bsr     handle
        bmi     7f
        beq     11f
        move.w  d1,d0                       | a device: the handle may be closed later
        bra     1f
11:     move.w  (a0),d0
        cmpi.w  #FIRST,d0
        bhs     1f
        move.l  run,a4
        move.b  P_STDFH(a4,d0.w),d0
1:      move.l  run,a4
        move.b  d0,P_STDFH(a4,d2.w)
        moveq   #0,d0
7:      move.l  (sp)+,a4
        rts
8:      moveq   #EIHNDL,d0
        rts

| long Fseek(long offset, int handle, int from)    0 start, 1 here, 2 end
fseek:  move.l  a4,-(sp)
        move.w  4(a0),d0
        bsr     handle
        bmi     9f
        bne     7f
        move.l  (a0),d0
        move.w  6(a0),d1
        beq     2f
        subq.w  #1,d1
        bne     1f
        add.l   F_AT(a4),d0
        bra     2f
1:      subq.w  #1,d1
        bne     8f
        add.l   F_LENGTH(a4),d0
2:      cmp.l   F_LENGTH(a4),d0             | also catches negative ones
        bhi     3f
        move.l  d0,F_AT(a4)
        bra     9f
3:      moveq   #ERANGE,d0
        bra     9f
7:      moveq   #0,d0                       | the console has no places
        bra     9f
8:      moveq   #EINVFN,d0
9:      move.l  (sp)+,a4
        rts

| long Fdatime(int time[2], int handle, int set)
fdatime:
        movem.l a3-a5,-(sp)
        move.l  a0,a3
        move.w  4(a3),d0
        bsr     handle
        bmi     9f
        bne     8f
        move.l  (a3),a1
        tst.w   6(a3)
        bne     1f
        move.l  F_TIME(a4),(a1)
        moveq   #0,d0
        bra     9f
1:      move.l  (a1),F_TIME(a4)             | written when the file is closed
        move.w  #1,F_STAMPED(a4)
        move.w  #1,F_CHANGED(a4)
        moveq   #0,d0
        bra     9f
8:      moveq   #EINVFN,d0
9:      movem.l (sp)+,a3-a5
        rts

| long Fattrib(const char *path, int set, int attributes)   -> the attributes
| Those of a folder are only changed if they include the bit for folders: $12 hides it.
fattrib:
        movem.l d3-d7/a3-a5,-(sp)
        movem.w 4(a0),d3/d7
        move.w  d3,-(sp)
        move.l  (a0),a1
        bsr     walk
        bne     7f
        tst.w   d6
        bne     6f
        moveq   #0,d4
        moveq   #0x16,d5
        bsr     search
        bmi     7f
        bne     6f
        moveq   #0,d0
        move.b  E_ATTR(a0),d0
        tst.w   (sp)
        beq     7f
        btst    #A_FOLDER,d0
        beq     1f
        btst    #A_FOLDER,d7                | a folder stays one, and has to be meant
        beq     5f
        moveq   #0,d0
        move.b  d7,d0
        andi.b  #0x36,d0                    | hidden or not, but never read only
        bra     2f
1:      moveq   #0,d0
        move.b  d7,d0
        andi.b  #0x27,d0
2:
        move.b  d0,E_ATTR(a0)
        move.l  d0,d7
        bsr     changed
        move.l  d7,d0
        bsr     finish
        bra     7f
5:      moveq   #EACCDN,d0
        bra     7f
6:      moveq   #EFILNF,d0
7:      addq.l  #2,sp
        movem.l (sp)+,d3-d7/a3-a5
        rts

| long Fread(int handle, long count, void *buffer)
fread:  movem.l d3-d7/a3-a6,-(sp)
        move.w  (a0),d0
        move.l  2(a0),d7
        move.l  6(a0),a3
        bsr     handle
        bmi     9f
        bne     1f
        bsr     file_read
        bra     9f
        | The console: a line, or as much as there is room for
1:      cmpi.w  #-1,d1
        bne     8f
        moveq   #0,d6
2:      cmp.l   d7,d6
        bhs     3f
        bsr     cconin
        move.b  d0,(a3)+
        addq.l  #1,d6
        cmpi.b  #13,d0
        bne     2b
3:      move.l  d6,d0
        bra     9f
8:      moveq   #0,d0
9:      movem.l (sp)+,d3-d7/a3-a6
        rts

| long Fwrite(int handle, long count, const void *buffer)
| -> bytes written, fewer than asked for if the disk is full
fwrite: movem.l d3-d7/a3-a6,-(sp)
        move.w  (a0),d0
        move.l  2(a0),d7
        move.l  6(a0),a3
        bsr     handle
        bmi     9f
        beq     3f
        move.l  d7,d3
1:      tst.l   d3
        beq     2f
        moveq   #0,d0
        move.b  (a3)+,d0
        cmpi.w  #-1,d1
        bne     11f
        move.w  d1,-(sp)
        bsr     putchar
        move.w  (sp)+,d1
11:     subq.l  #1,d3
        bra     1b
2:      move.l  d7,d0
        bra     9f
3:      moveq   #EACCDN,d0
        tst.w   F_MODE(a4)                  | opened for reading only
        beq     9f
        bsr     file_write
        bsr     check_disk
9:      movem.l (sp)+,d3-d7/a3-a6
        rts

| Write d7 bytes from a3 to file a4.  -> d0 = bytes written, or an error (flags set)
| changes d1-d7/a0-a3/a5
file_write:
        move.l  F_DRIVE(a4),a5
        move.w  D_NUMBER(a5),d0
        bsr     drive                       | is it still the same disk?
        bne     9f
        moveq   #E_CHNG,d0
        cmpi.w  #-1,F_FIRST(a4)
        beq     9f
        moveq   #0,d0
        tst.l   d7
        ble     9f
        move.l  a3,-(sp)
        move.w  #1,F_CHANGED(a4)
        clr.w   F_STAMPED(a4)
        move.w  #1,extending

1:      bsr     locate
        bmi     6f
        bne     5f                          | the disk is full

        | Whole sectors go straight there if they are many, as in file_read.
        tst.w   d4
        bne     2f
        move.l  cache_bytes,d0
        lsr.l   #1,d0
        cmp.l   d0,d7
        blo     2f
        move.w  a3,d0
        btst    #0,d0
        bne     2f
        move.l  d7,d0
        moveq   #9,d1
        lsr.l   d1,d0
        beq     2f
        cmp.l   d6,d0
        bls     11f
        move.l  d6,d0
11:     move.w  d0,d6
        move.l  d5,d1
        move.w  d0,d2
        move.w  D_NUMBER(a5),d0
        bsr     cache_drop
        move.l  a5,changed_drive
        move.w  d6,d0
        move.l  d5,d1
        move.w  D_NUMBER(a5),d2
        move.l  a3,a0
        bsr     disk_write
        bne     6f
        moveq   #0,d0
        move.w  d6,d0
        moveq   #9,d1
        lsl.l   d1,d0
        adda.l  d0,a3
        bsr     moved_on
        bne     1b
        bra     5f

        | Else through the cache, one sector after the other.  What it held is
        | needed only if some of it stays.
2:      moveq   #0,d3
        move.w  #512,d3
        sub.w   d4,d3
        cmp.l   d7,d3
        bls     21f
        move.l  d7,d3                       | d3 = bytes for this sector
21:     move.w  D_NUMBER(a5),d0
        move.l  d5,d1
        tst.w   d4
        bne     22f
        cmpi.w  #512,d3
        beq     23f
        move.l  F_AT(a4),d2
        add.l   d3,d2
        cmp.l   F_LENGTH(a4),d2
        bhs     23f
22:     bsr     sector
        bmi     6f
        bra     3f
23:     bsr     cache_new
        bne     6f
        cmpi.w  #512,d3
        beq     3f
        bsr     blank                       | no old secrets behind the end
3:      adda.w  d4,a0
        move.l  a3,a1
        move.l  a0,a3
        move.l  a1,a0
        move.l  d3,d0
        move.l  a0,-(sp)
        bsr     copy
        move.l  (sp)+,a3
        adda.l  d3,a3
        bsr     changed
        move.w  d4,d0
        add.w   d3,d0
        cmpi.w  #512,d0
        bne     4f
        bsr     cache_push
        bne     6f
4:      move.l  d3,d0
        bsr     moved_on
        beq     5f
        moveq   #0,d4
        addq.l  #1,d5
        subq.l  #1,d6
        bne     2b
        bra     1b

5:      clr.w   extending
        bsr     tell_others
        move.l  a3,d0
        sub.l   (sp)+,d0
        rts
6:      clr.w   extending
        addq.l  #4,sp
        tst.l   d0
9:      rts

| d0 more bytes are written.                -> d7 = bytes left (flags set)
moved_on:
        add.l   F_AT(a4),d0
        move.l  d0,d1
        sub.l   F_AT(a4),d1
        move.l  d0,F_AT(a4)
        cmp.l   F_LENGTH(a4),d0
        bls     1f
        move.l  d0,F_LENGTH(a4)
1:      sub.l   d1,d7
        rts

| Others may have file a4 open too: they see its new length and beginning.
| changes d0-d1/a0
tell_others:
        lea     open_files,a0
        moveq   #FILES-1,d1
1:      tst.l   F_OWNER(a0)
        beq     2f
        cmpa.l  F_DRIVE(a0),a5
        bne     2f
        cmpi.w  #-1,F_FIRST(a0)
        beq     2f
        move.l  F_ESECTOR(a0),d0
        cmp.l   F_ESECTOR(a4),d0
        bne     2f
        move.w  F_EOFFSET(a0),d0
        cmp.w   F_EOFFSET(a4),d0
        bne     2f
        move.w  F_FIRST(a4),F_FIRST(a0)
        move.l  F_LENGTH(a4),F_LENGTH(a0)
2:      lea     F_SIZE(a0),a0
        dbra    d1,1b
        rts

| Where on the disk is the place F_AT of file a4, and how much of the next d7 bytes
| follows without a gap?  Adds clusters to the file if `extending` is set.
| -> d5 = sector, d4 = first byte in it, d6.l = sectors in a row
|    d0 = 0; 1 if the file has no cluster there; or an error (flags set)
| changes d1-d3/a0-a1
locate: | The cluster that F_AT is in, from the one before if possible
        move.l  F_AT(a4),d0
        moveq   #9,d1
        lsr.l   d1,d0
        divu    D_CLUSTER(a5),d0
        move.w  d0,d5                       | d5 = which cluster of the file
        swap    d0
        move.w  d0,d4                       | d4 = sector in it
        move.w  F_CLUSTER(a4),d0
        move.w  F_INDEX(a4),d6
        tst.w   d0
        beq     1f
        cmp.w   d6,d5
        bhs     3f
1:      moveq   #0,d6
        moveq   #0,d0
        move.w  F_FIRST(a4),d0
        bne     3f
        tst.w   extending
        beq     8f
        moveq   #0,d1                       | an empty file
        bsr     allocate
        bmi     9f
        beq     8f
        move.w  d0,F_FIRST(a4)
3:      cmp.w   d6,d5
        beq     4f
        bsr     following
        bmi     9f
        beq     8f
        addq.w  #1,d6
        bra     3b
4:      move.w  d0,F_CLUSTER(a4)
        move.w  d6,F_INDEX(a4)
        move.w  d0,d3                       | d3 = last cluster looked at
        bsr     first_sector
        moveq   #0,d5
        move.w  d4,d5
        add.l   d1,d5

        | How many sectors follow without a gap, as far as they are wanted?
        moveq   #0,d6
        move.w  D_CLUSTER(a5),d6
        sub.w   d4,d6
        move.l  F_AT(a4),d4
        andi.l  #511,d4
        move.l  d7,d2
        add.l   d4,d2
        addi.l  #511,d2
        moveq   #9,d1
        lsr.l   d1,d2                       | sectors wanted
        move.l  d2,-(sp)
5:      cmp.l   (sp),d6
        bhs     6f
        cmpi.w  #0x7000,d6
        bhs     6f
        move.w  d3,d0
        bsr     following
        bmi     7f
        addq.w  #1,d3
        cmp.w   d0,d3
        bne     6f
        moveq   #0,d0
        move.w  D_CLUSTER(a5),d0
        add.l   d0,d6
        bra     5b
6:      moveq   #0,d0
7:      addq.l  #4,sp
        tst.l   d0
        rts
8:      moveq   #1,d0
9:      rts

| The cluster behind d0.w, as next_cluster, but a new one at the end if `extending`
following:
        move.w  d0,-(sp)
        bsr     next_cluster
        bmi     1f
        bne     1f
        tst.w   extending
        beq     1f
        move.w  (sp),d1
        bsr     allocate
1:      addq.l  #2,sp
        tst.l   d0
        rts

| Read d7 bytes from file a4 to a3.  -> d0 = bytes read, or an error
| changes d1-d6/a0-a2/a5
file_read:
        move.l  F_LENGTH(a4),d0
        sub.l   F_AT(a4),d0
        bcc     11f
        moveq   #0,d0
11:     cmp.l   d7,d0
        bhs     1f
        move.l  d0,d7                       | no further than its end
1:      move.l  d7,-(sp)
        move.l  F_DRIVE(a4),a5
        tst.l   d7
        beq     done
        move.w  D_NUMBER(a5),d0
        bsr     drive                       | is it still the same disk?
        bne     failed
        cmpi.w  #-1,F_FIRST(a4)
        beq     swapped

piece:  bsr     locate
        bmi     failed
        bne     damaged

        | From the cache, unless it is not there and there is too much of it to
        | be worth keeping.
        move.w  D_NUMBER(a5),d0
        move.l  d5,d1
        bsr     cache_has
        bne     8f
        move.l  cache_bytes,d0
        lsr.l   #1,d0
        cmp.l   d0,d7
        blo     8f
        tst.w   d4
        bne     8f
        move.w  a3,d0
        btst    #0,d0
        bne     8f
        move.l  d7,d0                       | whole sectors straight to the program
        moveq   #9,d1
        lsr.l   d1,d0
        cmp.l   d6,d0
        bls     7f
        move.l  d6,d0
7:      move.w  d0,d6
        move.l  d5,d1
        move.w  D_NUMBER(a5),d2
        move.l  a3,a0
        bsr     disk_read
        bne     failed
        moveq   #0,d0
        move.w  d6,d0
        moveq   #9,d1
        lsl.l   d1,d0
        adda.l  d0,a3
        bra     advance

8:      move.l  d5,d1
        bsr     sector
        bmi     failed
        cmp.w   d6,d2                       | the shorter of both rows
        bls     81f
        move.w  d6,d2
81:     moveq   #0,d0
        move.w  d2,d0
        moveq   #9,d1
        lsl.l   d1,d0
        sub.l   d4,d0
        cmp.l   d7,d0
        bls     82f
        move.l  d7,d0
82:     adda.l  d4,a0
        move.l  d0,d6
        bsr     copy
        move.l  d6,d0
advance:
        add.l   d0,F_AT(a4)
        sub.l   d0,d7
        bne     piece
done:   move.l  (sp)+,d0
        rts
damaged:
        moveq   #EIHNDL,d0
        bra     failed
swapped:
        moveq   #E_CHNG,d0
failed: addq.l  #4,sp
        tst.l   d0
        rts

| d0.l bytes from a0 to a3, which moves on.   changes d0-d2/a0-a1
| The Blitter copies all but short pieces, also between an odd and an even
| address: it shifts by a byte on the way.  It wants an even place to write to.
copy:   cmpi.l  #96,d0
        blo     4f
        move.w  a3,d1
        btst    #0,d1
        beq     1f
        move.b  (a0)+,(a3)+
        subq.l  #1,d0
1:      move.l  d0,-(sp)
        bclr    #0,d0
        move.l  d0,-(sp)
        move.l  a3,-(sp)
        move.l  a0,-(sp)
        move.w  a0,d1
        btst    #0,d1
        bne     2f
        bsr     mem_copy
        bra     3f
2:      bsr     mem_copy_odd
3:      movem.l (sp)+,a0/a3
        move.l  (sp)+,d0
        adda.l  d0,a0
        adda.l  d0,a3
        move.l  (sp)+,d0
        andi.w  #1,d0                       | an odd one at the end
4:      subq.w  #1,d0
        bmi     6f
5:      move.b  (a0)+,(a3)+
        dbra    d0,5b
6:      rts

        .lcomm  drives,DRIVES*D_SIZE
        .lcomm  open_files,FILES*F_SIZE
        .comm   pattern,12                  | the last name looked for
        .lcomm  path,128
        .set    path_end,path+126
        .lcomm  last_raw,2
        .lcomm  entry_sector,4              | of the entry looked at last
        .lcomm  entry_offset,2
        .lcomm  old_offset,2
        .lcomm  old_entry,ENTRY
        .lcomm  changed_drive,4             | has sectors in the cache to be written
        .lcomm  extending,2
