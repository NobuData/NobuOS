# System calls

Every call listed here is covered by `test/calls.c`, `test/console.c`,
`test/programs.c` or `test/vdi.c`. A call that is not listed is
counted in `unimplemented` with its trap and function number. BIOS and XBIOS then
return the function number, GEMDOS returns -32 (EINVFN), and AES and VDI calls
return with nothing done.

| Trap | Number | Call | Notes |
|---|---|---|---|
| GEMDOS (1) | 0x00, 0x4C | Pterm0, Pterm | everything the program allocated is freed |
| | 0x01, 0x02 | Cconin, Cconout | |
| | 0x06 | Crawio | |
| | 0x07, 0x08 | Crawcin, Cnecin | Control-C ends the program in Cnecin, as in Cconin and Cconrs |
| | 0x09 | Cconws | runs of text go through the Blitter |
| | 0x0A | Cconrs | Backspace, Delete, Control-X, Return, Control-J |
| | 0x0B, 0x10 | Cconis, Cconos | |
| | 0x20 | Super | 0 enters, 1 asks, an old stack goes back |
| | 0x30 | Sversion | reports 0.32, the TOS 2.06 level |
| | 0x31 | Ptermres | |
| | 0x48, 0x49, 0x4A | Malloc, Mfree, Mshrink | up to 256 blocks |
| | 0x4B | Pexec | modes 4 to 7; 0 and 3 return -33 (EFILNF) until there are files |
| BIOS (13) | 1, 2, 3, 8 | Bconstat, Bconin, Bconout, Bcostat | console, MIDI, keyboard controller, raw console; no printer or serial port yet |
| | 5 | Setexc | includes the etv_ vectors at 0x100 |
| | 6 | Tickcal | 20 ms |
| | 10 | Drvmap | no drives yet |
| | 11 | Kbshift | |
| XBIOS (14) | 2, 3, 4 | Physbase, Logbase, Getrez | |
| | 5 | Setscreen | a new resolution clears the screen and resets the console |
| | 6, 7 | Setpalette, Setcolor | 12-bit STE colors |
| | 12, 25 | Midiws, Ikbdws | |
| | 13 | Mfpint | |
| | 14 | Iorec | keyboard and MIDI only |
| | 16, 24 | Keytbl, Bioskeys | US layout |
| | 17 | Random | the documented formula |
| | 21 | Cursconf | |
| | 26, 27 | Jdisint, Jenabint | |
| | 28, 29, 30 | Giaccess, Offgibit, Ongibit | |
| | 31 | Xbtimer | |
| | 34, 35 | Kbdvbase, Kbrate | |
| | 37 | Vsync | |
| | 38 | Supexec | |
| | 64 | Blitmode | records the setting; nothing uses it yet |

Also running: the 200 Hz clock (`_hz_200`), `etv_timer` at 50 Hz, the VBL counters
and queue, `colorptr`, `screenpt`, and a cookie jar with `_CPU`, `_VDO`, `_SND`
and `_MCH`.

## Convention

A trap points a0 at the caller's arguments and jumps through a table. Nothing is
copied or saved, so a call may change d0-d2/a0-a2 and must keep the rest. Supexec
saves the rest itself, because it runs code that does not know this rule. The
round trip, including the caller's own push and clean-up, is 220 cycles in Hatari.

The entry code comes in two versions, for the 6-byte exception frame of the 68000
and the 8-byte frame of later CPUs. The right one is installed at boot.

## VDI

Trap 2 with d0 = 115 and the parameter block in d1.

| Opcode | Call | Notes |
|---|---|---|
| 1, 2, 3 | v_opnwk, v_clswk, v_clrwk | the screen in its current resolution |
| 100, 101 | v_opnvwk, v_clsvwk | up to 32 workstations; closed when their program ends |
| 102 | vq_extnd | reports only what there is |
| 129 | vs_clip | |
| 32 | vswr_mode | replace, transparent, XOR, reverse transparent |
| 23, 24, 25, 104, 112 | vsf_interior, vsf_style, vsf_color, vsf_perimeter, vsf_udpat | 24 patterns and 12 hatches, drawn for NobuOS; user patterns have one plane |
| 6 | v_pline | one pixel wide |
| 15, 17, 113 | vsl_type, vsl_color, vsl_udsty | dashes go on around corners |
| 16, 108, 35 | vsl_width, vsl_ends, vql_attributes | the width is always 1, so arrows are kept but not drawn |
| 122, 123, 111 | v_show_c, v_hide_c, vsc_form | |
| 124, 128 | vq_mouse, vq_key_s | |
| 125, 126, 127, 118 | vex_butv, vex_motv, vex_curv, vex_timv | put back if their program ends |
| 114 | vr_recfl | |
| 11, 1 | v_bar | the other shapes of opcode 11 are not there yet |
| 109, 121 | vro_cpyfm, vrt_cpyfm | screen and memory, all 16 operations; copies to memory are not clipped |
| 8 | v_gtext | at any pixel position |
| 22, 39 | vst_color, vst_alignment | |
| 12, 107, 13, 21, 106 | vst_height, vst_point, vst_rotation, vst_font, vst_effects | one font in one size, upright and plain: they return that |
| 116, 117, 131 | vqt_extent, vqt_width, vqt_fontinfo | |
| 37, 38 | vqf_attributes, vqt_attributes | |
| 14, 26 | vs_color, vq_color | 4096 colors; no effect on a mono monitor |

Every shape is clipped before the Blitter is set up, so hidden parts cost nothing. The
check takes about 100 cycles when nothing is hidden. Letters at the edge of the
rectangle are cut by the Blitter's edge masks in the same single pass. Cycles in
Hatari, low resolution, including the trap:

| Call | Cycles |
|---|---|
| 320 x 100 rectangle, all visible | 35,124 |
| the same, 90% hidden | 5,496 |
| the same, all hidden | 944 |
| 40 letters, all visible | 13,288 |
| the same, cut at the top | 12,172 |
| the same, half of them hidden | 8,132 |
| the same, all hidden | 1,004 |

### Lines

Level and upright lines are rectangles one pixel wide, so the Blitter draws them,
dashes included. It cannot draw slanted lines, so the CPU does, with a loop for every
color. Shallow lines are drawn a run of pixels at a time. Blitter runs were measured
too: they would save a few percent, and only on lines that are almost level.

| Line, low resolution | Cycles |
|---|---|
| level, 320 pixels | 2,388 |
| upright, 200 pixels | 8,564 |
| 45 degrees, 200 pixels | 24,516 |
| 320 x 100 | 28,892 |
| 320 x 20 | 8,624 |

These are without the 1,000 or so cycles of the VDI call.

### Mouse

The pointer moves at the start of the vertical blank, before the beam reaches it. The
CPU draws it, because the interrupted program may be setting up the Blitter. As on TOS,
a program hides the pointer before it draws where the pointer may be.

## Memory and programs

The records of the memory blocks are kept in the system's own memory, as in TOS, so
a program that writes past its memory cannot damage them. Each block has an owner.
When a program ends, in any way, what it owns is freed.

Blocks form a list in address order, so a freed block joins its free neighbors at
once. Malloc looks only at free blocks, and Mfree finds a block through a hash table.
The time does not depend on the number of blocks in use (cycles in Hatari, including
the trap, with one free block):

| Blocks in use | Malloc | Mfree | Malloc, one plain list | Mfree, one plain list |
|---|---|---|---|---|
| 2 | 786 | 864 | 790 | 912 |
| 10 | 786 | 864 | 1,238 | 2,064 |
| 50 | 786 | 864 | 3,478 | 7,824 |
| 200 | 786 | 864 | 11,878 | 29,424 |

A program starts in user mode with its base page at 4(sp), all of its registers
clear, and the largest free block. If its main routine just returns, it ends with 0.

## Console

Print whole strings where you can: 39 letters take about 15,300 cycles with one
Cconws and 93,900 with 39 Cconout calls (low resolution, Hatari), because a string
goes to the Blitter as one run.

VT52, 40 columns in low resolution and 80 in medium and high, 25 rows. All the
usual codes work: ESC A B C D E H I J K L M Y b c d e f j k l o p q v w. Long lines
wrap from the start; ESC w turns that off. The font has characters 32 to 127 only;
others show as spaces.

Devices go through the documented vectors at 0x51E, so programs can replace them.
