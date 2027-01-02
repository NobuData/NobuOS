# NobuOS
Vanity OS for the Atari ST

NobuOS is a hyper-optimized, from-scratch replacement for the standard Atari TOS,
with emphasis on using the Blitter as much as possible, along with
Assembler-optimized system calls.

> [!IMPORTANT]
> **This ROM will not operate in an Atari ST model without a Blitter. Blitter is required for this ROM.**

A from-scratch operating system ROM for the Atari STE. The aim is to be the
fastest OS the hardware can run while still running GEM programs.

**Status: milestone 35.** The ROM boots, tests RAM, starts its clocks, and answers its
first 144 system calls and 65 VDI calls, which fill areas, also from a point to an edge,
draw round shapes, arcs, markers and wide lines, and write text in three sizes and four
directions, with effects. It has a VT52 console, a keyboard and a mouse, reads and
writes floppies, and hard disks on the ACSI port, and starts TOS programs from them,
those in the AUTO folder first. The AES gives them events and messages, resource files,
objects, a menu bar, dialogs, alerts, a file selector and windows, with desk accessories
beside them. A desktop with a dock shows the drives and what is on them, and starts
programs. Files and folders are copied and moved with the mouse, and renamed in place;
it makes folders and formats floppies. What is thrown away goes to a trash can first.
System Settings, in the first menu of every program, change the mouse, the colors, the
resolution and more, and keep it in a file. Documents open with the program named for
their kind, and the windows are back after a restart. See
[docs/CALLS.md](docs/CALLS.md) for what works, and
[the plan](https://github.com/NobuData/NobuOS/issues/24) for what comes next.

**[Try it in your browser](https://nobudata.github.io/NobuOS/)**: the newest ROM in an
emulated STE. It is made by [web/build.sh](web/README.md). The page also has the ROM and its hard
disk image as downloads; the folder `TESTS` on that disk is a [test suite](#tests) that
checks the ROM on the machine it is run on.

## Build and run

    make          # build/nobuos.img, 256 KB at $E00000
    make run      # starts Hatari as a 4 MB STE

Needs Python 3 and an m68k GNU toolchain. The default is Ubuntu's
`gcc-14-m68k-linux-gnu`; for another one use e.g. `make CROSS=m68k-elf- GCCVER=`.

## Boot RAM test

| Input | Effect |
|---|---|
| none | Quick test: one address pattern over all RAM, then clear |
| Shift, at power-on or during the first two passes | Thorough test, 10 passes |
| any other key | Skip the rest, then clear |
| warm reset | No test; RAM above $18000 is kept |

The quick test checks every cell with one value (0 or 1). The thorough test
checks both values, a checkerboard, and a march up and down.

Each drawn chip is one data bit, D15 on the left. Real SIMMs may use fewer,
wider chips, so trust the SIMM rather than the chip. The first 96 KB hold the
screen and stack, so they are proven first, without using RAM. If that fails the
screen turns a solid color:

| Color | Meaning |
|---|---|
| blue | no RAM in bank 0 |
| red | bank 0, D15-8 SIMM |
| yellow | bank 0, D7-0 SIMM |
| magenta | both bank 0 SIMMs |
| white | unexpected exception |

## Source

| File | Contents |
|---|---|
| `src/boot.s` | reset, bank sizing, low-memory proof, CPU detection |
| `src/memtest.s` | the per-byte test loops, with cycle counts |
| `src/except.s` | exception vectors, crash record |
| `src/irq.s` | 200 Hz clock, vertical blank and its queue |
| `src/traps.s` | trap entry and the system calls |
| `src/blit.s` | Blitter rectangle fill, block copy and text |
| `src/keyboard.s` | keyboard, mouse packets, MIDI input, key repeat |
| `src/console.s` | VT52 console |
| `src/bconio.s` | BIOS and GEMDOS character calls |
| `src/memory.s` | Malloc, Mfree, Mshrink, and Blitter clears and copies |
| `src/process.s` | Pexec, Pterm, Ptermres and the program loader |
| `programs/` | the desktop, which is a program inside the ROM, a benchmark, a notes program, one that reads a text, one that draws shapes, one that shows events, one that shows objects, one with a menu, one with dialogs, one with windows, a clock that is an accessory, and one for the AUTO folder |
| `src/vdi.s` | VDI: workstations, attributes, clipping, and the drawing calls |
| `src/shapes.s` | VDI: filled areas and round shapes |
| `src/text.s` | VDI: text in another size, with effects, in a direction, or spread out |
| `src/line.s` | lines: the Blitter for level and upright ones, CPU loops for the rest |
| `src/mouse.s` | mouse position, buttons and pointer |
| `src/floppy.s` | the floppy controller, and the BIOS disk calls |
| `src/hard.s` | hard disks on the ACSI port, and their partitions |
| `src/cache.s` | disk cache |
| `src/gem.s`, `src/aes.c` | AES: programs, messages and events |
| `src/objects.c`, `src/resources.c`, `src/menu.c` | AES: objects, resource files, the menu bar |
| `src/forms.c`, `src/selector.c` | AES: dialogs and alerts, the file selector |
| `src/windows.c` | AES: windows |
| `programs/copy.h` | copying and moving, without the screen: the desktop and the tests use it |
| `src/settings.c`, `programs/settings.h` | System Settings and their file |
| `programs/format.h` | formatting floppies, in the same way |
| `src/shell.c` | AES: AUTO programs, accessories, the desktop and what it starts |
| `src/files.s` | folders, paths and files |
| `src/clock.s` | date and time |
| `src/system.c` | system variables, cookie jar, screen placement |
| `src/crash.c` | the crash screen |
| `src/video.s` | boot display, color and mono |
| `src/ramtest.c` | layout, test sequence, keyboard |
| `tools/icons.txt`, `tools/font*.txt`, `tools/mouse.txt`, `tools/logo.txt`, `tools/alerts.txt` | icons, letters, mouse shapes, the logo and the pictures of alerts, drawn in text |
| `tools/mkrsc.py` | makes resource files |
| `web/` | the page that runs the ROM in a browser |
| `tools/shot.sh` | headless Hatari screenshot |

Rule of thumb: assembly where every byte, call or interrupt passes through; C
elsewhere. The build fails if GCC emits anything newer than a 68000 instruction.

## Drawing rule

VDI drawing goes through the Blitter wherever the Blitter can do the job. The CPU
sets it up and handles only what it cannot do.

The Blitter runs in hog mode, in slices of under a millisecond with interrupts
served in between. Rectangle fills in low resolution, in 8 MHz cycles, against a
careful general CPU version (`test/cpufill.s`):

| Fill | CPU | Blitter | |
|---|---|---|---|
| 8x8, black or white | 2,100 | 1,180 | 1.8x |
| 8x8, other colors | 2,100 | 1,624 | 1.3x |
| 60x10, solid | 5,148 | 2,412 | 2.1x |
| 160x100, solid | 58,340 | 22,464 | 2.6x |
| 160x100, pattern | 80,724 | 22,632 | 3.6x |
| 320x200, solid | 159,908 | 66,824 | 2.4x |
| 320x200, XOR | 299,076 | 130,824 | 2.3x |

One exception: a whole-screen clear written specially for the CPU, with 13
registers per `movem`, takes about as long as the Blitter.

Copies, against `test/cpucopy.s`:

| Copy | CPU | Blitter | |
|---|---|---|---|
| 16x16 icon to any position | 11,788 | 3,392 | 3.5x |
| 160x100 window, 3 pixels right and 1 down | 228,024 | 40,788 | 5.6x |
| 160x100 window, same bit position | 79,576 | 40,788 | 2.0x |
| 320x192 scroll by 8 lines | 226,504 | 126,376 | 1.8x |

Text in the 8x8 font, against `test/cputext.s`. The CPU version handles only its
best case, letters on a byte edge; the Blitter takes the same time at any position:

| Letters | CPU | Blitter | |
|---|---|---|---|
| 1 | 1,432 | 2,124 | 0.7x |
| 2 | 2,216 | 2,372 | 0.9x |
| 5 | 4,576 | 2,964 | 1.5x |
| 10 | 8,504 | 4,084 | 2.1x |
| 40 | 32,084 | 10,112 | 3.2x |

The CPU sets a whole string side by side in memory and the Blitter draws it in one
go. For one or two letters on a byte edge the CPU alone would be faster.

On the large copies the Blitter spends 94 to 97% of the time moving data. Small
shapes are where setup still costs more than drawing.

File data moves the same way. Between the disk cache and a program the Blitter copies
a word every 8 cycles, also when one address is odd and the other even: it reads the
words the bytes are in and shifts them by eight bits. Fread of 8,000 bytes that are in
the cache, calls per second on an 8 MHz STE:

| Fread 8,000 bytes | CPU, a byte at a time | Blitter | |
|---|---|---|---|
| to an even address | | 126 | |
| to an odd address | 28 | 129 | 4.6x |

New sectors are cleared by the Blitter too, in less than half the time of a CPU loop.

## Tests

    make B=build/test TESTS=1 && python3 tools/runtests.py [-v]

boots a test ROM in Hatari as eight machines (512 KB to 4 MB, mono, Mega STE, 68010
and 68030), checks every system call, compares all drawing pixel by pixel, and
compares the console with a simple model after hundreds of random strings. The floppies
that were written are then checked on the host: no damage, and the right contents in
every file. Everything is tested in low, medium and high resolution.

Hatari cannot write whole tracks to a disk image, so formatting is only tested with a Hatari
that has [web/hatari.patch](web/hatari.patch), like the one on the page. `HATARI=` names the
program to use; build.sh in the same folder says which version the patch is for.

    python3 tools/mkdisk.py disk.st PROGRAM.PRG   # a floppy image with your files
    python3 tools/checkdisk.py disk.st            # what is on it, and is it damaged?

    make build/show.prg build/show.rsc            # a program that shows the objects
    make build/menus.prg build/menus.rsc          # one with a menu
    make build/dialogs.prg build/dialogs.rsc      # dialogs, alerts, the file selector
    make build/panes.prg build/panes.rsc          # windows
    make build/clock.acc build/memory.prg         # an accessory; one for the AUTO folder

    make suite                            # build/suite: CALLS, VDI, FILES and AES.TOS

builds the test suite: the system call, drawing, file and AES tests as programs, which
check the ROM of the machine they are started on. Nothing of them is in the ROM. They are in
the folder `TESTS` of the hard disk image that the [web page](https://nobudata.github.io/NobuOS/)
runs and offers as a download, with a [README](test/SUITE.txt) that says what each one does.
CALLS.TOS checks what every TOS has to do, so it also runs on another TOS, to check the
tests themselves. Each program saves its list of results beside itself.

    make build/bench.prg                  # time the system calls, on any TOS
    make B=build/bench PROGRAM=bench      # the same as a ROM

    make B=build/crash CRASH=illegal      # show the crash screen

Faults can be planted to test the RAM test:


    make B=build/bad FAULT_ADDR=0x2A1234 FAULT_BITS=0x0400 [FAULT_PASS=n]
    make B=build/low FAULT_LOW=0x0001

## Provenance

Written from public hardware and system-variable documentation. No Atari TOS or
EmuTOS code; please keep contributions free of both.

Mono screens use the Atari ST 8x16 system font, from a BSD-licensed conversion.
Color screens use an 8x8 font drawn for NobuOS to match it. See `NOTICE`.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Performance work, AI-assisted work and reports
from real hardware are all welcome.

## License

Apache License 2.0. See `LICENSE` and `NOTICE`.
