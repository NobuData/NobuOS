| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - keyboard, mouse and joystick packets, and MIDI input
|
| Both serial chips share one interrupt.  Key bytes become entries in the
| keyboard buffer; packets from the keyboard controller go to the vectors that
| Kbdvbase hands out.

        .include "src/hw.inc"
        .text
        .globl  keyboard_init,keyboard_byte,keyboard_tick
        .globl  con_stat,con_in,midi_stat,midi_in,ikbd_out,midi_out
        .globl  keys_plain,keyboard_after,keyboard_play
        .globl  iorec,keytbl,bioskeys,kbshift,kbrate,kbdvbase,ikbdws,midiws

| Offsets in an Iorec record
        .equ    IO_BUF,0
        .equ    IO_SIZE,4
        .equ    IO_HEAD,6
        .equ    IO_TAIL,8

| Offsets in the Kbdvbase table
        .equ    KV_MIDI,0
        .equ    KV_KBDERR,4
        .equ    KV_MIDERR,8
        .equ    KV_STAT,12
        .equ    KV_MOUSE,16
        .equ    KV_CLOCK,20
        .equ    KV_JOY,24
        .equ    KV_MIDISYS,28
        .equ    KV_IKBDSYS,32

| Shift state bits
        .equ    K_RSHIFT,0
        .equ    K_LSHIFT,1
        .equ    K_CTRL,2
        .equ    K_ALT,3
        .equ    K_CAPS,4

| void keyboard_init(void)
keyboard_init:
        lea     key_io,a0
        move.l  #key_buffer,(a0)+
        move.l  #256*65536,(a0)+    | size, head
        clr.w   (a0)+               | tail
        move.l  #64*65536+192,(a0)  | low and high water, unused
        lea     midi_io,a0
        move.l  #midi_buffer,(a0)+
        move.l  #128*65536,(a0)+
        clr.w   (a0)+
        move.l  #32*65536+96,(a0)+
        lea     kbd_vectors,a0
        lea     midi_default(pc),a1
        move.l  a1,(a0)+
        lea     ignore(pc),a1
        moveq   #6-1,d0
1:      move.l  a1,(a0)+
        dbra    d0,1b
        lea     midi_ready(pc),a1
        move.l  a1,(a0)+
        lea     ikbd_ready(pc),a1
        move.l  a1,(a0)+
        clr.b   shifts
        clr.w   packet_left
        clr.w   repeat_left
        move.w  #15*256+2,repeat_rate
        move.b  #0x06,conterm.w     | repeat and bell
        bsr     bioskeys
        lea     acia(pc),a0
        move.l  a0,0x118.w
        bset    #6,MFP_IMRB.w
        bset    #6,MFP_IERB.w
        | A byte that came before, such as the key that ended the RAM test being let go,
        | keeps the interrupt line low.  The MFP waits for it to fall: there would never be
        | another interrupt.
        moveq   #100,d1
1:      tst.b   KBD_DATA.w
        tst.b   MIDI_DATA.w
        btst    #4,MFP_GPIP.w
        dbne    d1,1b
        moveq   #0x08,d0            | relative mouse packets
        bra     send_ikbd
ignore: rts

| void Bioskeys(void)                       back to the ROM's key tables
bioskeys:
        lea     tables,a0
        move.l  #keys_plain,(a0)+
        move.l  #keys_shifted,(a0)+
        move.l  #keys_caps,(a0)
        rts

| ------------------------------------------------------------ interrupt ---
acia:   movem.l d0-d2/a0-a3,-(sp)
1:      move.l  kbd_vectors+KV_MIDISYS,a0
        jsr     (a0)
        move.l  kbd_vectors+KV_IKBDSYS,a0
        jsr     (a0)
        btst    #4,MFP_GPIP.w       | low while either chip still wants service
        beq     1b
        move.b  #0xBF,MFP_ISRB.w
        movem.l (sp)+,d0-d2/a0-a3
        rte

midi_ready:
        btst    #0,MIDI_CTL.w
        beq     1f
        moveq   #0,d0
        move.b  MIDI_DATA.w,d0
        move.l  kbd_vectors+KV_MIDI,a0
        jmp     (a0)
1:      rts
midi_default:                       | d0 = byte
        lea     midi_io,a0
        move.w  IO_TAIL(a0),d1
        addq.w  #1,d1
        cmp.w   IO_SIZE(a0),d1
        blo     2f
        moveq   #0,d1
2:      cmp.w   IO_HEAD(a0),d1
        beq     3f                  | full: the byte is lost
        move.l  (a0),a1
        move.b  d0,(a1,d1.w)
        move.w  d1,IO_TAIL(a0)
3:      rts

ikbd_ready:
        btst    #0,KBD_CTL.w
        beq     1f
        moveq   #0,d0
        move.b  KBD_DATA.w,d0
        bra     byte
1:      rts

| void keyboard_byte(int byte)              as if the controller had sent it
keyboard_byte:
        movem.l d2/a2-a3,-(sp)
        moveq   #0,d0
        move.b  12+7(sp),d0
        bsr     byte
        movem.l (sp)+,d2/a2-a3
        rts

| d0.w = byte.   changes d0-d2/a0-a3
byte:   move.w  packet_left,d1
        beq     2f

        | The rest of a packet
        move.l  packet_at,a0
        move.b  d0,(a0)+
        move.l  a0,packet_at
        subq.w  #1,d1
        move.w  d1,packet_left
        bne     1f
        move.l  packet_vector,a1
        move.l  (a1),a1
        lea     packet,a0
        cmpi.b  #0xFD,(a0)
        bhs     4f                  | joystick packets keep their header
        cmpi.b  #0xF8,(a0)
        bhs     3f                  | and so do relative mouse packets
        addq.l  #1,a0               | the others start after it
        bra     4f
3:      cmpi.b  #0xFC,(a0)
        bne     4f
        addq.l  #1,a0
4:      move.l  a0,-(sp)            | handlers find it in a0 and on the stack
        jsr     (a1)
        addq.l  #4,sp
1:      rts

2:      cmpi.w  #0xF6,d0
        blo     key
        lea     packet,a0
        move.b  d0,(a0)+
        move.l  a0,packet_at
        subi.w  #0xF6,d0
        add.w   d0,d0
        lea     packets(pc,d0.w),a0
        moveq   #0,d1
        move.b  (a0)+,d1
        move.w  d1,packet_left
        moveq   #0,d1
        move.b  (a0),d1
        addi.l  #kbd_vectors,d1
        move.l  d1,packet_vector
        rts
| bytes that follow, vector
packets:
        .byte   7,KV_STAT           | F6 status
        .byte   5,KV_MOUSE          | F7 absolute mouse
        .byte   2,KV_MOUSE, 2,KV_MOUSE, 2,KV_MOUSE, 2,KV_MOUSE
        .byte   6,KV_CLOCK          | FC time
        .byte   2,KV_JOY            | FD both joysticks
        .byte   1,KV_JOY, 1,KV_JOY  | FE, FF one joystick

        | A key.  Bit 7 set = released
key:    cmpi.b  #0xF0,d0            | F0-F5: the controller finished its reset
        bhs     1b
        lea     shifts,a0
        moveq   #0x7F,d1
        and.b   d0,d1
        moveq   #K_LSHIFT,d2
        cmpi.b  #0x2A,d1
        beq     1f
        moveq   #K_RSHIFT,d2
        cmpi.b  #0x36,d1
        beq     1f
        moveq   #K_CTRL,d2
        cmpi.b  #0x1D,d1
        beq     1f
        moveq   #K_ALT,d2
        cmpi.b  #0x38,d1
        beq     1f
        cmpi.b  #0x3A,d0            | caps lock toggles when pressed
        beq     3f
        tst.b   d0
        bmi     4f
        move.w  d0,repeat_key
        moveq   #0,d1
        move.b  repeat_rate,d1
        move.w  d1,repeat_left
        bra     press
1:      tst.b   d0
        bmi     2f
        bset    d2,(a0)
        rts
2:      bclr    d2,(a0)
        rts
3:      bchg    #K_CAPS,(a0)
        rts
4:      cmp.w   repeat_key,d1       | the repeating key was let go
        bne     5f
        clr.w   repeat_left
5:      rts

| void keyboard_tick(void)                  50 times a second: key repeat
keyboard_tick:
        move.w  repeat_left,d0
        beq     5b
        subq.w  #1,d0
        bne     1f
        btst    #1,conterm.w
        beq     1f
        moveq   #0,d0
        move.b  repeat_rate+1,d0
        move.w  d0,repeat_left
        move.w  repeat_key,d0
        bra     press
1:      move.w  d0,repeat_left
        rts

| Put key d0.w into the buffer: shifts, scan code, 0, ASCII.
press:  move.b  shifts,d2
        lea     tables,a0
        btst    #K_CAPS,d2
        beq     1f
        addq.l  #8,a0
1:      moveq   #3,d1
        and.b   d2,d1
        beq     2f
        lea     tables+4,a0
2:      move.l  (a0),a0
        moveq   #0,d1
        move.b  (a0,d0.w),d1        | d1 = ASCII

        | Function keys with Shift have scan codes of their own
        cmpi.w  #0x3B,d0
        blo     3f
        cmpi.w  #0x44,d0
        bhi     3f
        btst    #K_LSHIFT,d2
        bne     21f
        btst    #K_RSHIFT,d2
        beq     3f
21:     addi.w  #0x19,d0
3:      btst    #K_CTRL,d2
        beq     5f
        btst    #K_ALT,d2
        beq     31f
        cmpi.w  #0x53,d0            | Control-Alternate-Delete
        beq     restart
31:     move.w  d1,d2
        andi.w  #0x1F,d1
        cmpi.w  #0x40,d2            | letters and @[\]^_
        bhs     4f
        cmpi.w  #0x0D,d2            | Return becomes line feed
        beq     33f
        cmpi.w  #'2',d2
        beq     34f
        cmpi.w  #'6',d2
        beq     35f
        cmpi.w  #'-',d2
        beq     36f
        move.w  d2,d1               | anything else stays as it is
        cmpi.w  #0x4B,d0
        bne     32f
        move.w  #0x73,d0            | cursor left, right and home change
        bra     4f
32:     cmpi.w  #0x4D,d0
        bne     37f
        move.w  #0x74,d0
        bra     4f
37:     cmpi.w  #0x47,d0
        bne     4f
        move.w  #0x77,d0
        bra     4f
33:     moveq   #0x0A,d1
        bra     4f
34:     moveq   #0,d1
        bra     4f
35:     moveq   #0x1E,d1
        bra     4f
36:     moveq   #0x1F,d1
4:      move.b  shifts,d2
5:      btst    #K_ALT,d2
        beq     6f
        cmpi.w  #0x02,d0            | number row
        blo     6f
        cmpi.w  #0x0D,d0
        bhi     51f
        addi.w  #0x76,d0
        moveq   #0,d1
        bra     6f
51:     move.w  d1,d2
        ori.w   #0x20,d2
        cmpi.w  #'a',d2
        blo     6f
        cmpi.w  #'z',d2
        bhi     6f
        moveq   #0,d1               | Alternate with a letter: scan code only
6:      swap    d1
        move.w  d0,d1
        swap    d1                  | d1.l = scan:ASCII
        btst    #3,conterm.w
        beq     7f
        moveq   #0,d0
        move.b  shifts,d0
        ror.l   #8,d0
        or.l    d0,d1
put:
7:      lea     key_io,a0
        move.w  IO_TAIL(a0),d0
        addq.w  #4,d0
        cmp.w   IO_SIZE(a0),d0
        blo     8f
        moveq   #0,d0
8:      cmp.w   IO_HEAD(a0),d0
        beq     9f                  | full: the key is lost
        move.l  (a0),a1
        move.l  d1,(a1,d0.w)
        move.w  d0,IO_TAIL(a0)
9:      rts

| void keyboard_play(long key)
| A key as if it had been typed: the scan code in the upper word, the character below.
keyboard_play:
        move.l  4(sp),d1
        move.w  sr,-(sp)
        ori.w   #0x0700,sr
        bsr     put
        move.w  (sp)+,sr
        rts

| long keyboard_after(u16 *place)
| The key that was typed after the place that is noted there, and the place moves on.
| -> 0: none.  A place below 0 becomes where the keys are now.  Nothing is taken away.
keyboard_after:
        move.l  4(sp),a1
        lea     key_io,a0
        moveq   #0,d0
        move.w  (a1),d1
        bpl     1f
        move.w  IO_TAIL(a0),(a1)
        rts
1:      cmp.w   IO_TAIL(a0),d1
        beq     3f
        addq.w  #4,d1
        cmp.w   IO_SIZE(a0),d1
        blo     2f
        moveq   #0,d1
2:      move.w  d1,(a1)
        move.l  (a0),a0
        move.l  (a0,d1.w),d0
3:      rts

restart:
        btst    #K_RSHIFT,d2        | with right Shift: a cold start
        beq     1f
        clr.l   memvalid.w
1:      move.l  0x4F2.w,a0
        move.l  4(a0),a0
        jmp     (a0)

| ---------------------------------------------------------- BIOS devices ---
| Called through the xcon vectors: 4(sp) = device, 6(sp) = character

| long con_stat(void)                       -1 if a key waits
con_stat:
        lea     key_io,a0
        bra     1f
| long midi_stat(void)                      -1 if a byte waits
midi_stat:
        lea     midi_io,a0
1:      moveq   #-1,d0
        move.w  IO_HEAD(a0),d1
        cmp.w   IO_TAIL(a0),d1
        bne     2f
        moveq   #0,d0
2:      rts

| long con_in(void)                         wait for a key
con_in: lea     key_io,a0
        moveq   #4,d2
        bsr     next
        move.l  (a1,d1.w),d0
        move.w  d1,IO_HEAD(a0)
        rts
| long midi_in(void)                        wait for a byte
midi_in:
        lea     midi_io,a0
        moveq   #1,d2
        bsr     next
        moveq   #0,d0
        move.b  (a1,d1.w),d0
        move.w  d1,IO_HEAD(a0)
        rts
| a0 = record, d2 = entry size -> a1 = buffer, d1 = offset of the next entry
next:   move.w  IO_HEAD(a0),d1
1:      cmp.w   IO_TAIL(a0),d1
        beq     1b
        add.w   d2,d1
        cmp.w   IO_SIZE(a0),d1
        blo     2f
        moveq   #0,d1
2:      move.l  (a0),a1
        rts

| void ikbd_out(int device, int byte)       to the keyboard controller; waits its turn
ikbd_out:
        move.w  6(sp),d0
send_ikbd:
        btst    #1,KBD_CTL.w
        beq     send_ikbd
        move.b  d0,KBD_DATA.w
        rts
| void midi_out(int device, int byte)       to the MIDI port; waits its turn
midi_out:
        move.w  6(sp),d0
send_midi:
        btst    #1,MIDI_CTL.w
        beq     send_midi
        move.b  d0,MIDI_DATA.w
        rts

| --------------------------------------------------------- system calls ---
| a0 = arguments, as in traps.s

| void Ikbdws(int count_minus_1, const void *data)
ikbdws: move.w  (a0)+,d1
        move.l  (a0),a1
1:      move.b  (a1)+,d0
        bsr     send_ikbd
        dbra    d1,1b
        rts

| void Midiws(int count_minus_1, const void *data)
midiws: move.w  (a0)+,d1
        move.l  (a0),a1
1:      move.b  (a1)+,d0
        bsr     send_midi
        dbra    d1,1b
        rts

| long Iorec(int device)                    1 keyboard, 2 MIDI; 0 for others
iorec:  move.w  (a0),d1
        move.l  #key_io,d0
        subq.w  #1,d1
        beq     1f
        move.l  #midi_io,d0
        subq.w  #1,d1
        beq     1f
        moveq   #0,d0
1:      rts

| long Keytbl(void *plain, void *shifted, void *caps)   negative keeps
keytbl: lea     tables,a1
        moveq   #3-1,d1
1:      move.l  (a0)+,d0
        bmi     2f
        move.l  d0,(a1)
2:      addq.l  #4,a1
        dbra    d1,1b
        move.l  #tables,d0
        rts

| long Kbshift(int mode)                    negative only asks
kbshift:
        moveq   #0,d0
        move.b  shifts,d0
        move.w  (a0),d1
        bmi     1f
        move.b  d1,shifts
1:      rts

| int Kbrate(int delay, int rate)           in 20 ms steps; negative keeps
kbrate: moveq   #0,d0
        move.w  repeat_rate,d0
        move.w  (a0)+,d1
        bmi     1f
        move.b  d1,repeat_rate
1:      move.w  (a0),d1
        bmi     2f
        move.b  d1,repeat_rate+1
2:      rts

| long Kbdvbase(void)
kbdvbase:
        move.l  #kbd_vectors,d0
        rts

        .include "build/keys.inc"
        .even

        .lcomm  key_io,14
        .lcomm  midi_io,14
        .comm   kbd_vectors,36
        .lcomm  tables,12
        .lcomm  packet_vector,4
        .lcomm  packet_at,4
        .lcomm  packet,8
        .lcomm  packet_left,2
        .lcomm  repeat_left,2
        .lcomm  repeat_key,2
        .lcomm  repeat_rate,2       | delay, rate
        .comm   shifts,2
        .lcomm  key_buffer,256
        .lcomm  midi_buffer,128
