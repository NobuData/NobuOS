/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS - what an unhandled exception looks like.
 *
 * except.s has already put the state in the documented proc_* variables, so
 * a debugger or a later boot can read the same thing this shows.
 */
#include "boot.h"

static const char *name(u16 vector)
{
    static const char *const names[] = {
        "Bus error", "Address error", "Illegal instruction", "Division by zero",
        "CHK instruction", "TRAPV instruction", "Privilege violation", "Trace",
        "Line-A call", "Line-F call"
    };

    if (vector >= 2 && vector < 2 + sizeof names / sizeof *names)
        return names[vector - 2];
    return vector >= 32 && vector < 48 ? "Unknown trap" : "Unexpected interrupt";
}

/* Show exception `vector` and the registers.  Entered with interrupts off. */
void crash_screen(int vector)
{
    const volatile u32 *reg = &REG32(0x384);
    const volatile u16 *const frame = (const volatile u16 *)0x3CC;
    /* On a 68000 a bus or address error stacks eight extra bytes first. */
    int fault = (vector == 2 || vector == 3) && !REG8(0x59F);
    const volatile u16 *stack = fault ? frame + 4 : frame;
    u16 c, sr;
    u32 pc;

    REG32(0x44E) = REG32(0x436);    /* back to our own screen */
    video_init();

    sr = stack[0];
    pc = (u32)stack[1] << 16 | stack[2];

    text(COL(1), 6, C_TEXT, "NobuOS");
    text_right(39, 6, C_FAIL, "stopped");
    for (c = 0; c < 20; c++)
        box(c, 17, 1, c == 0 ? 0x00FF : c == 19 ? 0xFF00 : 0xFFFF, C_DIM);

    c = text(COL(1), 26, C_FAIL, name(vector));
    c = text(c, 26, C_DIM, "  vector ");
    dec(c, 26, C_DIM, vector);

    text(COL(1), 42, C_DIM, "PC");
    hex(COL(5), 42, C_TEXT, pc, 8);
    text(COL(15), 42, C_DIM, "SR");
    c = hex(COL(18), 42, C_TEXT, sr, 4);
    text(c + 2, 42, C_DIM, sr & 0x2000 ? "supervisor" : "user");
    if (fault) {
        text(COL(1), 52, C_DIM, "At");
        hex(COL(5), 52, C_TEXT, (u32)frame[1] << 16 | frame[2], 8);
        text(COL(15), 52, C_DIM, frame[0] & 16 ? "while reading" : "while writing");
    }

    for (u16 i = 0; i < 8; i++) {
        u16 y = 70 + 10 * i;
        dec(text(COL(1), y, C_DIM, "D"), y, C_DIM, i);
        hex(COL(5), y, C_TEXT, reg[i], 8);
        dec(text(COL(15), y, C_DIM, "A"), y, C_DIM, i);
        hex(COL(18), y, C_TEXT, i < 7 ? reg[8 + i] : reg[15], 8);
    }
    text(COL(27), 140, C_DIM, "supervisor");
    text(COL(1), 154, C_DIM, "USP");
    hex(COL(5), 154, C_TEXT, REG32(0x3C8), 8);

    text(COL(1), 168, C_DIM, "Stack");
    c = COL(7);
    for (u16 i = 0; i < 6; i++)
        c = hex(c, 168, C_TEXT, stack[3 + i], 4) + ADVANCE;
    text(COL(1), 187, C_DIM, "Press the reset button to restart.");
}
