/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/* The trees of objects that the AES draws, as published: menus, dialogs, the desktop. */
#ifndef OBJECTS_H
#define OBJECTS_H

struct object {
    short next, head, tail;                 /* -1: none */
    unsigned short type, flags, state;
    long spec;                              /* depends on the type */
    short x, y, w, h;                       /* x and y from the corner of the parent */
};

enum {
    G_BOX = 20, G_TEXT, G_BOXTEXT, G_IMAGE, G_USERDEF, G_IBOX, G_BUTTON, G_BOXCHAR,
    G_STRING, G_FTEXT, G_FBOXTEXT, G_ICON, G_TITLE, G_CICON
};
enum {
    SELECTABLE = 1, DEFAULT = 2, EXIT = 4, EDITABLE = 8, RBUTTON = 0x10, LASTOB = 0x20,
    TOUCHEXIT = 0x40, HIDETREE = 0x80, INDIRECT = 0x100
};
enum { SELECTED = 1, CROSSED = 2, CHECKED = 4, DISABLED = 8, OUTLINED = 0x10, SHADOWED = 0x20 };

/*
 * The long that boxes have: a letter, the thickness of the border (positive: inside),
 * and a word of colors, which texts have, too: border, letters, 1 for letters with a
 * background, a pattern from 0 for none to 7 for solid, and the color inside.
 */
#define BOX_SPEC(letter, thick, colors) ((long)(letter) << 24 | (long)((thick) & 255) << 16 | (unsigned short)(colors))
#define COLORS(border, text, opaque, pattern, inside) ((border) << 12 | (text) << 8 | (opaque) << 7 | (pattern) << 4 | (inside))

struct text_info {
    char *text, *template, *valid;
    short font, unused, justify;            /* 3 normal, 5 small; 0 left, 1 right, 2 center */
    unsigned short colors;
    short unused2, thickness, text_length, template_length;
};

struct bit_block {
    unsigned short *data;
    short bytes, h, x, y, color;            /* bytes in a line; x and y inside the data */
};

struct icon_block {
    unsigned short *mask, *data;
    char *text;
    unsigned short letter;                  /* two colors, and a letter in the picture */
    short letter_x, letter_y, x, y, w, h, text_x, text_y, text_w, text_h;
};

struct color_icon {
    short planes;
    unsigned short *data, *mask, *selected_data, *selected_mask;
    struct color_icon *next;
};
struct color_icon_block {
    struct icon_block mono;
    struct color_icon *colors;
};

struct popup {                              /* for menu_popup */
    struct object *tree;
    short menu, item, scroll, keys;         /* the box with the entries, and one of them */
};

struct draw_block {                         /* for objects that the program draws */
    struct object *tree;
    short object, before, now;              /* states */
    short x, y, w, h, clip_x, clip_y, clip_w, clip_h;
    long parameter;
};
struct user_block {
    long (*draw)(struct draw_block *block); /* -> the states that are still to be drawn */
    long parameter;
};

#endif
