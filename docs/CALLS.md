# System calls

Every call listed here is covered by `test/calls.c`, `test/console.c`,
`test/programs.c`, `test/files.c`, `test/events.c` or `test/vdi.c`. A call that is not listed is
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
| | 0x0E, 0x19 | Dsetdrv, Dgetdrv | |
| | 0x1A, 0x2F | Fsetdta, Fgetdta | |
| | 0x20 | Super | 0 enters, 1 asks, an old stack goes back |
| | 0x30 | Sversion | reports 0.32, the TOS 2.06 level |
| | 0x31 | Ptermres | |
| | 0x2A, 0x2B, 0x2C, 0x2D | Tgetdate, Tsetdate, Tgettime, Tsettime | the clock starts on the day the ROM was made |
| | 0x36, 0x3B, 0x47 | Dfree, Dsetpath, Dgetpath | |
| | 0x39, 0x3A | Dcreate, Ddelete | a folder that a running program is in cannot be deleted |
| | 0x3C, 0x41 | Fcreate, Fdelete | not a file that is open |
| | 0x3D, 0x3E, 0x3F, 0x42 | Fopen, Fclose, Fread, Fseek | up to 40 open files; CON: AUX: PRN: too |
| | 0x40 | Fwrite | fewer bytes than asked for if the disk is full; -36 (EACCDN) if the file was opened for reading |
| | 0x43, 0x57 | Fattrib, Fdatime | a folder can be hidden: $12, with the bit for folders |
| | 0x56 | Frename | files and folders also into another folder of the same drive |
| | 0x45, 0x46 | Fdup, Fforce | |
| | 0x4E, 0x4F | Fsfirst, Fsnext | |
| | 0x48, 0x49, 0x4A | Malloc, Mfree, Mshrink | up to 256 blocks |
| | 0x4B | Pexec | modes 0, 3, 4, 5, 6 and 7 |
| BIOS (13) | 1, 2, 3, 8 | Bconstat, Bconin, Bconout, Bcostat | console, MIDI, keyboard controller, raw console; no printer or serial port yet |
| | 4, 7, 9 | Rwabs, Getbpb, Mediach | through the hdv_ vectors |
| | 5 | Setexc | includes the etv_ vectors at 0x100 |
| | 6 | Tickcal | 20 ms |
| | 10 | Drvmap | |
| | 11 | Kbshift | |
| XBIOS (14) | 2, 3, 4 | Physbase, Logbase, Getrez | |
| | 5 | Setscreen | a new resolution clears the screen and resets the console |
| | 6, 7 | Setpalette, Setcolor | 12-bit STE colors |
| | 8, 9, 19, 41 | Floprd, Flopwr, Flopver, Floprate | |
| | 10 | Flopfmt | up to 10 sectors in a track; takes an interleave, or a list with the order |
| | 18 | Protobt | |
| | 42, 43 | Dmaread, Dmawrite | devices 0 to 7, on the ACSI port |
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
| | 200 | Ikbdin | NobuOS only: a byte as if from the keyboard controller; see below |

Also running: the 200 Hz clock (`_hz_200`), `etv_timer` at 50 Hz, the VBL counters
and queue, `colorptr`, `screenpt`, and a cookie jar with `NOBU`, `_CPU`, `_VDO`, `_SND`
and `_MCH`.

`long Ikbdin(int byte)`, XBIOS 200, is NobuOS's own, for programs that test others by
working the mouse and the keys. The byte, 0 to 255, is taken as if the keyboard controller
had sent it: the codes of keys going down and up, and the packets of the mouse and the
joysticks. A negative number sends nothing. It returns where the mouse pointer is then, x in
the upper word and y in the lower, and it may be called from an interrupt. On a TOS without
it XBIOS returns 200, the number of the call. AES.TOS of the test suite uses it.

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
| 102 | vq_extnd | reports only what there is; 512 corners for a filled area |
| 129 | vs_clip | |
| 32 | vswr_mode | replace, transparent, XOR, reverse transparent |
| 23, 24, 25, 104, 112 | vsf_interior, vsf_style, vsf_color, vsf_perimeter, vsf_udpat | 24 patterns and 12 hatches, drawn for NobuOS; user patterns have one plane |
| 6 | v_pline | any odd width to 127; see Lines |
| 15, 17, 113 | vsl_type, vsl_color, vsl_udsty | dashes go on around corners |
| 16, 108, 35 | vsl_width, vsl_ends, vql_attributes | an even width is one less; ends are cut off, arrows or round |
| 7 | v_pmarker | dot, plus, star, square, diagonal cross, diamond |
| 18, 19, 20, 36 | vsm_type, vsm_height, vsm_color, vqm_attributes | odd heights from 1 to 199; a type there is not is the star |
| 122, 123, 111 | v_show_c, v_hide_c, vsc_form | |
| 124, 128 | vq_mouse, vq_key_s | |
| 125, 126, 127, 118 | vex_butv, vex_motv, vex_curv, vex_timv | put back if their program ends |
| 114 | vr_recfl | |
| 11, 1 | v_bar | |
| 11, 2 and 3 | v_arc, v_pieslice | angles in tenths of a degree, against the clock from the right; the same angle twice is all the way round |
| 11, 6 and 7 | v_ellarc, v_ellpie | |
| 11, 4 and 5 | v_circle, v_ellipse | a circle is as round as the monitor shows it; see below |
| 11, 8 and 9 | v_rbox, v_rfbox | the outline is always solid |
| 9 | v_fillarea | up to 512 corners |
| 103 | v_contourfill | from a point to a color, or as far as the color there goes; see Filling from a point |
| 105 | v_get_pixel | |
| 109, 121 | vro_cpyfm, vrt_cpyfm | screen and memory, all 16 operations; copies to memory are not clipped |
| 8 | v_gtext | at any pixel position |
| 22, 39 | vst_color, vst_alignment | |
| 12, 107 | vst_height, vst_point | three sizes: 6 x 6, 8 x 8 and 8 x 16; see Text |
| 13, 106 | vst_rotation, vst_effects | right, up, left or down; bold, light, slanted, underlined, outlined |
| 21 | vst_font | there is one font: it returns 1 |
| 11 (10) | v_justified | spreads after spaces, or after every letter |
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

### Filled areas and round shapes

Both kinds of shape are worked out a row at a time, and every row is drawn like a rectangle:
clipped first, then filled with the pattern, the color and the writing mode. No pixel is
drawn twice, so XOR works.

- A **filled area** takes, in every row, the pixels from one crossing with its outline to
  the next. A crossing is the pixel nearest to where the line is in that row. The rows go
  from the highest corner to the one above the lowest. With vsf_perimeter the outline is
  drawn afterwards, with lines in the fill color. Each side is divided once and then steps
  from row to row with additions.
- A **round shape** is a rectangle with quarters of an ellipse at its corners; for a circle
  and an ellipse the rectangle is one pixel. A pixel belongs to the ellipse if its middle is
  inside the one that is half a pixel larger all around, so a radius of 6 gives 13 pixels,
  with a flat run at each end. Its outline is every pixel of it that has a neighbor outside, above,
  below, left or right. The corners of v_rbox and v_rfbox are 5 columns of 320 wide and 10
  of 640, and as high as that looks.
- The radius of a circle counts columns; its rows come from the size of a pixel, 338 by 372
  micrometers in low resolution, 169 by 372 in medium, and square in high.
- An **arc** is a line through points on the ellipse, and a **pie** is the filled area with
  those points and the middle as its corners. So an arc has the type of the line, dashes
  and all, and a pie the pattern and the outline of a filled area. All the way round there
  are 16 steps and one more for every two pixels of the larger radius, at most 120; the
  line is then nowhere a fifth of a pixel from the ellipse. The points come from a table
  of sines for every tenth of a degree. A pie all the way round is not quite the pixels of
  v_circle, and it has a line from the middle to the right.
- Coordinates may be from -16383 to 16383, and a radius up to 1023. A side of an outline,
  like any line, may be 16383 pixels long.
- The sides of a filled area are kept in 8 KB below `_membot`, which no program gets.

A shape asks for many single rows with the same color, mode and pattern. What they share
is worked out once (`rows_begin` in `src/blit.s`); each row then only clips, finds its
place and writes (`rows_span`). When a shape replaces or turns what is there, which is
nearly always, the CPU writes the row, two planes at a time: setting up the Blitter for
every plane of every row took longer than the rows. The other two modes still go to the
Blitter row by row, and so do rectangles, which have many rows that are alike.

Calls per second in Hatari, low resolution, with BENCH.PRG:

| Call | Row by row | Shared | |
|---|---|---|---|
| circle, radius 8 | 245 | 352 | 1.4x |
| circle, radius 50 | 40 | 60 | 1.5x |
| ellipse 300 x 180, pattern | 7 | 13 | 1.9x |
| round box 120 x 80 | 191 | 234 | 1.2x |
| triangle 200 x 160 | 17 | 24 | 1.4x |
| pie, radius 50, a quarter | | 52 | |
| arc, radius 50, all round | | 60 | |

SHAPES.TOS draws 600 shapes of all kinds in 4.29 seconds instead of 6.10.

What is left: about a third of a circle's time is working out its rows, with numbers of 64
bits that small circles do not need; the two rows above and below the middle are alike and
could share more; an outline beside a pattern takes three pieces for each row; and the
outline of a filled area is drawn with slanted lines, which cost the most.

A single row of a rectangle or a line, up to about 160 pixels in low resolution, is drawn
by the CPU as well (2,988 rectangles of 80 x 1 in a second instead of 2,740).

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

A line wider than one pixel is a filled area for each of its parts, with a circle where
two parts meet, so a corner is round and has no gap. The width is counted in pixels
across, as vsl_width says; a line that goes another way is as thick as that looks on the
monitor, so a wide line keeps its weight when it turns. Wide lines are solid: the type of
the line is for lines of one pixel. An end is cut off square, round, or an arrow: a
triangle 4 widths and 4 pixels long, and a width and 2 pixels to each side, with its point
on the last point of the line. A line of one pixel has arrows too. In XOR, pixels where
two parts or a part and its end lie on each other are turned twice.

The way a part goes is worked out from numbers below 128, so a very long part can be off
by up to half a degree in its thickness and its arrow, not in where it goes.

A wide line costs what its filled areas cost: 32 lines of 200 x 120, 7 wide, in a second,
against 24 triangles of 200 x 160. Most of that is the outline of each area, as above.

### Text

There is one font in three sizes. vst_point takes the largest that is not larger than
8, 9 or 10 points; vst_height does the same with the rows from the base line to the
top, 4, 6 or 13. A workstation starts with the size of its screen: 8 x 8 in color,
8 x 16 in monochrome. The sizes are not stretched to others.

The effects are defined by what they do to the pixels, in this order:

| Bit | Effect | What it does |
|---|---|---|
| 1 | bold | every pixel is also set in the column after it; letters are a column further apart |
| 2 | light | pixels stay whose column and row, from the first letter, add up to an even number |
| 4 | slanted | a row moves right by half of the rows below it |
| 8 | underlined | the last row of the letters is set, from the first letter to after the last |
| 16 | outlined | what is left is every pixel that was not set and touches one that was; one pixel larger on each side |

Shadowed text (32) is not there. vst_rotation takes the nearest of 0, 900, 1800 and
2700: text goes right, up, left or down, and the point given stays where the text
begins, by its alignment. In replace mode the whole box of the text is painted.

v_justified makes the text as long as it is told to, up or down. The pixels that are
missing are shared out after the spaces if that is asked for and there are any, else
after every letter if that is asked for; the first places get one more. A letter keeps
one column at least and a space may get none; if that cannot be, the text is drawn as
long as it is.

vqt_extent, vqt_width, vqt_fontinfo and vqt_attributes answer for the size, the
effects and the direction that are set.

Plain text in the size of the screen goes the short way, as before. All other text is
put together in memory first and then copied: it is at most 1000 pixels long, and what
is longer loses its last letters.

### Filling from a point

v_contourfill fills from a point as far as it can get above, below, left and right:
up to the color given, or, with a color below 0, as far as the color of the point goes.
It fills with the fill attributes and the writing mode, without an outline, and only
inside the clipping rectangle. A pen there is not counts as pen 1. Any shape is filled
completely, however many arms it has.

It reads the screen, so the mouse pointer should be hidden, as for v_get_pixel.

It needs a bit for each pixel of the clipping rectangle, two bytes for each of its rows
and 2 KB: up to 35 KB for the whole monochrome screen. Up to 8 KB it has that itself;
above, it takes memory for the time of the call, and 6 KB more if there is as much.
If the program has left none, nothing is filled.

In low resolution it fills a box of 120 x 80 in 1/40 of a second and a circle with a
radius of 50 in 1/15. Finding the pixels is most of that, not drawing them; a row that
is like the one before takes less than half the time of one that is not.

### Markers

A marker is a few lines around its point, one pixel wide, in the writing mode and the
color of vsm_color. vsm_height sets how many rows it has; it is as many columns as look
the same on the monitor, and vsm_height returns both. The dot is always one pixel. Eight
markers 11 rows high take 1/356 of a second.

### Mouse

The pointer moves at the start of the vertical blank, before the beam reaches it. The
CPU draws it, because the interrupted program may be setting up the Blitter. As on TOS,
a program hides the pointer before it draws where the pointer may be.

## AES

Trap 2 with d0 = 200 and the parameter block in d1. The AES has events,
objects, menus, dialogs and windows. Calls that are missing return 0.

| Number | Call | Notes |
|---|---|---|
| 10, 19 | appl_init, appl_exit | says it is version 3.20; a program that ends without appl_exit is signed off |
| 11, 12 | appl_read, appl_write | a pipe of 256 bytes for each program |
| 13 | appl_find | by the name of the program file |
| 20 to 25 | evnt_keybd, evnt_button, evnt_mouse, evnt_mesag, evnt_timer, evnt_multi | |
| 26 | evnt_dclick | 175 to 450 milliseconds |
| 30 | menu_bar | 1 shows it, 0 takes it away, -1 asks whose it is |
| 31, 32 | menu_icheck, menu_ienable | |
| 33 | menu_tnormal | |
| 34 | menu_text | the new text must not be longer |
| 35 | menu_register | 16 names; -1 when there is no more room |
| 36 | menu_popup | a menu anywhere; it always fits on the screen, and does not scroll |
| 37 | menu_click | from GEM/3: 1 for click, 0 for hover; the second word says whether to set it |
| 40, 41, 45 | objc_add, objc_delete, objc_order | |
| 42, 43 | objc_draw, objc_find | |
| 44, 47 | objc_offset, objc_change | |
| 46 | objc_edit | typing puts letters in; Delete, Backspace, Esc and the arrows work |
| 50 | form_do | |
| 51 | form_dial | keeps what is under the dialog; see below |
| 52, 53 | form_alert, form_error | |
| 54 | form_center | |
| 55, 56 | form_keybd, form_button | |
| 70, 71 | graf_rubberbox, graf_dragbox | |
| 72 | graf_movebox | draws nothing |
| 73, 74 | graf_growbox, graf_shrinkbox | draw nothing: they only took time |
| 75, 76 | graf_watchbox, graf_slidebox | |
| 77 | graf_handle | |
| 78 | graf_mouse | eight shapes, drawn for NobuOS, or the program's own |
| 79 | graf_mkstate | |
| 90, 91 | fsel_input, fsel_exinput | 91 has a title |
| 100 to 103 | wind_create, wind_open, wind_close, wind_delete | 16 windows |
| 104, 105 | wind_get, wind_set | see below |
| 106 | wind_find | |
| 107 | wind_update | also with 0x100, which does not wait |
| 108 | wind_calc | |
| 109 | wind_new | |
| 110, 111 | rsrc_load, rsrc_free | the memory belongs to the program |
| 112, 113 | rsrc_gaddr, rsrc_saddr | |
| 114 | rsrc_obfix | |
| 115 | rsrc_rcfix | a resource file that is in memory already, such as one inside a program |
| 120, 121 | shel_read, shel_write | what to start when this program has ended |
| 122, 123 | shel_get, shel_put | 4 KB; -1 as the length for shel_get asks for the size. Text that begins with `[` goes into the settings file when the user saves, and is back after a restart |
| 124 | shel_find | looks here, then in the folders of `PATH`, then on the drive the system started from; the name needs 128 bytes |
| 125 | shel_envrn | the name with its `=`, as in `PATH=` |
| 80, 81 | scrp_read, scrp_write | the folder that programs agree on for what is cut and copied. Nobody has named one at the start: scrp_read answers 0 |
| 200 | (NobuOS) change a setting | see `programs/settings.h`; the cookie `NOBU` is for reading |

Up to 24 programs share the machine and take turns while they wait. When nobody has
anything to do, the processor stops until the next interrupt, 5 milliseconds at most.
Keys and clicks go to the program in front.

Clicks are noted by the interrupt, with their time and place, so none is lost or put in
the wrong order while a program is busy. A program that waits for one click gets it at
once. If it waits for two, a single click is reported after the time for a double click.
As on TOS, a button that is still held counts again: wait until it is let go.

d0 = 201 lets the other programs go on without waiting for anything.

### Accessories

At boot, every `*.ACC` in the root folder of the boot drive is loaded, after the programs in
the AUTO folder. There is no limit of six; the first menu has room for 16 names. Each
accessory runs until it waits for the first time, so the screen shows its name, what it
prints, and what it has put in the menu.

- It starts as Atari documents it: the base page in a0, no parent, and memory only up to
  the end of its bss. There are 512 bytes behind that for one that does not set a stack.
- The system adds 4 KB for its messages and for the calls it makes.
- It keeps running while programs come and go, but only while some program uses the AES.
- AC_OPEN (40) comes when its name is chosen. AC_CLOSE (41) comes when the last program
  ends, once for each name, with the number of the name in words 3 and 4. Its windows
  are gone then, and must not be closed again.
- What it takes with Malloc is its own, and stays. On TOS it belonged to the program that
  was running.
- If it ends, its memory, windows and names go. appl_exit alone takes the windows and
  names, and it goes on.

`programs/clock.c` is one. `programs/accstart.s` starts it as an accessory or as a program.

### Objects

Every type from G_BOX (20) to G_CICON (33) is drawn, with all six states. Rectangles
and text that is all visible go straight to the Blitter routines; the VDI does the rest,
called without a trap. Places, sizes, colors and borders are as published. The
look differs from TOS where that leaves room:

- A selected button, string or title is filled with one color: blue in low resolution,
  black in the others. Its text is white. Other selected objects are inverted.
- A checked object has a tick at its left edge.
- A disabled object loses every second pixel.
- Small text (font 5) is 6 x 6 pixels, and 8 x 8 in high resolution.

Color icons use the picture made for the number of planes on the screen. If there is none,
the black and white one is drawn. A selected icon uses its own selected picture if it has
one, otherwise every second pixel turns black.

Time to draw, on an 8 MHz STE in Hatari:

| `programs/show.c` | Low | High |
|---|---|---|
| panel, 288 pixels wide, 22 objects | 53 ms | 44 ms |
| dock with two icons | 7.3 ms | 5.9 ms |

An object that is drawn by the program (G_USERDEF) runs its code in supervisor mode, inside
the call.

### Menus

A menu opens with a click on its title. Another click chooses an entry. It also works to
press on the title, move, and let go on an entry. A click elsewhere, or on the title again,
closes the menu. While one is open, going to another title opens that one.

GEM opened menus as soon as the mouse touched a title, which happens by accident when
something is near the top of the screen. `menu_click(0, 1)` turns that on, for all
programs, until the next start.

- The first title of a program's menu is replaced by the logo, whatever it says. Its
  width stays. The logo is in `tools/logo.txt`.
- The first menu is put together by the AES: the first entry of the program's own, then a
  line, then every name from menu_register. Choosing a name sends AC_OPEN (40) with its
  number in words 3 and 4.
- An entry that is disabled and begins with `-` is drawn as a line.
- A menu that would reach over the right edge is moved to the left.
- Everything else waits while a menu is open, accessories and timers too.
- What is under a menu is kept in 12000 bytes of the system. A larger menu takes memory
  for as long as it is open, and does not open if there is none.
- Clicks on the bar never go to the program.
- When a program ends, the one that started it gets its bar back.

Time on an 8 MHz STE in Hatari, for the menu of `programs/menus.c`:

| | Low | High |
|---|---|---|
| draw the bar, four titles | 9.5 ms | 8.6 ms |
| open and close File, six entries | 24 ms | 19 ms |
| move the light to another entry | 5.2 ms | 4.7 ms |

### Dialogs

GEM waited after every click to see whether it would become a double click. NobuOS does so
only for objects where it makes a difference (TOUCHEXIT); other buttons react at once.

| Key | In a dialog |
|---|---|
| Return | the default button |
| Undo; Esc if there is no field | the button called Cancel, Abort or No; if there is none, the only one that is not the default |
| Tab, arrow down | the next field |
| Shift and Tab, arrow up | the field before |
| Esc | empties the field |
| Alternate and a letter | the next button that begins with it |

form_dial(0) keeps what is under the dialog, and form_dial(3) puts it back, so the program
has nothing to redraw and gets no message to do so. The memory for it belongs to the
program. If there is not enough, or more than four are open, nothing is kept, and
form_dial(3) draws the windows and the desktop again.

### Alerts

`[picture][line|line][answer|answer]`. Up to 5 lines of 40 letters, and 3 answers of 20.
`]]` stands for one `]`.

| Picture | |
|---|---|
| 0 | none |
| 1 | attention |
| 2 | question |
| 3 | stop |
| 4 | information |
| 5 | disk |

F1 to F3 choose an answer, and so do the keys of dialogs. The high byte of the default
answer may say which one Undo and Esc choose. Clicks from before the alert do not count.
An alert needs no memory if it covers less than 12000 bytes of the screen. If there is
none for a larger one, the program's picture is lost there. Answers are 12 pixels
apart, or 6 when three long ones would not fit in low resolution.

When a disk cannot be read or is protected, programs that use the AES get an alert:
Cancel gives them the error, Retry repeats the access. Nobody else runs meanwhile. A
program that takes over the vector at $404 still decides for itself, and a program
without the AES gets the error at once.

With a single floppy drive, A and B are two disks for it, as Atari has it. If the other one
is needed, the same handler is called with -17, and the alert asks for the disk. Floprd,
Flopwr, Flopver and Flopfmt do not ask: they take the disk that is in.

### Formatting

Flopfmt writes a track from scratch and reads every sector back. That takes two turns of the
disk, and the next track can begin right after them: about 64 seconds for 80 tracks with two
sides. The buffer comes back with the list of bad sectors, ending with 0, and the call then
gives -16. To the rest of the system there is another disk in the drive afterwards.

The desktop formats 720 KB, or 360 KB on one side. Clusters with a bad sector are marked in
the FAT and never used. The boot sector has what PCs look for.

### File selector

Folders come first, and names are sorted. Every drive has a button. Files are listed with
their sizes, up to 1000 in a folder, fewer if there is little memory.

| Key | In the file selector |
|---|---|
| up, down | go through the list; with Shift a page |
| Home | the first entry |
| Return | open the folder, or take the file |
| Backspace, if no name is typed | the folder above |
| Alternate and a letter | that drive |
| Undo, Esc | cancel |

A name with `*` or `?` changes which files are listed. A path without a drive or a
folder begins where the program is. Cancel leaves the path and the name as they were.

Time to open and close, on an 8 MHz STE in Hatari:

| | Low | High |
|---|---|---|
| alert, one picture, two lines, three answers | 50 ms | 32 ms |
| file selector, 43 entries, disk in the cache | 160 ms | 130 ms |

### Windows

Windows move and change size with their contents. While the button is held, the program
gets WM_MOVED or WM_SIZED again and again, the next one when it has worked off the last:
its queue is empty, and nothing is left to redraw. The same goes for the sliders
(WM_VSLID, WM_HSLID) and the arrows (WM_ARROWED), so programs scroll while the slider
moves. Programs need nothing new for this; they do what they always did with these
messages.

- A window that only moves is copied by the Blitter. The program redraws only what was
  covered or off the screen.
- If the size changes and the upper left corner stays, so does what is inside, and only
  new parts are redrawn. Otherwise all of it is.
- A step begins when the screen has been shown down to the bottom of the window. The copy
  has the time until the next picture, so half a window is hardly ever seen.
- What a program has to redraw is kept with the window, as up to four rectangles, and
  becomes WM_REDRAW when the program has read its other messages. It moves with the
  window, is put together where rectangles touch, and cannot get lost.
- Parts that were uncovered are not cleared first: the program draws every pixel, as in GEM.

| Click | |
|---|---|
| inside the window at the top, on the desktop | goes to the program |
| on another window | WM_TOPPED, and nothing else; on its title, it can be dragged at once |
| on a frame | goes to nobody |
| any, while the program has wind_update(BEG_MCTRL) | goes to the program |

Keys go to the program whose window is at the top.

| wind_get, wind_set | |
|---|---|
| 1 WF_KIND | set only before the window is open |
| 2, 3 WF_NAME, WF_INFO | the text stays with the program |
| 4 to 7 WF_WORKXYWH, WF_CURRXYWH, WF_PREVXYWH, WF_FULLXYWH | |
| 8, 9, 15, 16 sliders and their sizes | size 1000: all is visible, the bar is empty |
| 10, 25 WF_TOP, WF_BOTTOM | |
| 11, 12 WF_FIRSTXYWH, WF_NEXTXYWH | |
| 14 WF_NEWDESK | |
| 17 WF_SCREEN | 12000 bytes; menus and alerts use them |
| 20 WF_OWNER | |
| 24 WF_BEVENT | clicks inside, without coming to the top |

What a frame takes, in pixels. wind_calc knows it, and programs should ask:

| | Low | Medium | High |
|---|---|---|---|
| title | 12 | 12 | 20 |
| info line | 11 | 11 | 19 |
| bar at the right, or the corner alone | 13 | 17 | 17 |
| bar below | 13 | 13 | 17 |
| other sides | 1 | 1 | 1 |

Only the window at the top has a colored title, and the buttons in it. A bar that is too
short for its arrows has none. The desktop is drawn when the first window opens. When a
program ends, its windows go, and what they covered is drawn again.

Time on an 8 MHz STE in Hatari, for a window of 200 x 112 with everything, over another:

| | Low | Medium | High |
|---|---|---|---|
| move by 16 pixels to the side | 12 ms | 9 ms | 7 ms |
| move by 3 pixels, and 2 down | 14 ms | 14 ms | 12 ms |
| 8 pixels wider | 24 ms | 21 ms | 20 ms |
| to the top | 21 ms | 18 ms | 17 ms |
| move a slider | 4 ms | 4 ms | 3 ms |

### Resource files

The published format, and its extension for color icons. Coordinates in letters become
pixels when the file is loaded, and the pictures of color icons are put into the order of
the screen. Files whose tables point outside the file are refused. `tools/mkrsc.py` makes
such files. Files made by other resource editors have not been tried yet.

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

## Disks

Floppies have 512-byte sectors and a FAT of 12 or 16 bits. A track is read in one turn of the disk with the controller's multiple-sector
command, which gives about 25 KB a second.

The cache holds pieces of nine sectors, so reading one sector brings in the rest of its
track. Its size is settled at boot: 18 KB below 1 MB of RAM, otherwise a sixteenth of the
RAM, up to 252 KB. The piece that was not used for the longest time makes room. Whole
sectors of a file that is larger than half the cache go straight to the program.

| 4 MB, in Hatari | First time | Again |
|---|---|---|
| 60,000 bytes in one piece | 3.4 s | 0.09 s |
| a small file, three folders down | 0.4 s | 5 ms |

The first figure for the large file includes about 1.2 seconds for the motor to start;
for the small one the motor was already running.

### Writing

A program that writes a lot at once writes straight to the disk. Short writes gather in
the cache until they fill a track. What is left of a file, the FAT and its folder follow
when the file is closed, or when the program ends. Every other call that changes the disk
has written everything when it returns. So once no file is open for writing, nothing is
waiting, and the disk can be taken out.

The controller says of each sector whether it went well only if it is given one at a
time. The gap between two sectors is long enough to start the next, so a track still
takes one turn. A second turn reads the track back and compares it. As on TOS, a program
can turn that off by clearing `_fverify` (0x444).

| 4 MB, in Hatari | Checked | Not checked |
|---|---|---|
| 60,000 bytes at once | 5.5 s | 2.7 s |
| the same in 60 parts, with Fcreate and Fclose | 8.0 s | 3.4 s |
| a small file, with Fcreate and Fclose | 1.6 s | 0.8 s |

A file stays in one piece where it can: the next cluster is tried first. Both FATs are
kept the same.

If the disk cannot be written, the call returns the error and the ROM goes back to what
is on the disk. A file that was being written then cannot be used any more. If another
disk is in the drive when a file is written or closed, the call returns -14 (E_CHNG)
and that disk is not touched; what was not written yet is lost.

A changed disk is noticed by its write protection sensor, as on TOS: sliding a disk
in or out covers it. Then the start of the disk is compared with what was there before.
If it is another disk, the cache, open files and current folders of the old one are
dropped.

### The desktop

The desktop comes after the AUTO programs and accessories, and whenever a program ends. It
is an ordinary GEM program (`programs/desktop.c`) that is loaded from the ROM into memory
and uses only calls that every program has.

| | |
|---|---|
| folder in the dock, Control-D | the drives |
| double click, Return, Control-O | open a drive or folder, or start a program |
| Backspace | the folder above |
| arrows | choose the next thing |
| Esc | read the window again, after another disk was put in |
| Control-W | close the window |
| Shift and click | one more, or one less |
| drag from an empty place | choose what the rectangle touches; with Shift the rest stays |
| Control-A | choose everything |
| drag what is chosen | move it on the same drive, copy it to another one |
| the same with Control or Alternate | copy it; a "+" beside the mouse says that it will be a copy |
| hold it over the folder in the dock | the drives come to the front |

Before anything is copied, everything that belongs to it is counted: folders with all they
have, clusters, and names in a root folder. Files that are there already are asked about one
by one, "Replace", "Skip" or "Cancel", with a box "Apply to All" for the others. If there is
not enough room, the choice is "Copy what fits" or "Cancel"; a move is all or nothing. Files
are read as many at once as memory can hold, and then written. An existing file is replaced
only when the new one is complete, if the disk has room for both. An error in the middle
offers "Retry", "Skip" or "Cancel". A move deletes a file when its copy is complete. On one
drive nothing is copied for a move: only the entries change.

A document opens with the program that the user has named for its kind, the part of the
name after the point. The first time a question leads to the file selector; "Open with..."
in the File menu asks again. A document that is dropped on a program opens with that one,
once. The program gets the whole name of the document as its command line.

The desktop keeps what is open, and which program opens what, as text below `[desktop]`,
and hands it to shel_put after everything that the user does. So "Save" in the System
Settings writes it into `NOBUOS.INF` behind the settings, and after a restart the windows
are open again and the programs are known.

To start a program it calls shel_put with its open windows and shel_write with the name, and
ends. So the program gets all of the memory that the desktop had. A box shows how much of
the file is loaded; it goes when the program begins. Afterwards the windows are open again
as before. A program can do the same to start another one: shel_write, then end.

| Name ends with | Runs |
|---|---|
| PRG, APP | with the mouse, on an empty background |
| TOS | on an empty text screen |
| TTP | the same, and the desktop asks for its parameters first |

If a program has made no AES call, its last screen stays until a key is pressed. A program
runs in its own folder. Colors and resolution are put back when it has ended.

The trash does not work yet, and documents do not open their programs yet.

### At boot

Every `*.PRG` in the folder `\AUTO` is started, in the order of the folder, then every
accessory is loaded. The screen shows the name of each file, and below it what it prints,
or why it could not be loaded. The last lines stay for a second and a half, or until a key
is pressed. Hold Control to leave out both.

### Hard disks

Drives C to P are the partitions of hard disks and memory cards on the ACSI port. The
driver is in the ROM, so nothing has to be loaded from the disk first. It looks for the
devices 0 to 7 at boot and gives one that is still starting ten seconds. If there is a
drive C, its AUTO folder and accessories are loaded instead of those of drive A, and it
becomes the current drive. Hold Alternate during boot to leave the hard disks alone.

| Partition table | Types |
|---|---|
| Atari | GEM, BGM, and more of them inside XGM |
| PC | FAT16 (04, 06, 0E), and more of them inside extended partitions (05, 0F) |

Partitions may claim sectors of up to 16 KB, as Atari's do above 32 MB, and hold up to
65,524 clusters. Commands beyond the first gigabyte of a device use the long form that
the ICD host adapter introduced. Free clusters are counted once and then kept: 0.3
seconds for 51,000 of them in Hatari.

If a card is changed while the machine runs, its drives return -14 (E_CHNG) until the
next reset, and nothing is written to the new card.

A driver that is loaded later can take over through the hdv_ vectors. The files then go
through it too, as long as its sectors have 512 bytes.

## Console

Print whole strings where you can: 39 letters take about 15,300 cycles with one
Cconws and 93,900 with 39 Cconout calls (low resolution, Hatari), because a string
goes to the Blitter as one run.

VT52, 40 columns in low resolution and 80 in medium and high, 25 rows. All the
usual codes work: ESC A B C D E H I J K L M Y b c d e f j k l o p q v w. Long lines
wrap from the start; ESC w turns that off. The font has characters 32 to 127 only;
others show as spaces.

Devices go through the documented vectors at 0x51E, so programs can replace them.
