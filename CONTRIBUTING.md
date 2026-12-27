# Contributing to NobuOS

Outside contributions are welcome, including performance work. If a change makes
NobuOS faster and programs still run, that is a good reason to make it.

## Where code may come from

NobuOS is written from scratch under the Apache License 2.0. Please keep it that way.

- **No Atari TOS code**, original, disassembled or reconstructed. It is copyrighted.
- **No EmuTOS code**, or any other GPL code. It cannot be relicensed as Apache 2.0.
  This includes small routines and close translations of them.
- **Your own code is fine**, even if you also gave it to another project, as long as
  you wrote all of it and still hold the rights.
- Published documentation is fine, and so is observing how another TOS behaves from
  the outside. Say in the pull request which you used.
- If you have worked on TOS or EmuTOS source, you are still welcome. Write the NobuOS
  version from the documentation, not from memory of that code.

If you are not sure about something, open an issue and ask before writing it.

Contributions are accepted under the Apache License 2.0, as its section 5 describes.

## AI assistance

AI tools are welcome. AI is an assistant, not a replacement, so:

- say in the pull request that you used it,
- understand every line and be ready to explain it,
- test it as you would your own code. You are responsible for what you submit,
- the rules above apply to what the tool gives you.

Changes are judged on what they do, not on how they were typed.

## How the code is written

- **Blitter first.** Drawing goes through the Blitter wherever it can do the job. If
  the CPU is faster for a case, show the measurement.
- **Assembly where every byte, call or interrupt passes through; C elsewhere.**
- **Plain 68000.** The build fails if GCC emits anything newer, and `libgcc` is not
  linked, so 32-bit multiplication and division are not available in C.
- Assembly called from C must keep `d2-d7` and `a2-a6`.
- Every function that other files use needs a header comment: what it does, its
  arguments, its result, and which registers it changes if that is unusual.
- Comments explain why, not what.

## Tests

Run these before opening a pull request. They take about a minute:

    make
    make B=build/test TESTS=1 && python3 tools/runtests.py

- **Test in every resolution:** low, medium and high. The test ROM does this by itself,
  so a new check normally only has to avoid assuming a screen size.
- New system calls need checks in `test/calls.c` or `test/console.c`, written from the documentation.
- The build fails if the compiler puts a word access at a visibly odd address. The
  Linux m68k compilers do that; the Makefile explains it.
- New drawing code needs a comparison with a slow, obvious version in `test/blit.c`.
- Break your code on purpose once, and make sure a test notices.

## Speed claims

Give cycle counts from Hatari, say what you compared with, and include the cases that
got slower. "Faster than TOS" needs a measurement of TOS.

## Pull requests

One change each. Say what changed, how you tested it and what you did not test. Tests
on real hardware are especially valuable, since nearly all of ours run in Hatari. A
report that something fails on your machine is a contribution too: open an issue with
the machine, its RAM and a photo of the screen.
