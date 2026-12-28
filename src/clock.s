| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - date and time, for the GEMDOS and XBIOS calls and for files
|
| Kept in steps of two seconds, like the times of files, and brought up to date
| from the 200 Hz counter only when somebody asks.  It starts on the day the ROM
| was made, at midnight; nothing reads a battery clock yet.

        .include "src/hw.inc"
        .text
        .globl  clock_init,clock_now,tgetdate,tsetdate,tgettime,tsettime,settime,gettime

        .equ    STEP,       400             | ticks in two seconds
        .equ    DAY,        43200           | steps in a day

| void clock_init(void)
clock_init:
        move.w  _rom+30,today               | the date in the ROM's header
        clr.l   steps
        clr.l   counted
        rts

| -> d0 = time in the high word, date in the low one, both as in a folder
| changes d1-d2/a0
clock_now:
        move.l  _hz_200.w,d1
        move.l  d1,d0
        sub.l   counted,d0
1:      cmpi.l  #DAY*STEP,d0
        blo     2f
        subi.l  #DAY*STEP,d0
        movem.l d0-d1,-(sp)
        bsr     next_day
        movem.l (sp)+,d0-d1
        bra     1b
2:      divu    #STEP,d0
        moveq   #0,d2
        move.w  d0,d2                       | steps gone by
        clr.w   d0
        swap    d0
        sub.l   d0,d1                       | ticks left over count next time
        move.l  d1,counted
        add.l   steps,d2
        cmpi.l  #DAY,d2
        blo     3f
        subi.l  #DAY,d2
        move.l  d2,-(sp)
        bsr     next_day
        move.l  (sp)+,d2
3:      move.l  d2,steps
        divu    #1800,d2                    | hours
        move.w  d2,d0
        clr.w   d2
        swap    d2
        divu    #30,d2                      | minutes, and steps in the minute
        lsl.w   #6,d0
        or.w    d2,d0
        lsl.w   #5,d0
        swap    d2
        or.w    d2,d0
        swap    d0
        move.w  today,d0
        rts

| changes d0-d2/a0
next_day:
        move.w  today,d0
        bsr     month_length
        moveq   #31,d2
        and.w   d0,d2
        cmp.w   d1,d2
        bhs     1f
        addq.w  #1,d0
        bra     3f
1:      andi.w  #0xFFE0,d0
        move.w  d0,d2
        andi.w  #0x01E0,d2
        cmpi.w  #12<<5,d2
        bne     2f
        addi.w  #4<<5,d0                    | December: 12 + 4 carries into the year
2:      addi.w  #(1<<5)+1,d0
3:      move.w  d0,today
        rts

| d0.w = date -> d1.w = days in its month, 0 if there is no such month
| changes d2/a0
month_length:
        move.w  d0,d2
        lsr.w   #5,d2
        andi.w  #15,d2
        moveq   #0,d1
        move.b  lengths(pc,d2.w),d1
        cmpi.w  #2,d2
        bne     1f
        move.w  d0,d2
        andi.w  #3<<9,d2
        bne     1f
        move.w  d0,d2
        andi.w  #0xFE00,d2
        cmpi.w  #120<<9,d2                  | 2100 is no leap year
        beq     1f
        moveq   #29,d1
1:      rts
lengths:
        .byte   0,31,28,31,30,31,30,31,31,30,31,30,31,0,0,0

| d0.w = date -> eq if there is such a day   changes d1-d2/a0
check_date:
        bsr     month_length
        moveq   #31,d2
        and.w   d0,d2
        beq     8f
        cmp.w   d2,d1
        blo     8f
        moveq   #0,d1
        rts
8:      moveq   #-1,d1
        rts

| d0.w = time -> eq if there is one, d2.l = in steps     changes d1
check_time:
        move.w  d0,d2
        lsr.w   #8,d2
        lsr.w   #3,d2
        cmpi.w  #24,d2
        bhs     8b
        mulu    #1800,d2
        move.w  d0,d1
        lsr.w   #5,d1
        andi.w  #63,d1
        cmpi.w  #60,d1
        bhs     8b
        mulu    #30,d1
        add.l   d1,d2
        moveq   #31,d1
        and.w   d0,d1
        cmpi.w  #30,d1
        bhs     8b
        add.l   d1,d2
        moveq   #0,d1
        rts

| unsigned Tgetdate(void)                   years since 1980, month, day: 7, 4, 5 bits
tgetdate:
        bsr     clock_now
        andi.l  #0xFFFF,d0
        rts
| unsigned Tgettime(void)                   hours, minutes, seconds / 2: 5, 6, 5 bits
tgettime:
        bsr     clock_now
        clr.w   d0
        swap    d0
        rts

| int Tsetdate(unsigned date)               0, or -1 if there is no such day
tsetdate:
        move.w  (a0),-(sp)
        bsr     clock_now                   | so that days gone by are not added to it
        move.w  (sp)+,d0
        bsr     check_date
        bne     8f
        move.w  d0,today
        moveq   #0,d0
        rts
8:      moveq   #-1,d0
        rts
| int Tsettime(unsigned time)
tsettime:
        move.w  (a0),-(sp)
        bsr     clock_now
        move.w  (sp)+,d0
        bsr     check_time
        bne     8b
        move.l  d2,steps
        move.l  _hz_200.w,counted
        moveq   #0,d0
        rts

| void Settime(unsigned long date_time)     date in the high word
settime:
        move.l  a0,-(sp)
        bsr     tsetdate
        move.l  (sp)+,a0
        addq.l  #2,a0
        bra     tsettime
| unsigned long Gettime(void)
gettime:
        bsr     clock_now
        swap    d0
        rts

        .lcomm  today,2
        .lcomm  steps,4                     | since midnight
        .lcomm  counted,4                   | ticks that are in `steps`
