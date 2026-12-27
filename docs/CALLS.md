# System calls

Every call listed here is covered by `test/calls.c`. A call that is not listed is
counted in `unimplemented` with its trap and function number. BIOS and XBIOS then
return the function number, GEMDOS returns -32 (EINVFN), and AES and VDI calls
return with nothing done.

| Trap | Number | Call | Notes |
|---|---|---|---|
| GEMDOS (1) | 0x20 | Super | 0 enters, 1 asks, an old stack goes back |
| | 0x30 | Sversion | reports 0.32, the TOS 2.06 level |
| BIOS (13) | 5 | Setexc | includes the etv_ vectors at 0x100 |
| | 6 | Tickcal | 20 ms |
| | 10 | Drvmap | no drives yet |
| XBIOS (14) | 2, 3, 4 | Physbase, Logbase, Getrez | |
| | 5 | Setscreen | does not reset the console, as there is none yet |
| | 6, 7 | Setpalette, Setcolor | 12-bit STE colours |
| | 13 | Mfpint | |
| | 17 | Random | the documented formula |
| | 26, 27 | Jdisint, Jenabint | |
| | 28, 29, 30 | Giaccess, Offgibit, Ongibit | |
| | 31 | Xbtimer | |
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
