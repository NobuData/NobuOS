| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - VDI: what a workstation remembers, for vdi.s and shapes.s

        .equ    STATIONS,   32
        .equ    PENS,       16

        | A workstation; colors are already those of the hardware
        .equ    W_OWNER,    0           | base page; 0 = closed, 1 = stays for good
        .equ    W_X1,       4           | always a part of the screen
        .equ    W_Y1,       6
        .equ    W_X2,       8
        .equ    W_Y2,       10
        .equ    W_CLIP,     12          | as set by the program
        .equ    W_MODE,     14
        .equ    W_INTERIOR, 16
        .equ    W_STYLE,    18
        .equ    W_FPEN,     20          | the color number the program gave
        .equ    W_FCOLOR,   22
        .equ    W_EDGE,     24
        .equ    W_PATTERN,  26          | address; 0 = solid
        .equ    W_TPEN,     30
        .equ    W_TCOLOR,   32
        .equ    W_HALIGN,   34
        .equ    W_VALIGN,   36
        .equ    W_USER,     38          | 16 words
        .equ    W_LTYPE,    70
        .equ    W_LPEN,     72
        .equ    W_LCOLOR,   74
        .equ    W_LUSER,    76          | the user's dashes
        .equ    W_LENDS,    78          | 2 words
        .equ    W_LWIDTH,   82          | odd, 1 to 127
        .equ    W_MTYPE,    84
        .equ    W_MSIZE,    86          | rows from the middle of a marker to its edge
        .equ    W_MPEN,     88
        .equ    W_MCOLOR,   90
        .equ    W_TFONT,    92          | 0 the font of the screen, 1 tiny, 2 small, 3 large
        .equ    W_TFX,      94          | effects
        .equ    W_TROT,     96          | quarter turns against the clock
        .equ    W_SHIFT,    7           | 128 bytes each

        | A font: rows, then distances from the base line, then points
        .equ    F_CELL,     0
        .equ    F_TOP,      2
        .equ    F_ASCENT,   4
        .equ    F_HALF,     6
        .equ    F_DESCENT,  8
        .equ    F_BOTTOM,   10
        .equ    F_POINT,    12
        .equ    F_ALIGN,    14          | from the point given to the top line, for each alignment
        .equ    F_WIDE,     26          | columns
        .equ    F_SIZE,     28
