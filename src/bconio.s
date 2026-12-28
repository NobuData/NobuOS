| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - character devices: the BIOS Bcon calls and the GEMDOS console calls
|
| Everything passes through the documented xcon vectors, so programs can
| replace a device.  a0 = arguments, as in traps.s.

        .include "src/hw.inc"
        .text
        .globl  putchar,bcon_init,bconstat,bconin,bconout,bcostat
        .globl  cconin,cconout,crawio,crawcin,cnecin,cconws,cconrs,cconis,cconos

        .equ    CON,2

| void bcon_init(void)
| Devices: 0 printer, 1 serial, 2 console, 3 MIDI, 4 keyboard controller,
| 5 console without control codes.  0 and 1 are not there yet.
bcon_init:
        lea     xconstat.w,a0
        lea     defaults(pc),a1
        moveq   #32-1,d0
1:      move.l  (a1)+,(a0)+
        dbra    d0,1b
        rts
defaults:
        .long   none,none,con_stat,midi_stat,none,con_stat,none,none
        .long   none,none,con_in,midi_in,none,con_in,none,none
        .long   none,none,ready,midi_ready_out,ikbd_ready_out,ready,none,none
        .long   none,none,con_out,midi_out,ikbd_out,con_raw,none,none
none:   moveq   #0,d0
        rts
ready:  moveq   #-1,d0
        rts
ikbd_ready_out:
        lea     KBD_CTL.w,a0
        bra     1f
midi_ready_out:
        lea     MIDI_CTL.w,a0
1:      moveq   #0,d0
        btst    #1,(a0)
        beq     2f
        moveq   #-1,d0
2:      rts

| long Bconstat(int device)                 -1 if a character waits
bconstat:
        lea     xconstat.w,a1
        bra     device
| long Bconin(int device)                   waits for it
bconin: lea     xconin.w,a1
        bra     device
| long Bcostat(int device)                  -1 if it can take one
bcostat:
        lea     xcostat.w,a1
device: move.w  (a0),d0
        cmpi.w  #8,d0
        bhs     none
        move.w  d0,-(sp)
        add.w   d0,d0
        add.w   d0,d0
        move.l  (a1,d0.w),a1
        jsr     (a1)
        addq.l  #2,sp
        rts
| void Bconout(int device, int character)
bconout:
        move.w  (a0)+,d0
        cmpi.w  #8,d0
        bhs     none
        move.w  (a0),-(sp)
        move.w  d0,-(sp)
        add.w   d0,d0
        add.w   d0,d0
        lea     xconout.w,a1
        move.l  (a1,d0.w),a1
        jsr     (a1)
        addq.l  #4,sp
        rts

| ---------------------------------------------------------------- GEMDOS ---

| d0.w = character to the console.   changes d0-d2/a0-a2
putchar:
        move.w  d0,-(sp)
        move.w  #CON,-(sp)
        move.l  xconout+4*CON.w,a0
        jsr     (a0)
        addq.l  #4,sp
        rts
| -> d0.l = key
getchar:
        move.w  #CON,-(sp)
        move.l  xconin+4*CON.w,a0
        jsr     (a0)
        addq.l  #2,sp
        rts

| long Cconin(void)                         with echo
cconin: bsr     cnecin
        move.l  d0,-(sp)
        bsr     putchar
        move.l  (sp)+,d0
        rts

| void Cconout(int character)
cconout:
        move.w  (a0),d0
        bra     putchar

| long Crawio(int character)                0xFF reads: 0 if no key waits
crawio: move.w  (a0),d0
        cmpi.w  #0xFF,d0
        bne     putchar
        bsr     cconis
        tst.l   d0
        bne     getchar
        rts

| long Cnecin(void)                         without echo
cnecin: bsr     getchar
        cmpi.b  #3,d0
        bne     1f
        move.l  d0,-(sp)
        bsr     control_c                   | comes back only to the ROM itself
        move.l  (sp)+,d0
1:      rts

| long Crawcin(void)                        Control-C is a key like any other
crawcin:
        bra     getchar

| long Cconis(void)
cconis: move.w  #CON,-(sp)
        move.l  xconstat+4*CON.w,a0
        jsr     (a0)
        addq.l  #2,sp
        rts

| long Cconos(void)
cconos: moveq   #-1,d0
        rts

| void Cconws(const char *text)
| Straight to the console when nobody has replaced it, so that the Blitter
| gets whole runs of text.
cconws: move.l  (a0),a0
        lea     con_out,a1
        cmpa.l  xconout+4*CON.w,a1
        beq     con_string
        move.l  a3,-(sp)
        move.l  a0,a3
1:      moveq   #0,d0
        move.b  (a3)+,d0
        beq     2f
        bsr     putchar
        bra     1b
2:      move.l  (sp)+,a3
        rts

| void Cconrs(unsigned char *buffer)
| Read an edited line.  buffer[0] = room, buffer[1] = length on return, then
| the text.  Backspace and Delete rub out, Control-X starts again, Return or
| Control-J ends.
cconrs: movem.l d3-d4/a3-a4,-(sp)
        move.l  (a0),a3
        moveq   #0,d4
        move.b  (a3)+,d4            | room
        move.l  a3,a4               | where the length goes
        addq.l  #1,a3
        moveq   #0,d3               | length
1:      bsr     cnecin
        andi.w  #0xFF,d0
        cmpi.w  #13,d0
        beq     8f
        cmpi.w  #10,d0
        beq     8f
        cmpi.w  #8,d0
        beq     4f
        cmpi.w  #127,d0
        beq     4f
        cmpi.w  #24,d0
        beq     6f
        cmpi.w  #32,d0
        blo     1b                  | function keys and other control codes
        cmp.w   d4,d3
        bhs     1b                  | full
        move.b  d0,(a3,d3.w)
        addq.w  #1,d3
        bsr     putchar
        bra     1b
4:      tst.w   d3
        beq     1b
        bsr     rub
        bra     1b
6:      tst.w   d3
        beq     1b
        bsr     rub
        bra     6b
8:      move.b  d3,(a4)
        moveq   #13,d0
        bsr     putchar
        moveq   #0,d0
        movem.l (sp)+,d3-d4/a3-a4
        rts
rub:    subq.w  #1,d3
        moveq   #8,d0
        bsr     putchar
        moveq   #32,d0
        bsr     putchar
        moveq   #8,d0
        bra     putchar
