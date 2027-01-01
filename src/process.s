| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - programs: Pexec, Pterm0, Pterm, Ptermres, and loading
|
| Pexec leaves the parent's registers on the supervisor stack and notes the
| place in the child's base page.  When the child ends, in whatever state and on
| whatever stack, that is all it takes to carry on with the parent.

        .include "src/hw.inc"
        .text
        .globl  process_init,pexec,pterm0,pterm,ptermres,load_image,control_c
        .globl  run,root_page,accessory_page,load_watch

        | Base page, as documented
        .equ    P_LOWTPA,   0x00
        .equ    P_HITPA,    0x04
        .equ    P_TBASE,    0x08
        .equ    P_TLEN,     0x0C
        .equ    P_DBASE,    0x10
        .equ    P_DLEN,     0x14
        .equ    P_BBASE,    0x18
        .equ    P_BLEN,     0x1C
        .equ    P_DTA,      0x20
        .equ    P_PARENT,   0x24
        .equ    P_ENV,      0x2C
        .equ    P_STDFH,    0x30            | 6 bytes: where the standard handles lead
        .equ    P_CURDRV,   0x37
        .equ    P_FOLDERS,  0x40            | 16 words, one for each drive
        .equ    P_NAME,     0x60            | reserved area: 8 letters of the file name
        .equ    P_SAVED,    0x7C            | reserved area: the parent's stack
        .equ    P_CMDLIN,   0x80
        .equ    PAGE,       0x100

        .equ    EINVFN,     -32
        .equ    EFILNF,     -33
        .equ    ENSMEM,     -39
        .equ    EPLFMT,     -66

        .equ    ROOM,       512             | least stack to start a program with

| void process_init(void)                   the ROM itself is the first process
process_init:
        lea     root_page,a0
        move.l  a0,run
        lea     no_strings(pc),a1
        move.l  a1,P_ENV(a0)
        lea     P_CMDLIN(a0),a1
        move.l  a1,P_DTA(a0)
        lea     return(pc),a1
        move.l  a1,etv_term.w
        lea     give_up(pc),a1
        move.l  a1,etv_critic.w
return: rts
        | Critical errors: 4(sp) = the error, 6(sp) = the drive.  0x10000 tries again.
        | An alert asks if the program uses the AES; otherwise the program has to say it.
give_up:
        move.w  4(sp),d0
        move.w  6(sp),d1
        ext.l   d0
        ext.l   d1
        move.l  d1,-(sp)
        move.l  d0,-(sp)
        jsr     aes_critical
        addq.l  #8,sp
        rts
no_strings:
        .word   0

| long Pexec(int mode, char *path, char *cmdline, char *env)
|   0 load and go, 3 load           path = a program file
|   4 go                            cmdline = base page; the parent keeps the memory
|   5, 7 make a base page           path = program flags in mode 7
|   6 go, then free its memory      cmdline = base page
pexec:  move.w  (a0)+,d0
        addq.l  #4,a0
        cmpi.w  #7,d0
        bhi     8f
        add.w   d0,d0
        move.w  1f(pc,d0.w),d0
        jmp     1f(pc,d0.w)
1:      .word   7f-1b,8f-1b,8f-1b,7f-1b,go-1b,5f-1b,6f-1b,5f-1b
5:      move.l  (a0)+,d0
        move.l  (a0),d1
        bra     make_page
6:      move.l  (a0),d1
        move.l  d1,d0
        bsr     mem_give                    | its memory and its environment
        move.l  (a0),a1
        move.l  P_ENV(a1),d0
        bsr     mem_give
        bra     go
7:      move.w  -6(a0),-(sp)                | the mode
        movem.l d3-d7/a3-a6,-(sp)
        move.l  -4(a0),a1
        movem.l (a0),d3-d4
        bsr     load_file
        movem.l (sp)+,d3-d7/a3-a6
        tst.w   (sp)+
        bne     71f
        tst.l   d0
        bmi     71f
        move.l  d0,-(sp)
        move.l  d0,d1
        bsr     mem_give
        move.l  (sp),a1
        move.l  (a1),d1
        move.l  P_ENV(a1),d0
        bsr     mem_give
        move.l  (sp)+,a0
        bra     start
71:     rts
8:      moveq   #EINVFN,d0
        rts

| (a0) = base page.  Returns to the parent, much later, from `finish`.
go:     move.l  (a0),a0
start:  move.l  usp,a1
        movem.l d3-d7/a1/a3-a6,-(sp)
        move.l  etv_critic.w,-(sp)
        move.l  etv_term.w,-(sp)
        move.l  sp,P_SAVED(a0)
        move.l  run,P_PARENT(a0)
        move.l  a0,run

        move.l  P_HITPA(a0),a1
        move.l  a0,-(a1)                    | what the program finds at 4(sp)
        lea     quit(pc),a2
        move.l  a2,-(a1)                    | main() may just return
        move.l  a1,usp
        tst.w   _longframe.w
        beq     1f
        clr.w   -(sp)
1:      move.l  P_TBASE(a0),-(sp)
        move.w  #0x0300,-(sp)               | user mode
        moveq   #0,d0
        move.l  d0,d1
        move.l  d0,d2
        move.l  d0,d3
        move.l  d0,d4
        move.l  d0,d5
        move.l  d0,d6
        move.l  d0,d7
        move.l  d0,a0                       | 0 also says: not an accessory
        move.l  d0,a1
        move.l  d0,a2
        move.l  d0,a3
        move.l  d0,a4
        move.l  d0,a5
        move.l  d0,a6
        rte
quit:   clr.w   -(sp)
        trap    #1

| void Pterm0(void)
pterm0: moveq   #0,d0
        bra     finish
| void Ptermres(long keep, int code)        keep = bytes from the base page on
ptermres:
        lea     root_page,a1
        cmpa.l  run,a1
        beq     9f
        move.w  4(a0),-(sp)
        move.l  (a0),d1
        move.l  run,d0
        bsr     mem_resize
        move.l  run,d0
        bsr     mem_keep
        move.l  run,d0
        jsr     vdi_keep
        move.w  (sp)+,d0
        bra     finish
| void Pterm(int code)
pterm:  move.w  (a0),d0

| End the running program; d0.w = its result.
finish: lea     root_page,a0
        cmpa.l  run,a0
        beq     9f                          | the ROM has nowhere to go back to
        move.w  d0,-(sp)
        move.l  etv_term.w,a0
        jsr     (a0)                        | finds the result at 4(sp)
        move.w  (sp)+,d3
        move.l  run,a3
        move.l  a3,d0
        bsr     files_end
        move.l  a3,-(sp)
        jsr     aes_end
        addq.l  #4,sp
        move.l  a3,d0
        bsr     mem_release
        move.l  a3,d0
        jsr     vdi_release
        move.l  P_PARENT(a3),d0
        bne     1f
        jmp     aes_leave                   | an accessory: nobody waits for its result
1:      move.l  d0,run
        move.l  P_SAVED(a3),sp
        moveq   #0,d0
        move.w  d3,d0
        move.l  (sp)+,etv_term.w
        move.l  (sp)+,etv_critic.w
        movem.l (sp)+,d3-d7/a1/a3-a6
        move.l  a1,usp
        rts
9:      moveq   #EINVFN,d0
        rts

| Control-C was typed: end the program, or return if it is the ROM.
control_c:
        moveq   #EINVFN,d0
        bra     finish

| void accessory_page(struct page *page, void *room)
| Make a page that Pexec has loaded that of an accessory: without a parent, and the owner of
| its memory, its environment and `room`.
accessory_page:
        move.l  4(sp),a0
        move.l  P_ENV(a0),d0
        clr.l   P_PARENT(a0)
        move.l  a0,d1
        bsr     mem_give
        move.l  4(sp),d0
        move.l  d0,d1
        bsr     mem_give
        move.l  8(sp),d0
        move.l  4(sp),d1
        bra     mem_give

| ------------------------------------------------------------- base page ---
| d0 = command line or 0, d1 = environment or 0 -> d0 = base page or an error
| The program gets the largest free block, and a copy of the environment.
make_page:
        movem.l d3-d4/a3-a4,-(sp)
        move.l  d0,d3
        move.l  run,a4
        tst.l   d1
        bne     1f
        move.l  P_ENV(a4),d1
1:      move.l  d1,a3

        move.l  a3,a0                       | up to two zero bytes in a row
2:      tst.b   (a0)+
        bne     2b
        tst.b   (a0)+
        bne     2b
        move.l  a0,d0
        sub.l   a3,d0
        move.l  a4,d1
        bsr     mem_alloc
        move.l  d0,d4                       | d4 = environment
        beq     9f
        move.l  d0,a0
3:      move.b  (a3)+,(a0)+
        bne     3b
        move.b  (a3)+,(a0)+
        bne     3b

        bsr     mem_largest
        cmpi.l  #PAGE+ROOM,d0
        blo     8f
        move.l  d0,-(sp)
        move.l  a4,d1
        bsr     mem_alloc
        move.l  (sp)+,d1
        move.l  d0,a0
        move.l  d0,a1
        moveq   #PAGE/4-1,d2
4:      clr.l   (a1)+
        dbra    d2,4b
        move.l  a0,P_LOWTPA(a0)
        add.l   a0,d1
        move.l  d1,P_HITPA(a0)
        move.l  a1,P_TBASE(a0)
        move.l  a1,P_DBASE(a0)
        move.l  a1,P_BBASE(a0)
        move.l  a4,P_PARENT(a0)
        move.l  d4,P_ENV(a0)
        move.l  P_STDFH(a4),P_STDFH(a0)
        move.w  P_STDFH+4(a4),P_STDFH+4(a0)
        move.b  P_CURDRV(a4),P_CURDRV(a0)
        movem.l P_FOLDERS(a4),d2/a1-a2
        movem.l d2/a1-a2,P_FOLDERS(a0)
        movem.l P_FOLDERS+12(a4),d2/a1-a2
        movem.l d2/a1-a2,P_FOLDERS+12(a0)
        move.l  P_FOLDERS+24(a4),P_FOLDERS+24(a0)
        move.l  P_FOLDERS+28(a4),P_FOLDERS+28(a0)
        lea     P_CMDLIN(a0),a1
        move.l  a1,P_DTA(a0)
        tst.l   d3
        beq     6f
        move.l  d3,a2                       | length byte, then up to 126 more
        move.b  (a2)+,(a1)+
        moveq   #126-1,d2
5:      move.b  (a2)+,(a1)+
        dbeq    d2,5b
6:      move.l  a0,d0
7:      movem.l (sp)+,d3-d4/a3-a4
        rts
8:      move.l  d4,d0
        bsr     mem_free
9:      moveq   #ENSMEM,d0
        bra     7b

| --------------------------------------------------------------- loading ---
| long load_image(const void *program, const char *cmdline, const char *env)
| Turn a program file in memory into a process that is ready to go: base page,
| text and data at their addresses, and cleared memory behind them.  Returns
| the base page or an error.
load_image:
        movem.l d3-d5/a2-a4,-(sp)
        move.l  24+4(sp),a3
        cmpi.w  #0x601A,(a3)
        bne     8f
        move.l  24+8(sp),d0
        move.l  24+12(sp),d1
        bsr     make_page
        tst.l   d0
        bmi     9f
        move.l  d0,a4                       | a4 = base page
        bsr     layout
        bmi     9f
        move.l  d3,-(sp)
        move.l  P_TBASE(a4),-(sp)
        pea     28(a3)
        bsr     mem_copy
        lea     12(sp),sp

        bsr     wipe

        | Relocate: a longword gives the first place, then a byte each time
        | the distance to the next; 1 means 254 further with nothing there.
        tst.w   26(a3)
        bne     5f                          | runs anywhere
        lea     28(a3),a0
        adda.l  d3,a0
        adda.l  14(a3),a0                   | past the symbols
        move.l  (a0)+,d0
        beq     5f
        move.l  P_TBASE(a4),d1
        move.l  d1,a1
        adda.l  d0,a1
        moveq   #0,d0
2:      add.l   d1,(a1)
3:      move.b  (a0)+,d0
        beq     5f
        cmpi.b  #1,d0
        beq     4f
        adda.w  d0,a1
        bra     2b
4:      lea     254(a1),a1
        bra     3b
5:      move.l  a4,d0
        bra     9f
8:      moveq   #EPLFMT,d0
9:      movem.l (sp)+,d3-d5/a2-a4
        rts

| a3 = file header, a4 = base page: note where text, data and bss go.
| -> d3 = bytes of text and data; or d0 = an error, and the page is gone (flags)
| changes d1-d2/d4-d5/a0-a2
layout: move.l  2(a3),d3                    | text
        move.l  6(a3),d4                    | data
        move.l  10(a3),d5                   | bss
        move.l  P_TBASE(a4),d1
        move.l  P_HITPA(a4),d2
        sub.l   d1,d2
        subi.l  #ROOM,d2
        sub.l   d3,d2
        bcs     discard
        sub.l   d4,d2
        bcs     discard
        sub.l   d5,d2
        bcs     discard
        move.l  d3,P_TLEN(a4)
        add.l   d3,d1
        move.l  d1,P_DBASE(a4)
        move.l  d4,P_DLEN(a4)
        add.l   d4,d1
        move.l  d1,P_BBASE(a4)
        move.l  d5,P_BLEN(a4)
        add.l   d4,d3
        moveq   #0,d0
        rts
| Give back a page that did not become a program.   -> d0 = an error
discard:
        move.l  P_ENV(a4),d0
        bsr     mem_free
        move.l  a4,d0
        bsr     mem_free
        moveq   #ENSMEM,d0
        rts

| Clear the bss, or everything behind the data if the program wants that.
| a3 = file header, a4 = base page            changes d0-d2/a0-a1
wipe:   move.l  P_BLEN(a4),d0
        btst    #0,25(a3)                   | "fastload": only the bss
        bne     1f
        move.l  P_HITPA(a4),d0
        sub.l   P_BBASE(a4),d0
1:      addq.l  #1,d0
        move.l  d0,-(sp)
        move.l  P_BBASE(a4),-(sp)
        bsr     mem_clear
        addq.l  #8,sp
        rts

| a1 = path, d3 = command line, d4 = environment -> d0 = base page, or an error
| uses every register
load_file:
        movem.l d3-d4,-(sp)
        moveq   #0,d1
        bsr     file_open
        movem.l (sp)+,d3-d4
        bmi     9f
        move.l  a4,a6                       | a6 = file
        movem.l d3-d4,-(sp)
        lea     header,a3
        moveq   #28,d7
        bsr     file_read
        movem.l (sp)+,d3-d4
        moveq   #28,d1
        cmp.l   d1,d0
        bne     7f
        cmpi.w  #0x601A,header
        bne     7f
        move.l  d3,d0
        move.l  d4,d1
        bsr     make_page
        tst.l   d0
        bmi     8f
        move.l  d0,a4                       | a4 = base page
        move.l  pattern,P_NAME(a4)          | what file_open looked for
        move.l  pattern+4,P_NAME+4(a4)
        lea     header,a3
        bsr     layout
        bmi     8f

        | Text and data go straight to their place.
        | Somebody may want to know how far it is; then it goes in about 16 pieces.
        move.l  d3,-(sp)
        move.l  d3,d7
        move.l  P_TBASE(a4),a3
        exg     a4,a6
        tst.l   load_watch
        bne     in_pieces
        bsr     file_read
loaded: exg     a4,a6
        cmp.l   (sp)+,d0
        bne     6f
        lea     header,a3
        bsr     wipe
        tst.w   header+26
        bne     5f                          | runs anywhere

        | Relocate, as in load_image, but with the list coming in pieces
        move.l  header+14,d0
        add.l   d0,F_AT(a6)                 | skip the symbols
        moveq   #4,d7
        bsr     more
        bmi     6f
        beq     5f                          | no list at all
        subq.l  #4,d0
        bne     6f
        move.l  list,d0
        beq     5f
        move.l  P_TBASE(a4),a2
        adda.l  d0,a2                       | a2 = place
        moveq   #0,d3                       | d3 = bytes of the list at hand
1:      move.l  P_TBASE(a4),d0
        add.l   d0,(a2)
2:      tst.w   d3
        bne     3f
        move.l  a2,-(sp)
        move.l  #512,d7
        bsr     more
        move.l  (sp)+,a2
        tst.l   d0
        ble     6f                          | must end with a 0
        move.w  d0,d3
        lea     list,a3
3:      subq.w  #1,d3
        moveq   #0,d0
        move.b  (a3)+,d0
        beq     5f
        cmpi.b  #1,d0
        beq     4f
        adda.w  d0,a2
        cmpa.l  P_BBASE(a4),a2
        bhs     6f                          | a damaged list would destroy memory
        bra     1b
4:      lea     254(a2),a2
        bra     2b
5:      move.l  a4,d0
        bra     8f
6:      bsr     discard
7:      moveq   #EPLFMT,d0
8:      clr.l   F_OWNER(a6)                 | close it
9:      rts
| The same as file_read, for d7 bytes to a3, but telling load_watch after each piece
in_pieces:
        move.l  d7,d6
        lsr.l   #4,d6
        addi.l  #1023,d6
        andi.w  #-1024,d6
        bne     1f
        move.l  #1024,d6
1:      movem.l d6-d7/a3,-(sp)              | a piece, all of it, where to
        clr.l   -(sp)                       | what is done
2:      move.l  8(sp),d7
        sub.l   (sp),d7
        beq     4f
        cmp.l   4(sp),d7
        bls     3f
        move.l  4(sp),d7
3:      move.l  12(sp),a3
        adda.l  (sp),a3
        move.l  d7,-(sp)
        bsr     file_read
        move.l  (sp)+,d7
        cmp.l   d7,d0
        bne     4f
        add.l   d0,(sp)
        move.l  8(sp),-(sp)
        move.l  4(sp),-(sp)
        move.l  load_watch,a0
        jsr     (a0)
        addq.l  #8,sp
        bra     2b
4:      move.l  (sp),d0
        lea     16(sp),sp
        bra     loaded
        .equ    F_OWNER,0                   | in an open file, see files.s
        .equ    F_AT,20
| Read d7 bytes of file a6 into the list.   -> d0
more:   lea     list,a3
        move.l  d3,-(sp)
        exg     a4,a6
        bsr     file_read
        exg     a4,a6
        move.l  (sp)+,d3
        tst.l   d0
        rts

        .lcomm  header,28
        .lcomm  list,512
        .comm   run,4                       | base page of the running program
        .comm   load_watch,4
        .comm   root_page,PAGE
