| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - files: folders, paths, reading, and the GEMDOS calls for them
|
| Written from the published descriptions of the FAT format and of GEMDOS.
|
| Inside: a5 = the drive, d3 = first cluster of a folder (0 = the root folder),
| d4 = number of an entry in it.  Routines return d0 = 0 or a negative error.

        .include "src/hw.inc"
        .text
        .globl  files_init,files_end
        .globl  dsetdrv,dgetdrv,fsetdta,fgetdta,dfree,dsetpath,dgetpath,fopen,fclose,fread
        .globl  fwrite,fseek,fattrib,fdup,fforce,fsfirst,fsnext,fdatime
        .globl  file_open,file_read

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
        .equ    ENMFIL,     -49
        .equ    ERANGE,     -64

        | A drive
        .equ    D_READY,    0               | the rest is valid
        .equ    D_NUMBER,   2
        .equ    D_FAT,      4               | first sector of the FAT to read
        .equ    D_ROOT,     6               | first sector of the root folder
        .equ    D_ENTRIES,  8               | entries in the root folder
        .equ    D_DATA,     10              | first sector of cluster 2
        .equ    D_CLUSTER,  12              | sectors in a cluster
        .equ    D_CLUSTERS, 14              | on the disk
        .equ    D_WIDE,     16              | 16-bit FAT
        .equ    D_SECTORS,  18              | on the disk
        .equ    D_SUM,      20              | of the first two sectors, to know it again
        .equ    D_SIZE,     24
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
        .equ    F_SIZE,     32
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
        rts

| Close all files of the program d0.        changes d1/a0
files_end:
        lea     open_files,a0
        moveq   #FILES-1,d1
1:      cmp.l   F_OWNER(a0),d0
        bne.s   2f
        clr.l   F_OWNER(a0)
2:      lea     F_SIZE(a0),a0
        dbra    d1,1b
        rts

| Little-endian word at \from -> \reg.w
        .macro  LITTLE from,reg
        move.w  \from,\reg
        ror.w   #8,\reg
        .endm

| ------------------------------------------------------------------ drives ---

| d0.w = drive -> a5 = the drive, ready to use, d0 = 0 or an error (flags set)
| changes d1-d2/a0-a2
drive:  cmpi.w  #DRIVES,d0
        bhs     8f
        move.l  _drvbits.w,d1
        btst    d0,d1
        beq     8f
        move.w  d0,d1
        mulu    #D_SIZE,d1
        lea     drives,a5
        adda.w  d1,a5
        move.w  d0,D_NUMBER(a5)
        tst.w   D_READY(a5)
        beq     mount
        move.w  d0,-(sp)
        move.l  hdv_mediach.w,a0
        jsr     (a0)
        addq.l  #2,sp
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
sum:    lea     disk_buffer,a0
        moveq   #2,d0
        moveq   #0,d1
        move.w  D_NUMBER(a5),d2
        bsr     disk_read_quietly
        bne     2f
        lea     disk_buffer,a0
        move.w  #1024/4-1,d1
1:      rol.l   #1,d0
        add.l   (a0)+,d0
        dbra    d1,1b
        moveq   #0,d1
        rts
2:      move.l  d0,d1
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
        cmpi.w  #512,(a0)
        bne     8f
        move.w  2(a0),D_CLUSTER(a5)
        move.w  6(a0),d0                    | sectors of the root folder
        move.w  12(a0),d1
        move.w  d1,D_DATA(a5)
        sub.w   d0,d1
        move.w  d1,D_ROOT(a5)
        lsl.w   #4,d0
        move.w  d0,D_ENTRIES(a5)
        move.w  10(a0),d1                   | last FAT
        move.w  16(a0),d0
        btst    #1,d0
        bne     4f
        sub.w   8(a0),d1                    | the first of two
4:      move.w  d1,D_FAT(a5)
        andi.w  #1,d0
        move.w  d0,D_WIDE(a5)
        move.w  14(a0),d0
        move.w  d0,D_CLUSTERS(a5)
        mulu    D_CLUSTER(a5),d0
        add.w   D_DATA(a5),d0
        move.w  d0,D_SECTORS(a5)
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
        move.w  D_NUMBER(a5),d0
        bsr     cache_forget
        lea     open_files,a0               | files on it are gone
        moveq   #FILES-1,d1
1:      cmpa.l  F_DRIVE(a0),a5
        bne     2f
        move.w  #-1,F_FIRST(a0)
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

| Sector d1.w of drive a5 -> a0 = data, d2 = sectors in a row   (d0, flags: error)
sector: move.w  D_NUMBER(a5),d0
        move.w  D_SECTORS(a5),d2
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
3:      move.w  d3,d1                       | byte d3.w of the FAT -> d0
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

| d0.w = cluster -> d1.w = its first sector
first_sector:
        move.w  d0,d1
        subq.w  #2,d1
        mulu    D_CLUSTER(a5),d1
        add.w   D_DATA(a5),d1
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
3:      move.w  d4,d0
        lsr.w   #4,d0
        add.w   d0,d1
        bsr     sector
        bmi     9f
        moveq   #15,d1
        and.w   d4,d1
        lsl.w   #5,d1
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
        moveq   #0,d4
        move.w  #2,d3
        move.w  D_CLUSTERS(a5),-(sp)
1:      tst.w   (sp)
        beq     3f
        bsr     raw_entry
        bmi     8f
        bne     2f
        addq.l  #1,d4
2:      addq.w  #1,d3
        subq.w  #1,(sp)
        bra     1b
3:      addq.l  #2,sp
        move.l  d4,(a4)+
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
        lsl.w   #5,d0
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
        move.l  a5,F_DRIVE(a4)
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
7:      moveq   #EACCDN,d0
        rts
8:      moveq   #EFILNF,d0
9:      rts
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
        lsl.w   #5,d0
        lea     open_files,a4
        adda.w  d0,a4
        tst.l   F_OWNER(a4)
        beq     8f
        subq.w  #1,F_USERS(a4)
        bne     1f
        clr.l   F_OWNER(a4)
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

| long Fdatime(int time[2], int handle, int set)     only asking, so far
fdatime:
        move.l  a4,-(sp)
        move.w  4(a0),d0
        bsr     handle
        bmi     9f
        bne     8f
        tst.w   6(a0)
        bne     8f
        move.l  (a0),a1
        move.l  F_TIME(a4),(a1)
        moveq   #0,d0
        bra     9f
8:      moveq   #EINVFN,d0
9:      move.l  (sp)+,a4
        rts

| long Fattrib(const char *path, int set, int attributes)   only asking, so far
fattrib:
        movem.l d3-d6/a3-a5,-(sp)
        moveq   #EINVFN,d0
        tst.w   4(a0)
        bne     9f
        move.l  (a0),a1
        bsr     walk
        bne     9f
        tst.w   d6
        bne     8f
        moveq   #0,d4
        moveq   #0x16,d5
        bsr     search
        bmi     9f
        bne     8f
        moveq   #0,d0
        move.b  E_ATTR(a0),d0
        bra     9f
8:      moveq   #EFILNF,d0
9:      movem.l (sp)+,d3-d6/a3-a5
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

| long Fwrite(int handle, long count, const void *buffer)    only the console so far
fwrite: movem.l d3/d7/a3-a4,-(sp)
        move.w  (a0),d0
        move.l  2(a0),d7
        move.l  6(a0),a3
        bsr     handle
        bmi     9f
        beq     8f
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
8:      moveq   #EACCDN,d0
9:      movem.l (sp)+,d3/d7/a3-a4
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
        beq     changed

piece:  | The cluster that F_AT is in, from the one before if possible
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
        beq     2f
        cmp.w   d6,d5
        bhs     3f
2:      move.w  F_FIRST(a4),d0
        moveq   #0,d6
3:      cmp.w   d6,d5
        beq     4f
        bsr     next_cluster
        bmi     failed
        beq     damaged
        addq.w  #1,d6
        bra     3b
4:      tst.w   d0
        beq     damaged
        move.w  d0,F_CLUSTER(a4)
        move.w  d6,F_INDEX(a4)
        move.w  d0,d3                       | d3 = last cluster looked at
        bsr     first_sector
        add.w   d4,d1
        move.w  d1,d5                       | d5 = sector on the disk

        | How many sectors follow without a gap, as far as they are wanted?
        moveq   #0,d6
        move.w  D_CLUSTER(a5),d6
        sub.w   d4,d6                       | d6 = sectors in a row
        move.l  F_AT(a4),d4
        andi.l  #511,d4                     | d4 = first byte in the sector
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
        bsr     next_cluster
        bmi     51f
        addq.w  #1,d3
        cmp.w   d0,d3
        bne     6f
        moveq   #0,d0
        move.w  D_CLUSTER(a5),d0
        add.l   d0,d6
        bra     5b
51:     addq.l  #4,sp
        bra     failed
6:      addq.l  #4,sp

        | From the cache, unless it is not there and there is too much of it to
        | be worth keeping.
        move.w  D_NUMBER(a5),d0
        move.w  d5,d1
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
        move.w  d5,d1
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

8:      move.w  d5,d1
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
changed:
        moveq   #E_CHNG,d0
failed: addq.l  #4,sp
        tst.l   d0
        rts

| d0.l bytes from a0 to a3, which moves on.   changes d0-d2/a0-a1
copy:   move.w  a0,d1
        move.w  a3,d2
        or.w    d2,d1
        btst    #0,d1
        bne     2f
        cmpi.l  #64,d0
        blo     2f
        move.l  d0,-(sp)
        bclr    #0,d0
        move.l  d0,-(sp)
        move.l  a3,-(sp)
        move.l  a0,-(sp)
        bsr     mem_copy
        movem.l (sp)+,a0/a3
        move.l  (sp)+,d0
        adda.l  d0,a0
        adda.l  d0,a3
        move.l  (sp)+,d0
        andi.l  #1,d0                       | an odd one at the end
2:      tst.l   d0
        beq     4f
3:      move.b  (a0)+,(a3)+
        subq.l  #1,d0
        bne     3b
4:      rts

        .lcomm  drives,DRIVES*D_SIZE
        .lcomm  open_files,FILES*F_SIZE
        .lcomm  pattern,12
        .lcomm  path,128
        .set    path_end,path+126
        .lcomm  last_raw,2
