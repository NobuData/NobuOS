/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/* NobuOS - AES: what its files know of each other. */
#ifndef AES_INSIDE_H
#define AES_INSIDE_H

struct object;

/* gem.s */
extern void aes_pointer(const short *form);
extern void aes_hide(void);
extern void aes_show(int count);

/* objects.c */
extern short open_station(void);
extern u16 line_height(void);
extern void set_clip(short x, short y, short w, short h);
extern void objc_offset(const struct object *tree, short number, short *x, short *y);
extern void objc_draw(struct object *tree, short start, short depth);
extern short objc_find(const struct object *tree, short start, short depth, short at_x, short at_y);
extern short objc_add(struct object *tree, short parent, short child);
extern short objc_delete(struct object *tree, short number);
extern short objc_order(struct object *tree, short number, short place);
extern void objc_change(struct object *tree, short number, u16 state, short redraw);
extern short objc_edit(struct object *tree, short number, u16 key, short *at, short kind);

/* resources.c */
extern short rsrc_load(const char *name, short *global);
extern short rsrc_free(short *global);
extern short rsrc_gaddr(const short *global, u16 type, u16 number, void **address);
extern short rsrc_saddr(const short *global, u16 type, u16 number, void *address);
extern void rsrc_obfix(struct object *tree, short number);

#endif
