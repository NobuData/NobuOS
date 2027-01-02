| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS tests - the fonts, fill patterns and sines that define what the VDI
| draws, for a test program: it brings its own and does not look into the ROM.
        .section .rodata
        .globl  font6x6,font8x8,font8x16,patterns,hatches,sines,alert_pictures,logo_small,logo_tall
        .include "build/tables.inc"
        .even
        .include "build/patterns.inc"
        .even
sines:  .include "build/sines.inc"
