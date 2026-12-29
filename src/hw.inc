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
        .equ    SCU_SYSTEM, 0xFFFF8E01      | Mega STE: which interrupts get through, bit = level
        .equ    SCU_VME,    0xFFFF8E0D      | the same for levels 5 and 6
        .equ    MSTE_CTL,   0xFFFF8E21      | Mega STE cache/clock control
| --- MFP / ACIAs ----------------------------------------------------------
        .equ    MFP_GPIP,   0xFFFFFA01      | b7 = 0 when a mono monitor is attached
        .equ    KBD_CTL,    0xFFFFFC00
        .equ    KBD_DATA,   0xFFFFFC02
        .equ    MIDI_CTL,   0xFFFFFC04
        .equ    MIDI_DATA,  0xFFFFFC06
        .equ    MFP_AER,    0xFFFFFA03
        .equ    MFP_DDR,    0xFFFFFA05
        .equ    MFP_IERA,   0xFFFFFA07      | IERB, IPRx, ISRx, IMRx follow at +2 each
        .equ    MFP_IERB,   0xFFFFFA09
        .equ    MFP_IPRA,   0xFFFFFA0B
        .equ    MFP_ISRA,   0xFFFFFA0F
        .equ    MFP_ISRB,   0xFFFFFA11
        .equ    MFP_IMRA,   0xFFFFFA13
        .equ    MFP_IMRB,   0xFFFFFA15
        .equ    MFP_VR,     0xFFFFFA17
        .equ    MFP_TACR,   0xFFFFFA19
        .equ    MFP_TBCR,   0xFFFFFA1B
        .equ    MFP_TCDCR,  0xFFFFFA1D
        .equ    MFP_TADR,   0xFFFFFA1F
        .equ    MFP_TBDR,   0xFFFFFA21
        .equ    MFP_TCDR,   0xFFFFFA23
        .equ    MFP_TDDR,   0xFFFFFA25
| --- documented system variables ------------------------------------------
        .equ    proc_lives, 0x380           | 0x12345678 = the crash record is valid
        .equ    proc_dregs, 0x384           | d0-d7, a0-a6, ssp
        .equ    proc_enum,  0x3C4           | exception number, in the first byte
        .equ    proc_usp,   0x3C8
        .equ    proc_stk,   0x3CC           | 16 words from the supervisor stack
        .equ    etv_timer,  0x400
        .equ    etv_critic, 0x404
        .equ    etv_term,   0x408
        .equ    memvalid,   0x420
        .equ    memctrl,    0x424
        .equ    phystop,    0x42E
        .equ    _membot,    0x432
        .equ    _memtop,    0x436
        .equ    memval2,    0x43A
        .equ    flock,      0x43E           | the disk controller is in use
        .equ    seekrate,   0x440
        .equ    _bootdev,   0x446
        .equ    _timer_ms,  0x442
        .equ    _fverify,   0x444           | read back what was written to a floppy
        .equ    sshiftmd,   0x44C
        .equ    _v_bas_ad,  0x44E
        .equ    vblsem,     0x452
        .equ    nvbls,      0x454
        .equ    _vblqueue,  0x456
        .equ    colorptr,   0x45A
        .equ    screenpt,   0x45E
        .equ    _vbclock,   0x462
        .equ    _frclock,   0x466
        .equ    hdv_init,   0x46A
        .equ    hdv_bpb,    0x472
        .equ    hdv_rw,     0x476
        .equ    hdv_boot,   0x47A
        .equ    hdv_mediach,0x47E
        .equ    conterm,    0x484           | b0 click, b1 repeat, b2 bell, b3 report shifts
        .equ    _nflops,    0x4A6
        .equ    _hz_200,    0x4BA
        .equ    _drvbits,   0x4C2
        .equ    _dskbufp,   0x4C6
        .equ    memval3,    0x51A
        .equ    xconstat,   0x51E           | eight vectors each
        .equ    xconin,     0x53E
        .equ    xcostat,    0x55E
        .equ    xconout,    0x57E
        .equ    _longframe, 0x59E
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
