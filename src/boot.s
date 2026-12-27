| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - reset entry, RAM sizing and low-memory proof
|
| Until low_test has passed there is no stack and no variable: everything
| lives in registers, and "calls" return through a6.

        .include "src/hw.inc"
        .text
        .globl  _rom

| OS header, as documented for TOS programs that look through _sysbase
_rom:   bra.s   reset
        .word   0x0206              | TOS level whose API NobuOS is aiming at
        .long   reset
        .long   _rom
        .long   STACKTOP            | end of OS RAM
        .long   reset
        .long   0                   | no GEM parameter block yet
        .long   0x12272026          | build date, BCD mmddyyyy
        .word   0                   | USA, 60 Hz
        .word   ((2026-1980)<<9)+(12<<5)+27
        .long   0,shifts,run,0      | -, Kbshift state, running program, -

| Jump to a stackless routine that returns through a6.
        .macro  CALL6 target
        lea     .Lret\@(pc),a6
        bra     \target
.Lret\@:
        .endm

| ---------------------------------------------------------------- reset ---
reset:  move.w  #0x2700,sr
        reset
        cmpi.l  #0xFA52235F,0xFA0000 | diagnostic cartridge?
        bne.s   1f
        lea     1f(pc),a6
        jmp     0xFA0004
1:      move.b  #7,PSG_SEL.w        | ports to output, sound off
        move.b  #0xFF,PSG_DATA.w
        move.b  #14,PSG_SEL.w       | deselect both floppy drives
        move.b  #7,PSG_DATA.w
        move.b  #0,SYNCMODE.w

        | Start the keyboard now so its self-test overlaps ours.
        move.b  #3,KBD_CTL.w
        move.b  #3,MIDI_CTL.w
        move.b  #0x96,KBD_CTL.w
        move.b  #0x95,MIDI_CTL.w
        lea     kbd_init(pc),a0
        moveq   #kbd_init_n-1,d1
2:      btst    #1,KBD_CTL.w        | transmitter empty?
        beq.s   2b
        move.b  (a0)+,KBD_DATA.w
        dbra    d1,2b

        | Size both banks with the MMU opened to 2 MB each.
        move.b  #0x0A,MMU_CONF.w
        suba.l  a0,a0
        CALL6   size_bank
        move.l  d0,a3               | a3 = bank 0 bytes
        move.w  d1,d7
        tst.l   d0
        beq     no_ram
        lea     0x200000,a0
        CALL6   size_bank
        move.l  d0,a4               | a4 = bank 1 bytes
        lsl.w   #2,d7
        or.w    d1,d7
        move.b  d7,MMU_CONF.w
        move.w  d7,a2               | a2 = MMU configuration

        | Warm start?  Sizing put back every word it touched.
        suba.l  a5,a5
        cmpi.l  #MAGIC1,memvalid.w
        bne.s   3f
        cmpi.l  #MAGIC2,memval2.w
        bne.s   3f
        cmpi.l  #MAGIC3,memval3.w
        bne.s   3f
        cmp.b   memctrl.w,d7
        bne.s   3f
        addq.l  #1,a5               | a5 = warm flag
3:      CALL6   low_test
        tst.l   d7
        bne     low_bad

        | Low memory is proven: stack and variables may exist from here on.
        lea     STACKTOP,sp
        move.l  a5,d0
        move.b  d0,v_warm
        move.l  a3,v_bank
        move.l  a4,v_bank+4
        move.w  a2,d1
        move.b  d1,v_conf
        lea     8.w,a0              | every vector -> crash
        lea     crash(pc),a1
        moveq   #62-1,d0
4:      move.l  a1,(a0)+
        dbra    d0,4b
        jmp     boot_main

kbd_init:
        .byte   0x80,0x01           | reset, answers 0xF0/0xF1 when done
        .byte   0x12                | mouse reporting off
        .byte   0x1A                | joystick reporting off
        .equ    kbd_init_n,.-kbd_init
        .even

| ------------------------------------------------------------ size_bank ---
| Count the CPU address lines that reach the DRAM.  Chips smaller than the
| MMU setting ignore some lines, so two addresses differing only in such a
| line are the same cell.  20 live lines = 2 MB, 18 = 512 KB, 16 = 128 KB.
| Non-destructive, and works with one dead SIMM in the bank.
| in:  a0 bank base     out: d0 bytes (0 = absent), d1 MMU code
| uses d0-d6/a0-a1, keeps d7/a2-a5
size_bank:
        lea     0x18(a0),a0         | clear of the ROM overlay at 0-7
        moveq   #0,d6               | d6 = mask of bytes that hold data
        move.w  (a0),d4
        move.w  2(a0),d5
        move.w  #0x5AA5,(a0)
        move.w  #0xA55A,2(a0)       | flips the bus: no reading back an echo
        move.w  (a0),d0
        move.w  #0xA55A,(a0)
        move.w  #0x5AA5,2(a0)
        move.w  (a0),d1
        move.w  d5,2(a0)
        move.w  d4,(a0)
        cmpi.b  #0xA5,d0
        bne.s   1f
        cmpi.b  #0x5A,d1
        bne.s   1f
        move.b  #0xFF,d6
1:      andi.w  #0xFF00,d0
        andi.w  #0xFF00,d1
        cmpi.w  #0x5A00,d0
        bne.s   2f
        cmpi.w  #0xA500,d1
        bne.s   2f
        ori.w   #0xFF00,d6
2:      tst.w   d6
        beq.s   9f

        moveq   #0,d2               | live lines
        moveq   #2,d3               | A1, A2 ... A20
3:      move.l  a0,d0
        eor.l   d3,d0
        move.l  d0,a1
        move.w  (a0),d4
        move.w  (a1),d5
        move.w  #0x5AA5,(a0)
        move.w  #0xA55A,(a1)
        move.w  (a0),d0
        move.w  d5,(a1)
        move.w  d4,(a0)
        eori.w  #0x5AA5,d0
        and.w   d6,d0
        bne.s   4f
        addq.w  #1,d2
4:      add.l   d3,d3
        btst    #21,d3
        beq.s   3b

        moveq   #2,d1
        move.l  #0x200000,d0
        cmpi.w  #20,d2
        bhs.s   8f
        moveq   #1,d1
        move.l  #0x80000,d0
        cmpi.w  #18,d2
        bhs.s   8f
        moveq   #0,d1
        move.l  #0x20000,d0
        cmpi.w  #16,d2
        bhs.s   8f
9:      moveq   #0,d0
        moveq   #0,d1
8:      jmp     (a6)

| ------------------------------------------------------------- low_test ---
| Prove 0x8..LOWEND: address pattern, its complement, then clear.
| out: d7 = OR of all failing bits         uses d0-d1/a0-a1
low_test:
        moveq   #0,d7
        lea     LOWEND,a1
        lea     8.w,a0
1:      move.l  a0,(a0)+
        cmpa.l  a1,a0
        blo.s   1b
        .ifdef  FAULT_LOW
        eori.w  #FAULT_LOW,0x5000
        .endif
        lea     8.w,a0
2:      move.l  a0,d1
        move.l  (a0),d0
        eor.l   d1,d0
        or.l    d0,d7
        not.l   d1
        move.l  d1,(a0)+
        cmpa.l  a1,a0
        blo.s   2b
        lea     8.w,a0
3:      move.l  a0,d1
        not.l   d1
        move.l  (a0),d0
        eor.l   d1,d0
        or.l    d0,d7
        clr.l   (a0)+
        cmpa.l  a1,a0
        blo.s   3b
        jmp     (a6)

| -------------------------------------------------- failures before video ---
| No usable screen memory, so the whole display becomes one colour:
|   blue    no RAM found in bank 0
|   red     bank 0, high-byte SIMM      yellow  bank 0, low-byte SIMM
|   magenta both bank 0 SIMMs           white   unexpected exception
no_ram: move.w  #0x007,d0
        bra.s   flood
low_bad:
        move.l  d7,d0
        swap    d0
        or.w    d0,d7
        move.w  #0x700,d0
        tst.b   d7
        beq.s   flood
        move.w  #0x770,d0
        andi.w  #0xFF00,d7
        beq.s   flood
        move.w  #0x707,d0
        bra.s   flood
crash:  move.w  #0x2700,sr
        move.w  #0x777,d0
flood:  move.b  #0,SHIFTMODE.w
        lea     PALETTE.w,a0
        moveq   #15,d1
1:      move.w  d0,(a0)+
        dbra    d1,1b
2:      bra.s   2b

| ------------------------------------------------------------ probe_byte ---
| int probe_byte(volatile unsigned char *address)
| 1 if the address answers, 0 on a bus error (68000 through 68040).
        .globl  probe_byte
probe_byte:
        move.l  4(sp),a0
        move.l  8.w,-(sp)
        move.l  sp,a1
        move.l  #1f,8.w
        moveq   #0,d0
        tst.b   (a0)
        moveq   #1,d0
1:      move.l  a1,sp
        move.l  (sp)+,8.w
        rts

| -------------------------------------------------------------- cpu_type ---
| int cpu_type(void)   0, 10, 20, 30 or 40.  Leaves the caches off.
        .globl  cpu_type
cpu_type:
        move.l  0x10.w,-(sp)
        move.l  0x2C.w,-(sp)
        move.l  sp,a1
        move.l  #8f,0x10.w
        move.l  #8f,0x2C.w
        moveq   #0,d0
        .word   0x4E7A,0x1801       | movec vbr,d1     (68010+)
        moveq   #10,d0
        .word   0x4E7A,0x1002       | movec cacr,d1    (68020+)
        moveq   #20,d0
        move.l  #0x80000100,d1
        .word   0x4E7B,0x1002       | movec d1,cacr
        .word   0x4E7A,0x1002
        tst.l   d1
        bpl.s   1f
        moveq   #40,d0
        bra.s   2f
1:      btst    #8,d1
        beq.s   2f
        moveq   #30,d0
2:      moveq   #0,d1
        .word   0x4E7B,0x1002
8:      move.l  a1,sp
        move.l  (sp)+,0x2C.w
        move.l  (sp)+,0x10.w
        rts
