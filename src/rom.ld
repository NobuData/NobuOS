/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/* 256 KB ROM at $E00000; variables in low RAM below the boot stack. */
OUTPUT_ARCH(m68k)
ENTRY(_rom)
SECTIONS
{
    .text 0xE00000 : { *boot.o(.text) *(.text .text.* .rodata .rodata.*) }
    .data : { *(.data .data.*) }
    ASSERT(SIZEOF(.data) == 0, "ROM code cannot have initialised variables")
    .bss 0x800 (NOLOAD) : { *(.bss .bss.* COMMON) }
    ASSERT(. < 0x8000, "variables too close to the stack")
    /DISCARD/ : { *(.comment .note* .eh_frame* .gnu.attributes) }
}
