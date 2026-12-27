| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - hardware registers, system variables and memory layout

| --- MMU / shifter -------------------------------------------------------
        .equ    MMU_CONF,   0xFFFF8001      | b3-2 bank 0, b1-0 bank 1 (0=128K 1=512K 2=2M)
        .equ    VBASE_HI,   0xFFFF8201
        .equ    VBASE_MID,  0xFFFF8203
        .equ    VBASE_LO,   0xFFFF820D      | STE only
        .equ    SYNCMODE,   0xFFFF820A      | b1: 0=60Hz 1=50Hz
        .equ    PALETTE,    0xFFFF8240
        .equ    SHIFTMODE,  0xFFFF8260      | 0=320x200x4 1=640x200x2 2=640x400x1
| --- sound chip (port A holds the floppy select lines) ---------------------
        .equ    PSG_SEL,    0xFFFF8800
        .equ    PSG_DATA,   0xFFFF8802
| --- presence probes ------------------------------------------------------
        .equ    DMASND,     0xFFFF8901      | STE DMA sound
        .equ    MSTE_CTL,   0xFFFF8E21      | Mega STE cache/clock control
| --- MFP / ACIAs ----------------------------------------------------------
        .equ    MFP_GPIP,   0xFFFFFA01      | b7 = 0 when a mono monitor is attached
        .equ    KBD_CTL,    0xFFFFFC00
        .equ    KBD_DATA,   0xFFFFFC02
        .equ    MIDI_CTL,   0xFFFFFC04
| --- documented system variables ------------------------------------------
        .equ    memvalid,   0x420
        .equ    memctrl,    0x424
        .equ    phystop,    0x42E
        .equ    _membot,    0x432
        .equ    _memtop,    0x436
        .equ    memval2,    0x43A
        .equ    _v_bas_ad,  0x44E
        .equ    memval3,    0x51A
        .equ    MAGIC1,     0x752019F3
        .equ    MAGIC2,     0x237698AA
        .equ    MAGIC3,     0x5555AAAA
| --- boot memory layout ---------------------------------------------------
        .equ    STACKTOP,   0x10000
        .equ    SCREEN,     0x10000
        .equ    LOWEND,     0x18000         | everything below is proven before use
        .equ    CHUNK,      0x4000          | bytes tested between UI/keyboard polls
| --- colours --------------------------------------------------------------
        .equ    C_BG,0
        .equ    C_TEXT,1
        .equ    C_DIM,2
        .equ    C_PCB,3
        .equ    C_CHIP,4
        .equ    C_PASS,5
        .equ    C_FAIL,6
        .equ    C_PIN,7
        .equ    C_WRITE,8
        .equ    C_MARCH,9
