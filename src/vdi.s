| SPDX-License-Identifier: Apache-2.0
| Copyright 2026 The NobuOS Authors
|
| NobuOS - VDI: workstations, attributes, filled rectangles, copies and text
|
| Every shape is clipped before anything is set up, so the Blitter never sees a
| hidden pixel.  Written from the published VDI documentation.
|
| Inside a call: a1 = workstation, a2 = contrl, a3 = intin, a4 = ptsin,
| a5 = intout, a6 = ptsout.  The entry code keeps every register of the caller
| but d0.  Drawing calls have no results and move the workstation to a5, because
| the drawing routines keep d2-d7/a2-a6.

        .include "src/hw.inc"
        .text
        .globl  vdi_init,vdi_release,vdi_keep,gem,vdi_direct,patterns,hatches,pen
        .globl  vdi_fill,vdi_area,vdi_how,vdi_missing,vdi_pline,vdi_thin
        .globl  vdi_font,vdi_stamp

        .include "src/vdi.inc"

        .macro  RESULTS points,words
        .if     \points
        move.w  #\points,4(a2)
        .endif
        .if     \words
        move.w  #\words,8(a2)
        .endif
        .endm

| void vdi_init(void)
vdi_init:
        lea     stations,a0
        move.w  #STATIONS*128/4-1,d0
1:      clr.l   (a0)+
        dbra    d0,1b
        rts

| Close every workstation of the program d0.       changes d0-d2/a0-a2
vdi_release:
        move.l  d0,-(sp)
        bsr     mouse_release
        move.l  (sp)+,d0
        moveq   #0,d1
        bsr     1f
        bra     last_one
| They stay open for good, with a program that stays.
vdi_keep:
        moveq   #1,d1
1:      lea     stations,a0
        move.w  d2,-(sp)
        moveq   #STATIONS-1,d2
2:      cmp.l   (a0),d0
        bne     3f
        move.l  d1,(a0)
3:      lea     128(a0),a0
        dbra    d2,2b
        move.w  (sp)+,d2
        rts

| ------------------------------------------------------------------ entry ---
        | a0 = parameter block: find the call and the workstation, and do it.
        .macro  DO_CALL
        movem.l (a0),a2-a6
        clr.w   4(a2)               | points and words in the answer
        clr.w   8(a2)
        move.w  (a2),d0
        cmpi.w  #LAST,d0
        bhi     .Ld2\@
        add.w   d0,d0
        lea     calls(pc),a0
        adda.w  (a0,d0.w),a0
        move.w  12(a2),d1           | handles count from 1
        subq.w  #1,d1
        cmpi.w  #STATIONS,d1
        bhs     .Ld1\@
        lsl.w   #W_SHIFT,d1
        lea     stations,a1
        adda.w  d1,a1
        tst.l   (a1)
        beq     .Ld1\@
.Ld0\@: jsr     (a0)
        bra.s   .Ld9\@
.Ld1\@: cmpi.w  #1*2,d0             | no such workstation: only good to open one
        beq     .Ld0\@
        cmpi.w  #100*2,d0
        beq     .Ld0\@
        bra.s   .Ld9\@
.Ld2\@: move.w  (a2),d0
        bsr     missing
.Ld9\@:
        .endm

| Trap 2.  d0 = 115 and d1 = parameter block for the VDI; 200 for the AES, see gem.s.
| Questions about GDOS come here too: d0 stays as it is for those, which is how a
| program learns that there is none.
gem:    cmpi.w  #115,d0
        bne     no_vdi_call
        movem.l d1-d7/a0-a6,-(sp)
        move.l  d1,a0
        DO_CALL
        movem.l (sp)+,d1-d7/a0-a6
        rte
| void vdi_direct(void *const block[5])     the same for the AES, without a trap
vdi_direct:
        move.l  4(sp),a0
        movem.l d2-d7/a2-a6,-(sp)
        DO_CALL
        movem.l (sp)+,d2-d7/a2-a6
        rts
| A call that is not there: a2 = contrl.  It is noted, and nothing else happens.
vdi_missing:
no_vdi: move.w  (a2),d0
missing:
        moveq   #2,d1
        bra     note
no_vdi_call:
        cmpi.w  #200,d0
        beq     aes_trap
        cmpi.w  #201,d0
        beq     aes_trap
        movem.l d0-d1/a0,-(sp)
        moveq   #2,d1
        bsr     note
        movem.l (sp)+,d0-d1/a0
        rte

        .macro  OP number,routine
        .rept   \number-((.-calls)/2)
        .word   no_vdi-calls
        .endr
        .word   \routine-calls
        .endm
calls:  OP      1,v_opnwk
        OP      2,v_clswk
        OP      3,v_clrwk
        OP      6,v_pline
        OP      7,v_pmarker
        OP      8,v_gtext
        OP      9,v_fillarea
        OP      11,v_gdp
        OP      12,vst_height
        OP      13,vst_rotation
        OP      14,vs_color
        OP      15,vsl_type
        OP      16,vsl_width
        OP      17,vsl_color
        OP      18,vsm_type
        OP      19,vsm_height
        OP      20,vsm_color
        OP      21,vst_font
        OP      22,vst_color
        OP      23,vsf_interior
        OP      24,vsf_style
        OP      25,vsf_color
        OP      26,vq_color
        OP      32,vswr_mode
        OP      35,vql_attributes
        OP      36,vqm_attributes
        OP      37,vqf_attributes
        OP      38,vqt_attributes
        OP      39,vst_alignment
        OP      100,v_opnvwk
        OP      101,v_clswk
        OP      102,vq_extnd
        OP      103,v_contourfill
        OP      104,vsf_perimeter
        OP      105,v_get_pixel
        OP      106,vst_effects
        OP      107,vst_point
        OP      108,vsl_ends
        OP      109,vro_cpyfm
        OP      111,vsc_form
        OP      112,vsf_udpat
        OP      113,vsl_udsty
        OP      114,vr_recfl
        OP      116,vqt_extent
        OP      117,vqt_width
        OP      118,vex_timv
        OP      121,vrt_cpyfm
        OP      122,v_show_c
        OP      123,v_hide_c
        OP      124,vq_mouse
        OP      125,vex_butv
        OP      126,vex_motv
        OP      127,vex_curv
        OP      128,vq_key_s
        OP      129,vs_clip
        OP      131,vqt_fontinfo
        .equ    LAST,131

| ----------------------------------------------------------- workstations ---

| -> a0 = the description of the current screen
        .macro  SCREEN reg
        moveq   #0,d0
        move.b  sshiftmd.w,d0
        lsl.w   #4,d0
        lea     screens(pc),\reg
        adda.w  d0,\reg
        .endm
        | The same without changing d0.w
        .macro  SCREEN_KEEP
        move.w  d0,-(sp)
        SCREEN  a0
        move.w  (sp)+,d0
        .endm
        .equ    S_LINE,     0           | bytes per line
        .equ    S_PLANES,   2
        .equ    S_X,        4           | last column and line
        .equ    S_Y,        6
        .equ    S_PIXEL,    8           | width in micrometers
        .equ    S_PENS,     10
        .equ    S_FONT,     12          | its font: 2 small, 3 large
screens:
        .word   160,4,319,199,338,16,2,0
        .word   160,2,639,199,169,4,2,0
        .word   80,1,639,399,372,2,3,0
        | The fonts; vdi.inc says what the numbers are
tiny:   .word   6,4,4,3,1,1,8, 4,1,0,5,5,0, 6
small:  .word   8,6,6,4,1,1,9, 6,2,0,7,7,0, 8
large:  .word   16,13,11,8,2,2,10, 13,5,2,15,15,0, 8

| The hardware color of each pen
pens16: .byte   0,15,1,2,4,6,3,5,7,8,9,10,12,14,11,13
pens4:  .byte   0,3,1,2
pens2:  .byte   0,1

| d0 = pen -> d1 = its hardware color; pens there are not become 1.  changes a0
pen:    SCREEN_KEEP
        cmp.w   S_PENS(a0),d0
        blo     1f
        moveq   #1,d0
1:      move.w  S_PLANES(a0),d1
        lea     pens16(pc),a0
        cmpi.w  #4,d1
        beq     2f
        lea     pens4(pc),a0
        cmpi.w  #2,d1
        beq     2f
        lea     pens2(pc),a0
2:      moveq   #0,d1
        move.b  (a0,d0.w),d1
        rts

| void v_opnwk(short in[11], short *handle, short out[57])
| The screen itself.  Switches the text cursor off and clears the screen.
v_opnwk:
        move.l  a2,-(sp)
        clr.l   -(sp)
        move.l  sp,a0
        bsr     cursconf
        addq.l  #4,sp
        move.l  (sp)+,a2
        bsr     v_opnvwk
        tst.w   12(a2)
        beq     1f
        move.l  a1,a5
        bra     v_clrwk_a5
1:      rts

| void v_opnvwk(short in[11], short *handle, short out[57])
v_opnvwk:
        lea     stations,a1
        moveq   #1,d1
1:      tst.l   (a1)
        beq     2f
        lea     128(a1),a1
        addq.w  #1,d1
        cmpi.w  #STATIONS,d1
        bls     1b
        clr.w   12(a2)              | none left
        rts
2:      move.w  d1,12(a2)
        tst.w   mouse_on
        bne     21f
        move.w  #1,mouse_on
        move.l  a1,-(sp)
        bsr     mouse_open
        move.l  (sp)+,a1
21:     move.l  run,(a1)
        move.w  #1,W_MODE(a1)
        move.w  #1,W_EDGE(a1)
        clr.l   W_HALIGN(a1)
        clr.l   W_TFONT(a1)         | the font of the screen, plain
        clr.w   W_TROT(a1)
        clr.w   W_CLIP(a1)
        bsr     no_clip
        lea     W_USER(a1),a0
        moveq   #16-1,d1            | the user's pattern starts out solid
        moveq   #-1,d0
3:      move.w  d0,(a0)+
        dbra    d1,3b
        clr.l   W_LENDS(a1)
        move.w  d0,W_LUSER(a1)
        move.w  #1,W_LWIDTH(a1)
        move.w  #5,W_MSIZE(a1)
        move.w  6(a3),d0
        bsr     set_marker_type
        move.w  8(a3),d0
        bsr     set_marker_color
        move.w  2(a3),d0
        bsr     set_line_type
        move.w  4(a3),d0
        bsr     set_line_color
        move.w  12(a3),d0
        bsr     set_text_color
        move.w  14(a3),d0
        bsr     set_interior
        move.w  16(a3),d0
        bsr     set_style
        move.w  18(a3),d0
        bsr     set_fill_color
| What v_opnwk and vq_extnd tell about the device: 45 words and 6 points
describe:
        RESULTS 6,45
        lea     device(pc),a0
        moveq   #45-1,d0
1:      move.w  (a0)+,(a5)+
        dbra    d0,1b
        moveq   #12-1,d0
2:      move.w  (a0)+,(a6)+
        dbra    d0,2b
        lea     -45*2(a5),a5
        SCREEN  a0
        move.w  S_X(a0),(a5)
        move.w  S_Y(a0),2(a5)
        move.w  S_PIXEL(a0),6(a5)
        move.w  S_PENS(a0),26(a5)
        cmpi.w  #1,S_PLANES(a0)
        bne     3f
        clr.w   70(a5)              | not a color device
        move.w  #2,78(a5)
        rts
3:      lea     small(pc),a0        | the letters are smaller
        move.w  F_TOP(a0),d0
        move.w  d0,-22(a6)
        move.w  d0,-18(a6)
        rts
        | Only what there is: no markers or curves yet
device: .word   0,0,0,0,372         | size, exact scaling, pixel size
        .word   1,7,1,0,0           | text sizes; line types, widths; markers, sizes
        .word   1,24,12,0,1         | fonts, patterns, hatches, colors, shapes
        .word   1,-1,-1,-1,-1,-1,-1,-1,-1,-1
        .word   3,-1,-1,-1,-1,-1,-1,-1,-1,-1
        .word   1,0,0,0,4096        | color, rotation, areas, cell arrays, palette
        .word   2,0,0,0,2           | input: only the mouse, both ways
        .word   7,13,7,13,1,0,1,0,0,0,0,0

| void vq_extnd(short handle, short flag, short out[57])
vq_extnd:
        tst.w   (a3)
        beq     describe
        RESULTS 6,45
        lea     extended(pc),a0
        moveq   #45-1,d0
1:      move.w  (a0)+,(a5)+
        dbra    d0,1b
        SCREEN  a0
        move.w  S_PLANES(a0),8-90(a5)
        move.w  W_CLIP(a1),38-90(a5)
        move.l  W_X1(a1),(a6)+
        move.l  W_X2(a1),(a6)+
        clr.l   (a6)+
        clr.l   (a6)+
        clr.l   (a6)+
        clr.l   (a6)+
        rts
extended:
        .word   4,1,0,0,0,1,500,0,0,4   | one screen, colors, no effects, planes, ...
        .word   0,1,0,0,512,-1,0,0,0,0     | ..., corners of a filled area, ...
        .rept   25
        .word   0
        .endr

| void v_clswk(short handle), void v_clsvwk(short handle)
v_clswk:
        clr.l   (a1)
| Was that the last one?                    changes d0-d2/a0-a2
last_one:
        bsr     any_open
        bne     1f
        tst.w   mouse_on
        beq     1f
        clr.w   mouse_on
        bsr     mouse_close
1:      rts
| -> ne if a workstation is open            changes d0/a0
any_open:
        lea     stations,a0
        moveq   #STATIONS-1,d0
1:      tst.l   (a0)
        bne     2f
        lea     128(a0),a0
        dbra    d0,1b
        moveq   #0,d0
2:      rts

| void v_clrwk(short handle)
v_clrwk:
        move.l  a1,a5
v_clrwk_a5:
        SCREEN  a0
        clr.l   -(sp)               | solid
        move.w  #1,-(sp)
        clr.w   -(sp)
        move.l  S_X(a0),-(sp)
        clr.l   -(sp)
        pea     (sp)
        bsr     blit_fill
        lea     20(sp),sp
        rts

| void vs_clip(short handle, short flag, short rectangle[4])
vs_clip:
        move.w  (a3),d0
        move.w  d0,W_CLIP(a1)
        beq     no_clip
        movem.w (a4),d0-d3
        bsr     sort
        SCREEN_KEEP
        tst.w   d0
        bge     1f
        moveq   #0,d0
1:      tst.w   d1
        bge     2f
        moveq   #0,d1
2:      cmp.w   S_X(a0),d2
        ble     3f
        move.w  S_X(a0),d2
3:      cmp.w   S_Y(a0),d3
        ble     4f
        move.w  S_Y(a0),d3
4:      movem.w d0-d3,W_X1(a1)      | nothing left of it: x1 > x2 or y1 > y2
        rts
no_clip:
        SCREEN  a0
        clr.l   W_X1(a1)
        move.l  S_X(a0),W_X2(a1)
        rts

| Put corners d0-d3 in order.
sort:   cmp.w   d0,d2
        bge     1f
        exg     d0,d2
1:      cmp.w   d1,d3
        bge     2f
        exg     d1,d3
2:      rts

| -------------------------------------------------------------- attributes ---

| short vswr_mode(short handle, short mode)
vswr_mode:
        move.w  (a3),d0
        subq.w  #1,d0
        cmpi.w  #4,d0
        blo     1f
        moveq   #0,d0
1:      addq.w  #1,d0
        move.w  d0,W_MODE(a1)
answer: move.w  d0,(a5)
        RESULTS 0,1
        rts

| short vsl_type(short handle, short type)      1 solid, 2-6 dashes, 7 the user's own
vsl_type:
        move.w  (a3),d0
        bsr     set_line_type
        bra     answer
set_line_type:
        subq.w  #1,d0
        cmpi.w  #7,d0
        blo     1f
        moveq   #0,d0
1:      addq.w  #1,d0
        move.w  d0,W_LTYPE(a1)
        rts
        | Sixteen pixels of types 1 to 6
dashes: .word   0xFFFF,0xFFF0,0xC0C0,0xFF18,0xFF00,0xF191

| void vsl_udsty(short handle, short dashes)
vsl_udsty:
        move.w  (a3),W_LUSER(a1)
        rts

| short vsl_color(short handle, short pen)
vsl_color:
        move.w  (a3),d0
        bsr     set_line_color
        bra     answer
set_line_color:
        bsr     pen
        move.w  d0,W_LPEN(a1)
        move.w  d1,W_LCOLOR(a1)
        rts

| short vsl_width(short handle, short width)    odd, from 1 to 127: an even one is one less
vsl_width:
        move.w  (a4),d0
        cmpi.w  #1,d0
        bge     1f
        moveq   #1,d0
1:      cmpi.w  #127,d0
        ble     2f
        moveq   #127,d0
2:      subq.w  #1,d0
        andi.w  #-2,d0
        addq.w  #1,d0
        move.w  d0,W_LWIDTH(a1)
        move.w  d0,(a6)+
        clr.w   (a6)
        RESULTS 1,0
        rts

| void vsl_ends(short handle, short first, short last)      0 cut off, 1 an arrow, 2 round
vsl_ends:
        move.l  (a3),d0
        cmpi.w  #2,d0
        bls     1f
        clr.w   d0
1:      swap    d0
        cmpi.w  #2,d0
        bls     2f
        clr.w   d0
2:      swap    d0
        move.l  d0,W_LENDS(a1)
        rts

| short vsm_type(short handle, short type)      1 dot, 2 plus, 3 star, 4 square, 5 cross, 6 diamond
vsm_type:
        move.w  (a3),d0
        bsr     set_marker_type
        bra     answer
set_marker_type:
        subq.w  #1,d0
        cmpi.w  #6,d0
        blo     1f
        moveq   #2,d0
1:      addq.w  #1,d0
        move.w  d0,W_MTYPE(a1)
        rts

| short vsm_color(short handle, short pen)
vsm_color:
        move.w  (a3),d0
        bsr     set_marker_color
        bra     answer
set_marker_color:
        bsr     pen
        move.w  d0,W_MPEN(a1)
        move.w  d1,W_MCOLOR(a1)
        rts

| short vsm_height(short handle, short height)      odd, from 1 to 199: an even one is one less
| -> how wide and high markers are now; they look as wide as they are high
vsm_height:
        move.w  2(a4),d0
        cmpi.w  #1,d0
        bge     1f
        moveq   #1,d0
1:      cmpi.w  #199,d0
        ble     2f
        move.w  #199,d0
2:      subq.w  #1,d0
        lsr.w   #1,d0
        move.w  d0,W_MSIZE(a1)
        bsr     marker_size
        RESULTS 1,0
        rts
| -> (a6) = how wide and high the markers of workstation a1 are     changes d0-d1
marker_size:
        move.w  W_MSIZE(a1),d0
        jsr     shapes_across
        add.w   d0,d0
        addq.w  #1,d0
        move.w  d0,(a6)
        move.w  W_MSIZE(a1),d0
        add.w   d0,d0
        addq.w  #1,d0
        move.w  d0,2(a6)
        rts

| void vqm_attributes(short handle, short out[3], short size[2])
vqm_attributes:
        move.w  W_MTYPE(a1),(a5)+
        move.w  W_MPEN(a1),(a5)+
        move.w  W_MODE(a1),(a5)
        bsr     marker_size
        RESULTS 1,3
        rts

| void v_pmarker(short handle, short count, short points[])
v_pmarker:
        jmp     shapes_markers

| void vql_attributes(short handle, short out[4])
vql_attributes:
        move.w  W_LTYPE(a1),(a5)+
        move.w  W_LPEN(a1),(a5)+
        move.w  W_MODE(a1),(a5)+
        move.l  W_LENDS(a1),(a5)
        move.w  W_LWIDTH(a1),(a6)+
        clr.w   (a6)
        RESULTS 1,5
        rts

| short vsf_interior(short handle, short interior)
| 0 hollow, 1 solid, 2 pattern, 3 hatch, 4 the user's own
vsf_interior:
        move.w  (a3),d0
        bsr     set_interior
        move.w  W_INTERIOR(a1),d0
        bra     answer
set_interior:
        cmpi.w  #4,d0
        bls     1f
        moveq   #0,d0
1:      move.w  d0,W_INTERIOR(a1)
        bra     choose

| short vsf_style(short handle, short style)    pattern 1-24 or hatch 1-12
vsf_style:
        move.w  (a3),d0
        bsr     set_style
        move.w  W_STYLE(a1),d0
        bra     answer
set_style:
        move.w  d0,W_STYLE(a1)
choose: move.w  W_INTERIOR(a1),d0
        subq.w  #2,d0
        blo     3f                  | hollow or solid
        beq     1f
        subq.w  #1,d0
        beq     2f
        lea     W_USER(a1),a0
        bra     5f
1:      lea     patterns-32,a0
        moveq   #24,d1
        bra     4f
2:      lea     hatches-32,a0
        moveq   #12,d1
4:      move.w  W_STYLE(a1),d0
        subq.w  #1,d0
        cmp.w   d1,d0
        blo     41f
        moveq   #0,d0
41:     addq.w  #1,d0
        move.w  d0,W_STYLE(a1)
        lsl.w   #5,d0
        adda.w  d0,a0
5:      move.l  a0,W_PATTERN(a1)
        rts
3:      clr.l   W_PATTERN(a1)
        rts

| short vsf_color(short handle, short pen)
vsf_color:
        move.w  (a3),d0
        bsr     set_fill_color
        bra     answer
set_fill_color:
        bsr     pen
        move.w  d0,W_FPEN(a1)
        move.w  d1,W_FCOLOR(a1)
        rts

| short vst_color(short handle, short pen)
vst_color:
        move.w  (a3),d0
        bsr     set_text_color
        bra     answer
set_text_color:
        bsr     pen
        move.w  d0,W_TPEN(a1)
        move.w  d1,W_TCOLOR(a1)
        rts

| short vsf_perimeter(short handle, short on)
vsf_perimeter:
        move.w  (a3),d0
        beq     1f
        moveq   #1,d0
1:      move.w  d0,W_EDGE(a1)
        bra     answer

| void vsf_udpat(short handle, short pattern[16], short planes)    one plane
vsf_udpat:
        lea     W_USER(a1),a0
        moveq   #8-1,d0
1:      move.l  (a3)+,(a0)+
        dbra    d0,1b
        rts

| void vst_alignment(short handle, short h, short v, short *h, short *v)
vst_alignment:
        move.w  (a3),d0
        cmpi.w  #2,d0
        bls     1f
        moveq   #0,d0
1:      move.w  2(a3),d1
        cmpi.w  #5,d1
        bls     2f
        moveq   #0,d1
2:      movem.w d0-d1,W_HALIGN(a1)
        movem.w d0-d1,(a5)
        RESULTS 0,2
        rts

| short vst_rotation(short handle, short angle)     in tenths of a degree, against the clock
| Text goes right, up, left or down: the nearest of those.
vst_rotation:
        move.w  (a3),d0
1:      tst.w   d0
        bpl     2f
        addi.w  #3600,d0
        bra     1b
2:      cmpi.w  #3600,d0
        blt     3f
        subi.w  #3600,d0
        bra     2b
3:      addi.w  #450,d0
        andi.l  #0xFFFF,d0
        divu    #900,d0
        andi.w  #3,d0
        move.w  d0,W_TROT(a1)
        mulu    #900,d0
        bra     answer
| short vst_effects(short handle, short effects)
| 1 bold, 2 light, 4 slanted, 8 underlined, 16 outlined
vst_effects:
        move.w  (a3),d0
        andi.w  #0x1F,d0
        move.w  d0,W_TFX(a1)
        bra     answer
| short vst_font(short handle, short font)
vst_font:
        moveq   #1,d0
        bra     answer
| short vst_point(short handle, short point, short *w, short *h, short *cw, short *ch)
| The largest of the three fonts that is not larger: 8, 9 or 10 points
vst_point:
        move.w  (a3),d0
        moveq   #3,d1
        cmpi.w  #10,d0
        bge     1f
        moveq   #2,d1
        cmpi.w  #9,d0
        bge     1f
        moveq   #1,d1
1:      move.w  d1,W_TFONT(a1)
        bsr     font
        move.w  F_POINT(a0),(a5)
        RESULTS 0,1
        bra     sizes
| void vst_height(short handle, short height, short *w, short *h, short *cw, short *ch)
| The same by the rows from the base line to the top: 4, 6 or 13
vst_height:
        move.w  2(a4),d0
        moveq   #3,d1
        cmpi.w  #13,d0
        bge     1f
        moveq   #2,d1
        cmpi.w  #6,d0
        bge     1f
        moveq   #1,d1
1:      move.w  d1,W_TFONT(a1)
        bsr     font
sizes:  move.w  F_WIDE(a0),d0
        move.w  d0,4(a6)
        subq.w  #1,d0
        move.w  d0,(a6)
        move.w  F_TOP(a0),2(a6)
        move.w  F_CELL(a0),6(a6)
        RESULTS 2,0
        rts

| a1 = workstation -> a0 = measurements of its font, d0 = which: 1 tiny, 2 small, 3 large
| A workstation that has not chosen has the font of the screen.
vdi_font:
font:   move.w  W_TFONT(a1),d0
        bne     1f
        SCREEN  a0
        move.w  S_FONT(a0),d0
1:      move.w  d0,-(sp)
        subq.w  #1,d0
        mulu    #F_SIZE,d0
        lea     tiny(pc),a0
        adda.w  d0,a0
        move.w  (sp)+,d0
        rts

| void vqf_attributes(short handle, short out[5])
vqf_attributes:
        move.w  W_INTERIOR(a1),(a5)+
        move.w  W_FPEN(a1),(a5)+
        move.w  W_STYLE(a1),(a5)+
        move.w  W_MODE(a1),(a5)+
        move.w  W_EDGE(a1),(a5)
        RESULTS 0,5
        rts

| void vqt_attributes(short handle, short out[10])
vqt_attributes:
        move.w  #1,(a5)+
        move.w  W_TPEN(a1),(a5)+
        move.w  W_TROT(a1),d0
        mulu    #900,d0
        move.w  d0,(a5)+
        move.l  W_HALIGN(a1),(a5)+
        move.w  W_MODE(a1),(a5)
        bsr     font
        bsr     sizes
        RESULTS 0,6
        rts

| void vqt_extent(short handle, char *text, short box[8])
vqt_extent:
        jmp     text_extent

| short vqt_width(short handle, short character, short *w, short *left, short *right)
vqt_width:
        jsr     text_sizes
        move.w  d0,d2
        move.w  (a3),d0
        move.w  d0,d1
        subi.w  #32,d1
        cmpi.w  #96,d1
        blo     1f
        moveq   #-1,d0              | not in the font
1:      move.w  d2,(a6)+
        clr.w   (a6)+
        clr.l   (a6)+
        clr.l   (a6)
        RESULTS 3,0
        bra     answer

| void vqt_fontinfo(short handle, short *first, short *last, short distances[5], ...)
vqt_fontinfo:
        jsr     text_sizes
        move.w  #32,(a5)+
        move.w  #127,(a5)
        move.w  d0,(a6)+
        move.w  F_BOTTOM(a0),(a6)+
        clr.w   (a6)+
        move.w  F_DESCENT(a0),(a6)+
        clr.w   (a6)+
        move.w  F_HALF(a0),(a6)+
        clr.w   (a6)+
        move.w  F_ASCENT(a0),(a6)+
        clr.w   (a6)+
        move.w  F_TOP(a0),(a6)
        RESULTS 5,2
        rts

| ------------------------------------------------------------------ colors ---

| void vs_color(short handle, short pen, short rgb[3])   0 to 1000 each
| The STE shows 16 levels of each.
vs_color:
        move.w  (a3)+,d0
        cmpi.w  #PENS,d0
        bhs     9f
        move.w  d0,d2
        mulu    #6,d2
        lea     asked,a0
        adda.w  d2,a0
        moveq   #0,d3               | d3 = the color, 4 bits a gun
        moveq   #3-1,d4
1:      move.w  (a3)+,d1
        bpl     2f
        moveq   #0,d1
2:      cmpi.w  #1000,d1
        ble     3f
        move.w  #1000,d1
3:      move.w  d1,(a0)+
        mulu    #15,d1
        addi.w  #500,d1
        divu    #1000,d1
        lsl.w   #4,d3
        or.w    d1,d3
        dbra    d4,1b
        move.w  d0,d5
        SCREEN  a0
        cmp.w   S_PENS(a0),d5
        bhs     9f
        cmpi.w  #1,S_PLANES(a0)
        beq     9f                  | a mono monitor has no colors
        move.w  d5,d0
        bsr     pen
        move.w  d3,d0               | the lowest bit of a gun is its bit 3
        lsr.w   #1,d0
        andi.w  #0x777,d0
        andi.w  #0x111,d3
        lsl.w   #3,d3
        or.w    d3,d0
        add.w   d1,d1
        lea     PALETTE.w,a0
        move.w  d0,(a0,d1.w)
9:      rts

| short vq_color(short handle, short pen, short flag, short rgb[3])
| flag 0 = as asked for, 1 = as shown; -1 if there is no such pen
vq_color:
        RESULTS 0,4
        movem.w (a3),d2-d3
        SCREEN  a0
        cmp.w   S_PENS(a0),d2
        blo     1f
        move.w  #-1,(a5)
        rts
1:      move.w  d2,(a5)+
        tst.w   d3
        bne     2f
        mulu    #6,d2
        lea     asked,a0
        adda.w  d2,a0
        move.l  (a0)+,(a5)+
        move.w  (a0),(a5)
        rts
2:      move.w  d2,d0
        bsr     pen
        add.w   d1,d1
        lea     PALETTE.w,a0
        move.w  (a0,d1.w),d3
        moveq   #3-1,d4
3:      lsl.w   #4,d3               | the next gun is in bits 15-12: 0321 -> 3210
        move.w  d3,d1
        rol.w   #4,d1
        moveq   #7,d0
        and.w   d1,d0
        add.w   d0,d0
        btst    #3,d1
        beq     4f
        addq.w  #1,d0
4:      mulu    #1000,d0
        addq.l  #7,d0
        divu    #15,d0
        move.w  d0,(a5)+
        dbra    d4,3b
        rts

| ------------------------------------------------------------------- lines ---

| void v_pline(short handle, short count, short points[])
| Dashes go on around the corners.  With XOR, the lines leave out the point they
| share with the next one, because drawing it twice would remove it.
vdi_pline:                              | shapes.s draws arcs with it
v_pline:
        cmpi.w  #1,W_LWIDTH(a1)
        bne     1f
        tst.l   W_LENDS(a1)
        beq     vdi_thin
1:      jmp     shapes_wide             | wide, or with ends
| The line itself, one pixel wide: a1 = workstation, a2 = contrl, a4 = ptsin
vdi_thin:
        move.l  a1,a5
        move.w  2(a2),d7
        subq.w  #2,d7                       | lines - 1
        bmi     9f
        move.l  W_X2(a5),-(sp)
        move.l  W_X1(a5),-(sp)
        clr.w   -(sp)
        move.w  W_LUSER(a5),d0
        move.w  W_LTYPE(a5),d1
        subq.w  #1,d1
        cmpi.w  #6,d1
        beq     1f
        add.w   d1,d1
        lea     dashes(pc),a0
        move.w  (a0,d1.w),d0
1:      move.w  d0,-(sp)
        move.w  W_MODE(a5),-(sp)
        move.w  W_LCOLOR(a5),-(sp)
        subq.l  #8,sp

        moveq   #0,d6                       | d6 = 1 if it ends where it began
        tst.w   d7
        beq     2f
        move.w  d7,d0
        ext.l   d0
        addq.l  #1,d0
        lsl.l   #2,d0
        move.l  (a4,d0.l),d0
        cmp.l   (a4),d0
        bne     2f
        moveq   #1,d6

2:      move.l  (a4)+,(sp)
        move.l  (a4),4(sp)
        cmpi.w  #3,10(sp)
        bne     4f
        moveq   #1,d0
        tst.w   d7
        bne     3f
        move.w  d6,d0
3:      move.w  d0,14(sp)
4:      pea     (sp)
        bsr     line
        addq.l  #4,sp
        move.w  12(sp),d0
        cmpi.w  #-1,d0
        beq     7f
        movem.w (sp),d1-d4                  | as many pixels further on
        sub.l   d1,d3
        bpl     5f
        neg.l   d3
5:      sub.l   d2,d4
        bpl     6f
        neg.l   d4
6:      cmp.l   d4,d3
        bge     61f
        move.l  d4,d3
61:     rol.w   d3,d0
        move.w  d0,12(sp)
7:      dbra    d7,2b
        lea     24(sp),sp
9:      rts

| --------------------------------------------------------------- rectangles ---

| Fill the visible part of a rectangle.
| a5 = workstation, d0-d3 = corners in order, d4 = hardware color, d5 = mode,
| d6 = address of the pattern or 0            changes d0-d3/a0-a1
        .macro  CLIP hidden
        cmp.w   W_X1(a5),d0
        bge.s   .Lc1\@
        move.w  W_X1(a5),d0
.Lc1\@: cmp.w   W_X2(a5),d2
        ble.s   .Lc2\@
        move.w  W_X2(a5),d2
.Lc2\@: cmp.w   d0,d2
        blt     \hidden
        cmp.w   W_Y1(a5),d1
        bge.s   .Lc3\@
        move.w  W_Y1(a5),d1
.Lc3\@: cmp.w   W_Y2(a5),d3
        ble.s   .Lc4\@
        move.w  W_Y2(a5),d3
.Lc4\@: cmp.w   d1,d3
        blt     \hidden
        .endm
| Fill the visible part of a rectangle; see above.  Also for shapes.s.
vdi_fill:
fill:   CLIP    9f
        move.l  d6,-(sp)
        movem.w d0-d5,-(sp)
        pea     (sp)
        bsr     blit_fill
        lea     20(sp),sp
9:      rts

| void vr_recfl(short handle, short corners[4])      without an edge
vr_recfl:
        move.l  a1,a5
        movem.w (a4),d0-d3
        bsr     sort
| The same with the fill attributes of workstation a5        changes d0-d6/a0-a1
vdi_area:
area:   movem.w W_MODE(a5),d5-d6    | mode, interior
        move.w  W_FCOLOR(a5),d4
        tst.w   d6
        beq     2f
        cmpi.w  #1,d6
        beq     1f
        move.l  W_PATTERN(a5),d6
        bra     fill
1:      moveq   #0,d6               | solid
        cmpi.w  #4,d5
        bne     fill
        rts                         | reverse draws where the pattern is not
2:      moveq   #0,d6               | hollow: nothing but background
        subq.w  #1,d5
        beq     3f
        subq.w  #3,d5
        bne     9b
        moveq   #1,d5
        bra     fill
3:      moveq   #1,d5
        moveq   #0,d4
        bra     fill

| The fill attributes of workstation a5, as `area` reads them, for rows.
| -> d4 = color, d5 = mode, or 0 if nothing is drawn, d6 = pattern or 0
vdi_how:
        movem.w W_MODE(a5),d5-d6
        move.w  W_FCOLOR(a5),d4
        tst.w   d6
        beq     2f
        cmpi.w  #1,d6
        beq     1f
        move.l  W_PATTERN(a5),d6
        rts
1:      moveq   #0,d6
        cmpi.w  #4,d5
        bne     9f
        moveq   #0,d5               | reverse draws where the pattern is not: nowhere
        rts
2:      moveq   #0,d6               | hollow: nothing but background
        subq.w  #1,d5
        beq     3f
        subq.w  #3,d5
        beq     4f
        moveq   #0,d5
        rts
3:      moveq   #0,d4
4:      moveq   #1,d5
9:      rts

v_round:
        jmp     shapes_round
| void v_fillarea(short handle, short count, short points[])
v_fillarea:
        jmp     shapes_fillarea
| void v_contourfill(short handle, short x, short y, short color)
v_contourfill:
        jmp     shapes_contour
| void v_get_pixel(short handle, short x, short y, short *bits, short *pen)
v_get_pixel:
        jmp     shapes_pixel

| Generalized drawing primitives: contrl[5] says which.  The round ones are in shapes.s.
v_gdp:  cmpi.w  #10,10(a2)
        bne     1f
        moveq   #1,d0               | v_justified
        jmp     text_styled
1:      cmpi.w  #1,10(a2)
        bne     v_round
| void v_bar(short handle, short corners[4])
| The edge is a solid line in the fill color.
v_bar:  move.l  a1,a5
        movem.w (a4),d0-d3
        bsr     sort
        tst.w   W_EDGE(a5)
        beq     area
        cmpi.w  #1,W_INTERIOR(a5)
        bne     1f
        cmpi.w  #4,W_MODE(a5)
        bne     area                | a solid bar is its own edge
        rts
1:      movem.w d0-d3,-(sp)
        addq.w  #1,d0
        addq.w  #1,d1
        subq.w  #1,d2
        subq.w  #1,d3
        cmp.w   d0,d2
        blt     2f
        cmp.w   d1,d3
        blt     2f
        bsr     area
2:      move.w  W_MODE(a5),d5
        cmpi.w  #4,d5
        beq     9f
        move.w  W_FCOLOR(a5),d4
        moveq   #0,d6
        movem.w (sp),d0-d3          | top
        move.w  d1,d3
        bsr     fill
        movem.w (sp),d0-d3          | bottom
        cmp.w   d1,d3
        beq     9f                  | no pixel is drawn twice, for XOR
        move.w  d3,d1
        bsr     fill
        movem.w (sp),d0-d3
        addq.w  #1,d1
        subq.w  #1,d3
        cmp.w   d1,d3
        blt     9f
        movem.w d1/d3,-(sp)
        move.w  d0,d2               | left
        bsr     fill
        movem.w (sp)+,d1/d3
        movem.w (sp),d0/d2          | y1 comes along in d2
        move.w  4(sp),d2
        cmp.w   d0,d2
        beq     9f
        move.w  d2,d0               | right
        bsr     fill
9:      addq.l  #8,sp
        rts

| ------------------------------------------------------------------ copies ---

| The four Blitter operations for a two-color source.
| d4 = color, d5 = mode 1-4, d6 = background for mode 1 -> d4.l = one a plane
        .macro  OPERATIONS
        subq.w  #1,d5
        lsl.w   #2,d5
        lea     ink(pc),a0
        adda.w  d5,a0
        moveq   #0,d0
        moveq   #4-1,d1
.Lo1\@: moveq   #0,d5
        lsr.w   #1,d4
        addx.w  d5,d5
        lsr.w   #1,d6
        bcc.s   .Lo2\@
        addq.w  #2,d5
.Lo2\@: lsl.l   #8,d0               | plane 0 ends up in the highest byte
        move.b  (a0,d5.w),d0
        dbra    d1,.Lo1\@
        .endm
        | {background clear, set} x {color clear, set} for each mode
ink:    .byte   0,3,12,15, 4,7,4,7, 6,6,6,6, 1,13,1,13

| Memory form a0 -> d2 = address, d3 = bytes per line, d4 = planes
form:   move.l  (a0),d2
        beq     1f
        move.w  12(a0),d4
        move.w  8(a0),d3
        mulu    d4,d3
        add.w   d3,d3
        rts
1:      SCREEN  a0
        move.l  _v_bas_ad.w,d2
        movem.w (a0),d3-d4
        rts

| void vro_cpyfm(short handle, short mode, short points[8], MFDB *from, MFDB *to)
| Copy with one of 16 logic operations, which are numbered like the Blitter's.
vro_cpyfm:
        moveq   #15,d0
        and.w   (a3),d0
        move.w  d0,d5
        lsl.w   #8,d0
        or.w    d5,d0
        move.w  d0,d5
        swap    d0
        move.w  d5,d0               | the same for every plane
        moveq   #0,d7
        bra     copy

| void vrt_cpyfm(short handle, short mode, short points[8], MFDB *from, MFDB *to,
|                short colors[2])
| Copy a one-plane source in two colors.
vrt_cpyfm:
        move.w  4(a3),d0
        bsr     pen
        move.w  d1,d6               | background
        move.w  2(a3),d0
        bsr     pen
        move.w  d1,d4
        move.w  (a3),d5
        cmpi.w  #4,d5
        bne     1f
        move.w  d6,d4               | reverse draws the background
1:      move.w  d5,d0
        subq.w  #1,d0
        cmpi.w  #4,d0
        blo     2f
        moveq   #1,d5
2:      OPERATIONS
        moveq   #1,d7

| d0 = operations, d7 = 1 for a one-plane source
copy:   move.l  a1,a5
        move.l  d0,-(sp)
        move.l  18(a2),a0           | to
        bsr     form
        move.l  d2,a3
        move.w  d3,a6
        move.w  d4,d5
        move.l  18(a2),a0
        move.l  (a0),-(sp)          | 0 = the screen
        move.l  14(a2),a0           | from
        bsr     form
        tst.w   d7
        beq     1f
        cmpi.w  #1,d4
        bra     2f
1:      cmp.w   d4,d5
2:      bne     8f                  | planes do not fit
        movem.w d4-d5,-(sp)
        move.w  a6,-(sp)            | bytes per line, to
        move.w  d3,-(sp)            | and from
        move.l  a3,-(sp)
        move.l  d2,-(sp)
        | Corners of the source, and the first one of the destination
        movem.w (a4)+,d0-d3
        bsr     sort
        movem.w (a4),d4-d7
        exg     d0,d4
        exg     d1,d5
        exg     d2,d6
        exg     d3,d7
        bsr     sort                | d0/d1 = where to
        sub.w   d0,d4
        sub.w   d1,d5               | from - to
        sub.w   d4,d6               | the size is that of the source
        sub.w   d5,d7
        move.w  d6,d2
        move.w  d7,d3
        tst.l   16(sp)              | only the screen is clipped
        bne     3f
        CLIP    9f
3:      sub.w   d0,d2
        addq.w  #1,d2               | width and height
        sub.w   d1,d3
        addq.w  #1,d3
        movem.w d2-d3,-(sp)
        movem.w d0-d1,-(sp)
        add.w   d4,d0
        add.w   d5,d1
        movem.w d0-d1,-(sp)
        move.l  32(sp),28(sp)       | the operations, where struct copy ends
        pea     (sp)
        bsr     blit_copy
        lea     12+4(sp),sp
9:      lea     16(sp),sp
8:      addq.l  #8,sp
        rts

| -------------------------------------------------------------------- text ---

| A picture of one plane in the color of text and the writing mode, clipped.
| a0 = its words, d0 d1 = where, d2 d3 = how wide and high, d4 = bytes in a row of it,
| a5 = workstation
vdi_stamp:
        movem.l d2-d7/a2-a3,-(sp)
        move.l  a0,a2
        move.w  d4,a3
        move.w  d0,d6
        move.w  d1,d7
        add.w   d0,d2
        subq.w  #1,d2
        add.w   d1,d3
        subq.w  #1,d3
        CLIP    9f
        move.w  W_MODE(a5),d5
        move.w  W_TCOLOR(a5),d4
        movem.w d0-d1/d6,-(sp)
        moveq   #0,d6
        OPERATIONS
        move.l  d0,a1
        movem.w (sp)+,d0-d1/d6
        move.l  a1,-(sp)            | operations
        SCREEN_KEEP
        move.w  S_PLANES(a0),-(sp)
        move.w  #1,-(sp)
        move.w  S_LINE(a0),-(sp)
        move.w  a3,-(sp)
        move.l  _v_bas_ad.w,-(sp)
        move.l  a2,-(sp)
        sub.w   d0,d2
        addq.w  #1,d2
        sub.w   d1,d3
        addq.w  #1,d3
        movem.w d2-d3,-(sp)
        movem.w d0-d1,-(sp)
        sub.w   d6,d0
        sub.w   d7,d1
        movem.w d0-d1,-(sp)
        pea     (sp)
        bsr     blit_copy
        lea     36(sp),sp
9:      movem.l (sp)+,d2-d7/a2-a3
        rts

| void v_gtext(short handle, short x, short y, char *text)
| Whole letters that are hidden are skipped.  If the rest is all visible, it goes
| the short way; if not, the Blitter's edge masks cut the letters.
v_gtext:
        move.l  a1,a5
        move.w  W_TFX(a1),d0
        or.w    W_TROT(a1),d0
        bne     1f
        move.w  W_TFONT(a1),d1
        beq     2f
        SCREEN  a0
        cmp.w   S_FONT(a0),d1
        beq     2f
1:      moveq   #0,d0               | another size, effects or a direction: text.s
        jmp     text_styled
2:      moveq   #0,d7
        move.w  6(a2),d7            | letters
        beq     9f
        cmpi.w  #2047,d7
        bls     1f
        move.w  #2047,d7
1:      bsr     font
        move.w  F_CELL(a0),d6
        movem.w (a4),d0-d1
        move.w  W_VALIGN(a5),d2
        add.w   d2,d2
        sub.w   F_ALIGN(a0,d2.w),d1 | d1 = top line
        move.w  W_HALIGN(a5),d2
        beq     3f
        move.w  d7,d3
        lsl.w   #3,d3
        subq.w  #1,d2
        bne     2f
        lsr.w   #1,d3               | center
2:      sub.w   d3,d0               | d0 = first column
        bvs     9f

3:      cmp.w   W_Y2(a5),d1
        bgt     9f
        move.w  d1,d3
        add.w   d6,d3
        subq.w  #1,d3               | d3 = last line
        cmp.w   W_Y1(a5),d3
        blt     9f
        move.w  W_X1(a5),d2
        sub.w   d0,d2               | columns hidden on the left
        bvs     9f
        ble     4f
        lsr.w   #3,d2
        sub.w   d2,d7
        ble     9f
        add.w   d2,a3
        add.w   d2,a3
        lsl.w   #3,d2
        add.w   d2,d0
4:      move.w  W_X2(a5),d2
        sub.w   d0,d2
        bvs     9f
        blt     9f
        asr.w   #3,d2
        addq.w  #1,d2               | letters that begin before the right edge
        cmp.w   d2,d7
        ble     5f
        move.w  d2,d7
5:      move.w  d7,d2
        lsl.w   #3,d2
        add.w   d0,d2
        subq.w  #1,d2               | d2 = last column

        move.w  #1,-(sp)            | letters are words
        move.w  d7,-(sp)
        move.l  a3,-(sp)
        move.w  W_MODE(a5),-(sp)
        move.w  W_TCOLOR(a5),-(sp)
        movem.w d0-d1,-(sp)
        cmp.w   W_X1(a5),d0
        blt     6f
        cmp.w   W_Y1(a5),d1
        blt     6f
        cmp.w   W_X2(a5),d2
        bgt     6f
        cmp.w   W_Y2(a5),d3
        bgt     6f
        pea     (sp)
        bsr     blit_text
        lea     20(sp),sp
9:      rts

6:      pea     (sp)
        movem.w d0-d3,-(sp)
        move.l  8(sp),a0
        bsr     text_build
        movem.w (sp)+,d0-d3
        addq.l  #4,sp
        movem.w (sp)+,d6-d7         | x y
        CLIP    8f
        move.w  W_MODE(a5),d5
        move.w  W_TCOLOR(a5),d4
        movem.w d0-d1/d6,-(sp)
        moveq   #0,d6
        OPERATIONS
        move.l  d0,a3
        movem.w (sp)+,d0-d1/d6
        move.l  a3,-(sp)            | operations
        SCREEN_KEEP
        move.w  S_PLANES(a0),-(sp)
        moveq   #8,d4               | a column of letters is 8 or 16 words
        cmpi.b  #2,sshiftmd.w
        bne     7f
        moveq   #16,d4
7:      move.w  d4,-(sp)
        move.w  S_LINE(a0),-(sp)
        move.w  #2,-(sp)
        move.l  _v_bas_ad.w,-(sp)
        pea     text_columns
        sub.w   d0,d2
        addq.w  #1,d2
        sub.w   d1,d3
        addq.w  #1,d3
        movem.w d2-d3,-(sp)
        movem.w d0-d1,-(sp)
        sub.w   d6,d0
        sub.w   d7,d1
        movem.w d0-d1,-(sp)
        pea     (sp)
        bsr     blit_copy
        lea     36(sp),sp
8:      lea     12(sp),sp
        rts

        .include "build/patterns.inc"
        .even

        .lcomm  stations,STATIONS*128
        .lcomm  mouse_on,2
        .comm   asked,PENS*6        | colors as programs asked for them
