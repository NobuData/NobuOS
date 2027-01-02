| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - memory: Malloc, Mfree, Mshrink, and block clears and copies
|
| The records of the blocks live in the system's own memory, as TOS keeps them,
| so a program that writes past its memory cannot damage them.  A block's owner
| is the base page of a program; 0 is free, 1 stays for good (Ptermres).
|
| Nothing here has to look at every block, except when a program ends:
|   - all blocks form a list in address order.  They cover _membot to _memtop
|     without a gap, so the neighbours in the list are those in memory, and a
|     freed block can join them at once.  No two free blocks are neighbours.
|   - free blocks form a second list.  Malloc takes the first one that fits.
|   - blocks in use are in a small hash table, for Mfree to find an address.
| Both lists are rings with a dummy block that saves testing for the ends.
|
| Inside, routines take blocks in a1 and may change d0-d2/a1-a2 but keep a0.

        .include "src/hw.inc"
        .text
        .globl  mem_init,malloc,mfree,mshrink
        .globl  mem_alloc,mem_largest,mem_free,mem_release,mem_keep,mem_give,mem_resize
        .globl  mem_clear,mem_copy,mem_copy_odd

        .equ    BLOCKS,     256         | the most there can be
        .equ    NEXT,       0
        .equ    PREV,       4
        .equ    START,      8
        .equ    LENGTH,     12
        .equ    OWNER,      16
        .equ    LINK,       20          | free: next free one; in use: next in bucket
        .equ    BACK,       24          | free: previous free one
        .equ    BLOCK_SIZE, 28
        .equ    GRAIN,      4           | sizes are rounded up to this

        .equ    ENSMEM,     -39
        .equ    EIMBA,      -40
        .equ    EGSBF,      -67

| d0 = address -> d2 = offset of its bucket
        .macro  BUCKET
        move.w  d0,d2
        lsr.w   #8,d2
        eor.b   d0,d2
        andi.w  #0xFC,d2
        .endm
| Take a block out of the free list.  uses d2/a2
        .macro  FILL_HOLE block
        move.l  BACK(\block),a2
        move.l  LINK(\block),d2
        move.l  d2,LINK(a2)
        exg     d2,a2
        move.l  d2,BACK(a2)
        .endm
| Take a block out of the list of blocks; its record becomes spare.  uses d2/a2
        .macro  FORGET block
        move.l  PREV(\block),a2
        move.l  NEXT(\block),d2
        move.l  d2,NEXT(a2)
        exg     d2,a2
        move.l  d2,PREV(a2)
        move.l  spare,(\block)
        move.l  \block,spare
        .endm

| void mem_init(void)
mem_init:
        lea     buckets,a0
        moveq   #64-1,d0
1:      clr.l   (a0)+
        dbra    d0,1b
        clr.l   spare
        lea     records,a0
        move.w  #BLOCKS-1,d0
2:      move.l  spare,(a0)
        move.l  a0,spare
        lea     BLOCK_SIZE(a0),a0
        dbra    d0,2b

        lea     records,a0              | the last one linked is taken first
        adda.w  #(BLOCKS-1)*BLOCK_SIZE,a0
        move.l  (a0),spare
        lea     blocks,a1
        move.l  a0,NEXT(a1)
        move.l  a0,PREV(a1)
        moveq   #1,d0
        move.l  d0,OWNER(a1)            | never joined, never freed
        move.l  a1,NEXT(a0)
        move.l  a1,PREV(a0)
        lea     holes,a1
        move.l  a0,LINK(a1)
        move.l  a0,BACK(a1)
        moveq   #-1,d0
        move.l  d0,LENGTH(a1)           | everything fits: ends the search
        move.l  a1,LINK(a0)
        move.l  a1,BACK(a0)
        clr.l   OWNER(a0)
        move.l  _membot.w,d0
        move.l  d0,START(a0)
        move.l  _memtop.w,d1
        sub.l   d0,d1
        move.l  d1,LENGTH(a0)
        rts

| long Malloc(long size)                    -1 asks for the largest free block
malloc: move.l  (a0),d0
        moveq   #-1,d1
        cmp.l   d1,d0
        beq     mem_largest
        move.l  run,d1

| d0 = size, d1 = owner -> d0 = address, or 0
mem_alloc:
        addq.l  #GRAIN-1,d0
        bcs     8f
        andi.b  #-GRAIN,d0
        tst.l   d0
        beq     8f
        lea     holes,a1
1:      move.l  LINK(a1),a1
        cmp.l   LENGTH(a1),d0
        bhi     1b
        beq     3f
        cmpa.l  #holes,a1
        beq     8f

        | Cut it from the start of the hole, which stays where it is.
        move.l  spare,d2
        beq     8f
        move.l  d2,a2
        move.l  (a2),spare
        move.l  d0,LENGTH(a2)
        sub.l   d0,LENGTH(a1)
        move.l  START(a1),d2
        move.l  d2,START(a2)
        add.l   d0,START(a1)
        move.l  d2,d0                   | the address
        move.l  a1,NEXT(a2)
        move.l  PREV(a1),d2
        move.l  d2,PREV(a2)
        move.l  a2,PREV(a1)
        move.l  d2,a1
        move.l  a2,NEXT(a1)
        move.l  a2,a1
        bra     4f
3:      FILL_HOLE a1                    | fits exactly
        move.l  START(a1),d0

4:      move.l  d1,OWNER(a1)
        BUCKET
        lea     buckets,a2
        adda.w  d2,a2
        move.l  (a2),LINK(a1)
        move.l  a1,(a2)
        rts
8:      moveq   #0,d0
        rts

| -> d0 = bytes in the largest free block
mem_largest:
        moveq   #0,d0
        lea     holes,a2
        move.l  LINK(a2),a1
1:      cmpa.l  a2,a1
        beq     3f
        cmp.l   LENGTH(a1),d0
        bhs     2f
        move.l  LENGTH(a1),d0
2:      move.l  LINK(a1),a1
        bra     1b
3:      rts

| d0 = address -> a1 = its block, a2 = the record or bucket that links to it;
| eq if there is none in use
        .macro  FIND none
        BUCKET
        lea     buckets-LINK,a2
        adda.w  d2,a2
        bra     2f
1:      move.l  a1,a2
2:      move.l  LINK(a2),d2
        beq     \none
        move.l  d2,a1
        cmp.l   START(a1),d0
        bne     1b
        .endm

| long Mfree(void *block)
mfree:  move.l  (a0),d0
| d0 = address -> d0 = 0 or an error, a1 = the free block it is now part of
mem_free:
        FIND    bad
        move.l  LINK(a1),LINK(a2)
        clr.l   OWNER(a1)

        move.l  PREV(a1),a2
        tst.l   OWNER(a2)
        bne     1f
        move.l  LENGTH(a1),d0           | joins the free block before it
        add.l   d0,LENGTH(a2)
        move.l  a2,d1
        FORGET  a1
        move.l  d1,a1
        bra     2f
1:      bsr     new_hole
2:      move.l  NEXT(a1),a2
        tst.l   OWNER(a2)
        bne     3f
        move.l  LENGTH(a2),d0           | so does the free block after it
        add.l   d0,LENGTH(a1)
        move.l  a1,d1
        move.l  a2,a1
        FILL_HOLE a1
        FORGET  a1
        move.l  d1,a1
3:      moveq   #0,d0
        rts
bad:    moveq   #EIMBA,d0
        rts

| Put block a1 at the front of the free list.   uses d2/a2
new_hole:
        lea     holes,a2
        move.l  a2,BACK(a1)
        move.l  LINK(a2),d2
        move.l  d2,LINK(a1)
        move.l  a1,LINK(a2)
        move.l  d2,a2
        move.l  a1,BACK(a2)
        rts

| long Mshrink(int zero, void *block, long size)
mshrink:
        addq.l  #2,a0
        move.l  (a0)+,d0
        move.l  (a0),d1
| d0 = address, d1 = new size -> d0 = 0 or an error
mem_resize:
        FIND    bad
        cmp.l   LENGTH(a1),d1
        bhi     7f
        addq.l  #GRAIN-1,d1
        andi.b  #-GRAIN,d1
        tst.l   d1
        beq     mem_free                | nothing left of it
        add.l   d1,d0                   | d0 = where the rest starts
        sub.l   LENGTH(a1),d1
        beq     3f
        neg.l   d1                      | d1 = its size
        move.l  NEXT(a1),a2
        tst.l   OWNER(a2)
        bne     1f
        sub.l   d1,LENGTH(a1)
        add.l   d1,LENGTH(a2)           | the free block after it grows
        move.l  d0,START(a2)
        bra     3f
1:      move.l  spare,d2
        beq     8f
        sub.l   d1,LENGTH(a1)
        move.l  d2,a2
        move.l  (a2),spare
        move.l  d0,START(a2)
        move.l  d1,LENGTH(a2)
        clr.l   OWNER(a2)
        move.l  a1,PREV(a2)
        move.l  NEXT(a1),d2
        move.l  d2,NEXT(a2)
        move.l  a2,NEXT(a1)
        move.l  a2,a1
        move.l  d2,a2
        move.l  a1,PREV(a2)
        bsr     new_hole
3:      moveq   #0,d0
        rts
7:      moveq   #EGSBF,d0
        rts
8:      moveq   #ENSMEM,d0
        rts

| ------------------------------------------------ for programs that end ---

| Free everything d0 owns.
mem_release:
        move.l  d3,-(sp)
        move.l  d0,d3
        lea     blocks,a1
1:      move.l  NEXT(a1),a1
        cmp.l   OWNER(a1),d3
        bne     2f
        move.l  START(a1),d0
        bsr     mem_free                | goes on from the block it became
2:      cmpa.l  #blocks,a1
        bne     1b
        move.l  (sp)+,d3
        rts

| Keep everything d0 owns for good.
mem_keep:
        moveq   #1,d1
        lea     blocks,a1
1:      move.l  NEXT(a1),a1
        cmp.l   OWNER(a1),d0
        bne     2f
        move.l  d1,OWNER(a1)
2:      cmpa.l  #blocks,a1
        bne     1b
        rts

| Give the block at d0 to d1.
mem_give:
        FIND    9f
        move.l  d1,OWNER(a1)
9:      rts

| -------------------------------------------------------- clear and copy ---
| The Blitter writes a word every 4 cycles and copies one every 8, without
| fetching instructions in between.  It works in slices of well under a
| millisecond so that interrupts are served on time.

        .equ    BLT,    0xFFFF8A00
        .equ    WORDS,  1024                | in a slice

| void mem_clear(void *to, long bytes)      both even
mem_clear:
        move.l  4(sp),a0
        move.l  8(sp),d1
        lea     BLT+0x20.w,a1
        moveq   #0,d0                       | HOP ones, OP 0: write zeros; no shift
        bra     1f

| void mem_copy_odd(const void *from, void *to, long bytes)
| The same from an odd address to an even one.  The Blitter reads the words
| the bytes are in, one word ahead, and shifts by eight bits: a word every 8
| cycles, where the CPU needs 22 for a byte.  The word with the byte before
| `from` is read, and the one with the byte after the last.
mem_copy_odd:
        move.l  8(sp),a0
        move.l  12(sp),d1
        lea     BLT+0x20.w,a1
        move.l  #0x00020000,(a1)            | at the end of a slice the source stays
        move.l  4(sp),d0                    | on its last word: the next one begins there
        subq.l  #1,d0
        move.l  d0,4(a1)
        move.l  #0x00880203,d0              | read one ahead, shift 8; HOP source, OP source
        bra     1f

| void mem_copy(const void *from, void *to, long bytes)   from the start up
mem_copy:
        move.l  8(sp),a0
        move.l  12(sp),d1
        lea     BLT+0x20.w,a1
        move.l  #0x00020002,(a1)            | source increments
        move.l  4(sp),4(a1)
        move.l  #0x00000203,d0              | no shift; HOP source, OP source
1:      moveq   #-1,d2
        move.l  d2,8(a1)                    | masks
        move.w  d2,12(a1)
        move.l  #0x00020002,0x0E(a1)        | destination increments
        move.l  a0,0x12(a1)
        move.w  d0,0x1A(a1)
        swap    d0
        move.b  d0,0x1D(a1)
        lsr.l   #1,d1                       | words
        beq     4f
        move.w  d1,d0
        andi.w  #WORDS-1,d0                 | the odd ones first
        beq     2f
        bsr     5f
2:      moveq   #10,d0
        lsr.l   d0,d1
        beq     4f
        move.w  #WORDS,d0
3:      bsr     5f
        subq.l  #1,d1
        bne     3b
4:      rts
        | The addresses carry on by themselves.
5:      move.w  d0,0x16(a1)
        move.w  #1,0x18(a1)
        move.b  #0xC0,0x1C(a1)              | start; the CPU waits here
        nop
        rts

        .lcomm  blocks,BLOCK_SIZE           | the ends of the list of blocks
        .lcomm  holes,BLOCK_SIZE            | the ends of the list of free ones
        .lcomm  buckets,64*4
        .lcomm  spare,4
        .lcomm  records,BLOCKS*BLOCK_SIZE
