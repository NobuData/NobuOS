# The AES and the desktop

This is the plan. Steps 1 to 6 below exist, and [CALLS.md](CALLS.md) describes them; the
rest does not yet. The pictures are mockups, drawn
by `tools/mockup.py` with the pixels, fonts and colors an STE has.

The idea is a modern GEM. Programs for GEM keep working, because every call does what its
documentation says. What the user sees is new.

![The desktop in low resolution](desktop/low-windows.png)

## What the user sees

**The menu bar** is at the top, as before. It begins with a menu of its own for desk
accessories, marked with an N until the system has a logo. Every program has it.

![The N menu](desktop/low-n.png)

- The N menu holds the program's "About" line, System Settings, and then, below a line of
  their own, all accessories. The AES draws the
  list itself, so there can be more than the six that TOS has room for.
- Menus open with a click. In GEM they opened when the mouse touched a title, which got in
  the way of windows near the top. System Settings chooses between click and hover, for
  the whole system.
- It takes the place of the first title of a program's menu, the one called "Desk" by
  convention. The program's other titles stay where they are.

**The dock** is at the bottom, instead of drive icons on the desktop. It has a folder, a
separator and a trash can.

- A click on the folder opens a window with all drives.
- Things dropped on the trash can are deleted. A click on it shows what is inside.
- Things can be dropped on the folder's drives to copy them there.
- The space to the left of the separator is where more could go later.

**Windows** are flat: one color for the active title, none for the others. Scroll bars
are only there when there is more to see. Windows move and change size with their
contents, not as an outline, because the Blitter is fast enough.

![Menus in medium resolution](desktop/medium-file.png)
![High resolution](desktop/high-windows.png)

**Colors.** Low resolution uses the 16 colors NobuOS has now. Medium has only four; they
become white, blue, light gray and black, instead of white, red, green and black. A
program that sets its own colors is not affected.

**Settings** come from a file on the boot drive. If there is none, they come from the
battery-backed memory, which Falcon and TT have but STE and Mega STE do not. Otherwise the
defaults apply. "Save to disk" and "Save to RAM" are separate choices, and neither changes
the other. The battery-backed memory is small, so window positions are only in the file.
This ROM is for machines without that memory, so for now there is one button, "Save".

**System Settings** has its sections on the left, always in view, and what belongs to the
chosen one on the right. It is in the N menu of every program, not only on the desktop.

- A change holds at once. "Save" only decides whether it does after a restart, too, and
  "Defaults" sets one section back.
- It is part of the AES, like the file selector: it needs memory only while it is open, and
  the program waits.
- The resolution changes without a reset, but only on the desktop. The windows come back.
- The RAM test and the drive to start from are not among them: both come before any file
  can be read, and an STE has nothing else that remembers.
- The file is `NOBUOS.INF`, in text, one setting in each line. From `[desktop]` on it is the
  desktop's: its windows, and which program opens which kind of document. Lines it does not know are
  skipped, and so are values that cannot be. Holding Control at the start leaves it out,
  which helps against colors that nobody can read.
- Programs find the settings with the cookie `NOBU`, and may only read there. To change
  one they ask the system, with the call `SETTINGS_SET` (200), which knows what a value
  may be and tells whoever has to know. It holds at once, but only the user saves it, and
  the resolution and the program to start with stay the user's alone. See
  `programs/settings.h`.

## How it is built

- Trap 2 with d0 = 200, as documented. The call table and the switch between programs are
  in assembly, the rest is C. All drawing goes through the VDI's own routines, without a
  trap for each shape.
- One program runs, with any number of accessories beside it. As in GEM, they take turns
  whenever one of them waits for an event. Each has its own stack and messages.
- Waiting costs nothing: the processor stops until the next interrupt.
- What lies under a menu or an alert is saved and put back, so nothing is redrawn.
- When a program ends, its windows, menu and memory go with it.
- The desktop is an ordinary GEM program in the ROM. It uses only calls that any program
  can use, so whatever it needs, others get too.

## The calls

| Part | Calls |
|---|---|
| Programs | appl_init, appl_exit, appl_find, appl_read, appl_write, appl_getinfo, appl_trecord, appl_tplay |
| Events | evnt_keybd, evnt_button, evnt_mouse, evnt_mesag, evnt_timer, evnt_multi, evnt_dclick |
| Objects | objc_draw, objc_find, objc_offset, objc_add, objc_delete, objc_order, objc_edit, objc_change |
| Resources | rsrc_load, rsrc_free, rsrc_gaddr, rsrc_saddr, rsrc_obfix |
| Mouse | graf_mouse, graf_mkstate, graf_handle, graf_rubberbox, graf_dragbox, graf_movebox, graf_growbox, graf_shrinkbox, graf_watchbox, graf_slidebox |
| Menus | menu_bar, menu_icheck, menu_ienable, menu_tnormal, menu_text, menu_register, menu_popup, menu_click |
| Dialogs | form_do, form_dial, form_alert, form_error, form_center, form_keybd, form_button, fsel_input, fsel_exinput |
| Windows | wind_create, wind_open, wind_close, wind_delete, wind_get, wind_set, wind_find, wind_update, wind_calc, wind_new |
| Shell | shel_read, shel_write, shel_get, shel_put, shel_find, shel_envrn, scrp_read, scrp_write |

NobuOS has one call of its own: 200, to change a setting.

appl_trecord writes down what the user does until there are as many things as it was
given room for, six bytes each: a word that says what, and a long. The program that
called waits; all others go on and get everything as always.

| What | The long |
|---|---|
| 0 | time has passed: milliseconds, in steps of 5 |
| 1 | the buttons: 1 left, 2 right, in the lower word; 1 in the upper |
| 2 | the mouse: x in the lower word, y in the upper |
| 3 | a key: scan code and character in the lower word, the Shift keys in the upper |

Keys and clicks are written down as they happen, a click with where it was. Where the
mouse is, is written down at most 50 times a second while it moves.

Pressing both Shift keys together ends it before the room is full; the call returns how
many things there are. GEM has no way to end but to fill the room. Shift keys are not
keys that are written down.

Both calls do their work in the vertical blank, so they go on while a menu is open or a
window is dragged, when no program has a turn. One recording or playing runs at a time;
a second waits for the first.

appl_tplay does those things again as if the user did them, at a speed in hundredths:
100 as fast as they were, 200 twice as fast, 0 means 100. The mouse goes to the places
themselves, whatever its speed is set to. The Shift keys of a key are not pressed again;
the key is what they made of it. Things it does not know are left out.

## Steps

Each step is an issue and a pull request, with tests in all resolutions and a video.

1. Programs, messages and events
2. Objects and resource files
3. The menu bar and the N menu
4. Dialogs, alerts and the file selector
5. Windows
6. Desk accessories
7. The desktop: menu, dock and drives
8. Folder windows
9. The trash
10. Starting programs, and keeping settings

## Decided

- **The trash is a place.** On a hard disk, things move to a hidden folder and stay there
  until the trash is emptied, also from a menu that a right click on it opens. On a floppy
  there is little room, so they are deleted at once, after a question.
- **Trash is trash.** It keeps no record of where something was. It is restored by dragging
  it out, to wherever it should be; that always moves it.
- **Names in the trash** may be taken already: then the new one gets a number, as in NAME_2.
- **Emptying** asks once, with the number of files and their size, for all drives.
- **The dock goes while a program runs.** The program gets the whole screen, and the dock is
  back when it ends. On the desktop, windows at full size end above the dock.
- **A box shows the progress** while a program is loaded, from 0 to 100 %, and goes when the
  program begins.
- **Buttons have the same names everywhere.** The way out is always Cancel, never Stop,
  Abort, Quit or Exit. A message without a choice has OK. After an error it is Retry, Skip
  where there is something to skip, and Cancel.
- **Dragging to another drive copies, on the same drive it moves.** With a modifier key it
  copies there, too. A "+" beside the mouse says that letting go now makes a copy.
- **Room is checked before copying.** Everything that is chosen is counted first, in
  clusters, and also the entries that a root folder has left. If it does not fit, the
  question comes before anything is written: copy what fits, or Cancel.
- **An error in the middle** removes the incomplete file, keeps those that are finished, and
  asks: Retry, Skip or Cancel. A move deletes a file only when its copy is complete.
- **Questions about several files** have a box "Apply to All": replace or skip, and skip after
  an error.
- **A name is changed where it is:** click on the name of what is chosen already, or press F2.
  The part before the point is selected. Return or a click elsewhere takes it, Esc gives up.
  A new folder is there at once and can be named right away.
- **Information** is the name, the size and the date, and for a file a box "Read only". For a
  folder, or for several things, it is how many files there are, and their size.
- **Formatting** offers 720 KB with two sides, the default, and 360 KB with one. No denser
  formats: some drives cannot read them reliably.
- **A document opens with a program** that the user names once for its kind: the first double
  click asks, later ones do not. "Open with..." asks again. Dropping a document on a program
  opens it with that one, without changing what is known.
- **One "Save" for everything:** the settings, the open windows and the programs for
  documents are in one file, written by "Save" in the System Settings and by nothing else.
- **Programs change settings with a call,** not through the cookie, which is for reading.
  The system checks the value. Only the user saves, and the resolution and the program to
  start with are the user's alone.
- **The desktop hands over its state after everything the user does,** a short text and one
  call. It is one way to write, and "Save" always has what is on the screen. If it is ever
  measured to matter, the answer is to hand over only what changed.
- **Only "Save" writes to the disk,** also the program named for a kind of document: a
  double click must not start a write to a floppy that may be protected or full.
- **Context menus** on files, with the right button, are an idea for a later desktop.
- **Dragging over the folder in the dock** and staying there brings the drives to the front.
