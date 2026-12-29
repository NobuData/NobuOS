/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS - AES: resource files.
 *
 * A file holds trees of objects and everything they point to, with offsets in place of
 * addresses.  Loading turns them into addresses once, in place.  Written from the
 * published description of the format, color icons included.
 */
#include "boot.h"
#include "../test/trap.h"
#include "../programs/objects.h"
#include "aes.h"

struct header {
    u16 version;                            /* bit 2: more follows behind the end */
    u16 objects, texts, icons, images, string_table, strings, data, image_table, trees;
    u16 n_objects, n_trees, n_texts, n_icons, n_images, n_strings, n_free_images, size;
};

/* For products of two words, which is all a 68000 can multiply */
#define WIDTH(what) (u16)sizeof(what)

/* Two words of the program's global array hold an address. */
static void keep(short *at, const void *address)
{
    at[0] = (u32)address >> 16;
    at[1] = (u32)address;
}
static void *kept(const short *at)
{
    return (void *)((u32)(u16)at[0] << 16 | (u16)at[1]);
}
enum { TREES = 5, FILE = 7, SIZE = 9 };     /* where in the global array */

/* A coordinate in letters, with single pixels in the high byte */
static short pixels(u16 value, u16 letter)
{
    return (value & 255) * letter + (signed char)(value >> 8);
}

/* void rsrc_obfix(...): turn an object's letters into pixels. */
void rsrc_obfix(struct object *tree, short number)
{
    struct object *o = &tree[number];
    u16 high = line_height();

    o->x = pixels(o->x, 8);
    o->y = pixels(o->y, high);
    o->w = o->w == 80 ? (REG8(0x44C) ? 640 : 320) : pixels(o->w, 8);
    o->h = pixels(o->h, high);
}

/* Planes one after the other become words side by side, as the screen has them. */
static void interleave(u16 *data, u16 *room, u16 planes, u16 words)
{
    const u16 *from = data;

    for (u16 p = 0; p < planes; p++) {
        u16 *to = room + p;

        for (u16 i = words; i--; to += planes)
            *to = *from++;
    }
    while (data != from)
        *data++ = *room++;
}

/* The color icons, behind everything else.  `table` gets their addresses. */
static u32 *color_icons(u8 *file, u32 size, const struct header *h)
{
    u32 *more = (u32 *)(file + h->size), *table;
    u8 *p;
    static const u8 planes_of[] = { 4, 2, 1 };
    u16 *room;

    if (!(h->version & 4) || h->size + 8UL > size || !more[1] || more[1] >= size)
        return 0;
    table = (u32 *)(file + more[1]);
    for (p = (u8 *)table; *(long *)p != -1; p += 4)
        if (p + 8 > file + size)
            return 0;
    p += 4;
    for (u16 i = 0; (long)table[i] != -1; i++) {
        struct color_icon_block *b = (struct color_icon_block *)p;
        struct color_icon **link = &b->colors;
        long n = (long)b->colors;
        u16 bytes = (u16)(b->mono.w >> 3) * (u16)b->mono.h;

        table[i] = (u32)b;
        p += sizeof *b;
        b->mono.data = (u16 *)p;
        p += bytes;
        b->mono.mask = (u16 *)p;
        p += bytes;
        b->mono.text = (char *)p;
        p += 12;
        while (n-- > 0 && p + sizeof(struct color_icon) <= file + size) {
            struct color_icon *c = (struct color_icon *)p;
            u32 all = (u32)bytes * (u16)c->planes;

            *link = c;
            link = &c->next;
            p += sizeof *c;
            c->data = (u16 *)p;
            p += all;
            c->mask = (u16 *)p;
            p += bytes;
            if (c->selected_data) {
                c->selected_data = (u16 *)p;
                p += all;
                c->selected_mask = (u16 *)p;
                p += bytes;
            }
            if (c->planes < 2 || c->planes != planes_of[REG8(0x44C)])
                continue;
            room = (u16 *)Malloc(all);
            if (!room) {
                c->planes = 0;              /* the black and white one will do */
                continue;
            }
            interleave(c->data, room, c->planes, bytes >> 1);
            if (c->selected_data)
                interleave(c->selected_data, room, c->planes, bytes >> 1);
            Mfree(room);
        }
        *link = 0;
    }
    return table;
}

/* Offsets become addresses. */
static void connect(u8 *file, u32 size)
{
    const struct header *h = (const struct header *)file;
    u32 base = (u32)file, *table = color_icons(file, size, h);
    struct object *o = (struct object *)(file + h->objects);
    struct text_info *t = (struct text_info *)(file + h->texts);
    struct icon_block *i = (struct icon_block *)(file + h->icons);
    struct bit_block *b = (struct bit_block *)(file + h->images);
    u32 *list;

    for (u16 n = 0; n < h->n_objects; n++, o++) {
        switch (o->type & 0xFF) {
        case G_TEXT:
        case G_BOXTEXT:
        case G_IMAGE:
        case G_BUTTON:
        case G_STRING:
        case G_FTEXT:
        case G_FBOXTEXT:
        case G_ICON:
        case G_TITLE:
            o->spec += base;
            break;
        case G_CICON:
            if (table) {
                o->spec = table[(u16)o->spec];
            } else {                        /* nothing to show: only its place */
                o->type = G_IBOX;
                o->spec = 0;
            }
            break;
        }
        rsrc_obfix(o, 0);
    }
    for (u16 n = 0; n < h->n_texts; n++, t++) {
        t->text += base;
        t->template += base;
        t->valid += base;
    }
    for (u16 n = 0; n < h->n_icons; n++, i++) {
        i->mask = (u16 *)((u32)i->mask + base);
        i->data = (u16 *)((u32)i->data + base);
        i->text += base;
    }
    for (u16 n = 0; n < h->n_images; n++, b++)
        b->data = (u16 *)((u32)b->data + base);
    list = (u32 *)(file + h->string_table);
    for (u16 n = 0; n < h->n_strings; n++)
        *list++ += base;
    list = (u32 *)(file + h->image_table);
    for (u16 n = 0; n < h->n_free_images; n++)
        *list++ += base;
    list = (u32 *)(file + h->trees);
    for (u16 n = 0; n < h->n_trees; n++)
        *list++ += base;
}

/* Is everything inside the file?  Other files, such as programs, would crash here. */
static int sound(const struct header *h, u32 size)
{
#define INSIDE(at, n, each) (!(h->at & 1) && h->at + (u32)h->n * WIDTH(each) <= h->size)
    return h->size <= size && h->size >= sizeof *h && h->n_trees && INSIDE(objects, n_objects, struct object) &&
           INSIDE(texts, n_texts, struct text_info) && INSIDE(icons, n_icons, struct icon_block) &&
           INSIDE(images, n_images, struct bit_block) && INSIDE(string_table, n_strings, u32) &&
           INSIDE(image_table, n_free_images, u32) && INSIDE(trees, n_trees, u32);
}

/* A file that is ready to be used becomes the program's. */
static void take_over(u8 *p, long size, short *global)
{
    connect(p, size);
    keep(global + FILE, p);
    global[SIZE] = size;
    keep(global + TREES, p + ((struct header *)p)->trees);
}

/* short rsrc_rcfix(...): a resource file that is already in memory, such as one inside a
   program.  It stays where it is.  -> 0 if it is none */
short rsrc_rcfix(void *file, short *global)
{
    const struct header *h = file;
    u32 size = h->size;

    if (h->version & 4)                     /* with color icons the real size stands behind */
        size = *(const u32 *)((const u8 *)file + h->size);
    if (!sound(h, size))
        return 0;
    take_over(file, size, global);
    return 1;
}

/* short rsrc_load(...): the memory belongs to the program.  -> 0 if it cannot be loaded */
short rsrc_load(const char *name, short *global)
{
    short file = Fopen(name, 0);
    long size;
    u8 *p;

    if (file < 0)
        return 0;
    size = Fseek(0L, file, 2);
    Fseek(0L, file, 0);
    p = size >= (long)sizeof(struct header) ? (u8 *)Malloc(size) : 0;
    if (p && (Fread(file, size, p) != size || !sound((struct header *)p, size))) {
        Mfree(p);
        p = 0;
    }
    Fclose(file);
    if (!p)
        return 0;
    take_over(p, size, global);
    return 1;
}

/* short rsrc_free(...) */
short rsrc_free(short *global)
{
    void *p = kept(global + FILE);

    if (!p || Mfree(p) != 0)
        return 0;
    keep(global + FILE, 0);
    keep(global + TREES, 0);
    return 1;
}

/* Where the address of something is, or for whole structures the thing itself */
static int find(const short *global, u16 type, u16 number, u8 **thing)
{
    u8 *file = kept(global + FILE);
    const struct header *h = (const struct header *)file;

    if (!file)
        return 0;
#define TEXT(n) (file + h->texts + (n) * WIDTH(struct text_info))
#define ICON(n) (file + h->icons + (n) * WIDTH(struct icon_block))
    switch (type) {
    case 0:
        *thing = kept(global + TREES);
        *thing += number * 4;
        return 2;
    case 1:
        *thing = file + h->objects + number * WIDTH(struct object);
        return 1;
    case 2:
        *thing = TEXT(number);
        return 1;
    case 3:
        *thing = ICON(number);
        return 1;
    case 4:
        *thing = file + h->images + number * WIDTH(struct bit_block);
        return 1;
    case 5:
    case 15:
        *thing = file + h->string_table + number * 4;
        return type == 5 ? 2 : 1;
    case 6:
    case 16:
        *thing = file + h->image_table + number * 4;
        return type == 6 ? 2 : 1;
    case 7:
        *thing = file + h->objects + number * WIDTH(struct object) + 12;
        return 1;
    case 8:
    case 9:
    case 10:
        *thing = TEXT(number) + (type - 8) * 4;
        return 1;
    case 11:
    case 12:
    case 13:
        *thing = ICON(number) + (type - 11) * 4;
        return 1;
    case 14:
        *thing = file + h->images + number * WIDTH(struct bit_block);
        return 1;
    }
    return 0;
}

/* short rsrc_gaddr(...): 0 a tree, 1 to 4 an object, text, icon or image, 5 a string, ... */
short rsrc_gaddr(const short *global, u16 type, u16 number, void **address)
{
    u8 *thing;
    int found = find(global, type, number, &thing);

    if (!found)
        return 0;
    *address = found == 2 ? *(void **)thing : thing;
    return 1;
}

/* short rsrc_saddr(...): put another address there. */
short rsrc_saddr(const short *global, u16 type, u16 number, void *address)
{
    u8 *thing;

    if (!find(global, type, number, &thing))
        return 0;
    *(void **)thing = address;
    return 1;
}
