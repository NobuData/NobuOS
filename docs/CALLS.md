# System calls

Every call listed here is covered by `test/calls.c`, `test/console.c` or
`test/programs.c`. A call that is not listed is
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
