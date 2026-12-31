/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - copying and moving, as the desktop does it, from user mode: between two
 * partitions of a hard disk, on one of them, and with a floppy.  Nothing is left behind;
 * tools/runtests.py looks for damage afterwards.
 */
#include "../src/boot.h"
#include "trap.h"
#include "../programs/copy.h"

/* What is in C:\SRC before everything */
static const struct { const char *path; u32 size; u8 seed, attribute; } files[] = {
    { "EMPTY.X", 0, 0, 0 }, { "ONE.X", 1, 1, 0 }, { "SECTOR.X", 512, 2, 1 }, { "SUB\\HIDDEN.X", 3000, 3, 2 },
    { "SUB\\LARGE.X", 70001, 4, 0 }, { "SUB\\DEEP\\LAST.X", 9000, 5, 0 }, { "ZEBRA.X", 20000, 6, 0 },
};
static const char *const inside[] = { "", "\\SUB", "\\SUB\\DEEP", "\\SUB\\NONE" };
enum { FILES = 7, FOLDERS = 4, STAMP_TIME = 13 << 11 | 14 << 5 | 15, STAMP_DATE = 41 << 9 | 5 << 5 | 17 };

static struct copying *c;
static char path[60];
static u8 *data;                            /* 4 KB */
static short asked, answer, shown, cancel_at, unlock;
static long asked_for;
static const char *asked_name;

static u8 content(u32 i, u8 seed) { return (u16)i * 7 + ((u16)i >> 8) * 13 + seed; }

static short ask(struct copying *it, const char *name, long error, char drive)
{
    (void)it;
    (void)drive;
    asked++;
    asked_for = error;
    asked_name = name;
    if (unlock) {                           /* what was wrong is not any more */
        unlock = 0;
        Fattrib("D:\\DST\\SRC\\ONE.X", 1, 0);
        return COPY_RETRY;
    }
    return answer;
}

static short show(struct copying *it, const char *name)
{
    (void)name;
    shown++;
    return it->done > it->bytes << 1 || shown == cancel_at;
}

static char *join(char *to, const char *a, const char *b, const char *d)
{
    return copy_text(copy_text(copy_text(to, a), b), d);
}

static int make(const char *root, u8 more)
{
    int ok = 1;

    for (u16 i = 0; i < FOLDERS; i++) {
        join(path, root, inside[i], "");
        ok &= Dcreate(path) == 0;
    }
    for (u16 i = 0; i < FILES; i++) {
        u16 when[2] = { STAMP_TIME, STAMP_DATE };
        long h;

        join(path, root, "\\", files[i].path);
        h = Fcreate(path, 0);
        for (u32 at = 0; at < files[i].size;) {
            u32 n = files[i].size - at < 4096 ? files[i].size - at : 4096;

            for (u16 k = 0; k < n; k++)
                data[k] = content(at + k, files[i].seed + more);
            ok &= Fwrite(h, n, data) == (long)n;
            at += n;
        }
        Fdatime(when, h, 1);
        ok &= h > 0 && Fclose(h) == 0;
        if (files[i].attribute)
            Fattrib(path, 1, files[i].attribute);
    }
    return ok;
}

/* Is file i there, and as it should be? */
static int file_right(const char *root, u16 i, u8 more)
{
    long h, got;
    u32 at = 0;
    int ok;

    join(path, root, "\\", files[i].path);
    Fsetdta(&c->dta);
    if (Fsfirst(path, 0x16))
        return 0;
    ok = c->dta.size == files[i].size && c->dta.time == STAMP_TIME && c->dta.date == STAMP_DATE &&
         (c->dta.attribute & 7) == files[i].attribute;
    h = Fopen(path, 0);
    while ((got = Fread(h, 4096L, data)) > 0) {
        for (u16 k = 0; k < got; k++)
            ok &= data[k] == content(at + k, files[i].seed + more);
        at += got;
    }
    Fclose(h);
    return ok && at == files[i].size;
}

static int right(const char *root, u8 more)
{
    int ok = 1;

    for (u16 i = 0; i < FILES; i++)
        ok &= file_right(root, i, more);
    for (u16 i = 1; i < FOLDERS; i++) {
        join(path, root, inside[i], "");
        ok &= Dsetpath(path) == 0;
    }
    path[0] = root[0];
    path[1] = ':';
    path[2] = '\\';
    path[3] = 0;
    Dsetpath(path);
    return ok;
}

/* All of that away, as far as it is there.  -> was it all there? */
static int unmake(const char *root)
{
    int ok = 1;

    for (u16 i = 0; i < FILES; i++) {
        join(path, root, "\\", files[i].path);
        Fattrib(path, 1, 0);
        ok &= Fdelete(path) == 0;
    }
    for (u16 i = FOLDERS; i-- > 0;) {
        join(path, root, inside[i], "");
        ok &= Ddelete(path) == 0;
    }
    return ok;
}

static long free_on(short drive)
{
    long space[4];

    return Dfree(space, drive) ? -1 : space[0];
}

/* Begin, list one name and check.  0 or an error */
static long prepare(const char *from, const char *name, const char *to, short move, u32 memory)
{
    long r;

    copy_text(c->from, from);
    copy_text(c->to, to);
    c->move = move;
    c->apart = 0;
    c->ask = ask;
    c->show = show;
    asked = shown = cancel_at = unlock = 0;
    answer = COPY_SKIP;
    r = copy_begin(c);
    if (memory && !r)
        c->size = memory;
    if (!r)
        r = copy_list(c, name);
    return r ? r : copy_check(c);
}

static long go(void)
{
    long r = copy_go(c);

    copy_end(c);
    return r;
}

/* A tree with all kinds of files: what was predicted is what it takes, and all is the same. */
static int whole_tree(u32 memory)
{
    long before = free_on(4);
    int ok = prepare("C:\\", "SRC", "D:\\DST\\", 0, memory) == 0 && c->files == FILES && c->there == 0 && copy_fits(c) &&
             c->bytes == 102514 && c->names_room < 0;

    ok &= go() == 0 && !asked && c->done == c->bytes << 1 && c->file == FILES && c->left == 0 && shown > 10;
    ok &= before - free_on(4) == (long)c->need && right("D:\\DST\\SRC", 0) && right("C:\\SRC", 0);
    return ok;
}

/* The files are there already: skipped, then replaced */
static int once_more(void)
{
    int ok = unmake("C:\\SRC") && make("C:\\SRC", 50);
    long before = free_on(4);

    ok &= prepare("C:\\", "SRC", "D:\\DST\\", 0, 0) == 0 && c->there == FILES && c->need == 0;
    ok &= go() == 0 && right("D:\\DST\\SRC", 0) && c->done == c->bytes << 1;
    Fattrib("D:\\DST\\SRC\\SECTOR.X", 1, 0);
    /* one is protected: asked, and skipped; asked, and tried again */
    Fattrib("D:\\DST\\SRC\\ONE.X", 1, 1);
    ok &= prepare("C:\\", "SRC", "D:\\DST\\", 0, 0) == 0;
    copy_replace(c, copy_next(c, 0), 1);
    ok &= copy_fits(c) && c->need == 0 && go() == 0 && asked == 1 && asked_for == -36 && copy_equal(asked_name, "ONE.X");
    ok &= !file_right("D:\\DST\\SRC", 1, 50) && file_right("D:\\DST\\SRC", 4, 50) && file_right("D:\\DST\\SRC", 6, 50);
    Fattrib("D:\\DST\\SRC\\SECTOR.X", 1, 0);
    ok &= prepare("C:\\", "SRC", "D:\\DST\\", 0, 30000) == 0;
    copy_replace(c, copy_next(c, 0), 1);
    unlock = 1;
    ok &= go() == 0 && asked == 1 && right("D:\\DST\\SRC", 50) && free_on(4) == before;
    return ok;
}

/* What was not copied is not deleted: neither what was skipped, nor what had an error. */
static int not_moved(void)
{
    int ok = prepare("C:\\", "SRC", "D:\\DST\\", 1, 0) == 0 && c->there == FILES && go() == 0;

    ok &= Dcreate("C:\\SRC\\SUB\\NONE") == 0 && right("C:\\SRC", 50);     /* it was empty, and both had it */
    Fattrib("D:\\DST\\SRC\\ONE.X", 1, 1);
    ok &= prepare("C:\\SRC\\", "ONE.X", "D:\\DST\\SRC\\", 1, 0) == 0;
    copy_replace(c, copy_next(c, 0), 1);
    ok &= go() == 0 && asked == 1 && right("C:\\SRC", 50);
    Fattrib("D:\\DST\\SRC\\ONE.X", 1, 0);
    return ok;
}

/* Cancelled in the middle of the large file: what was finished stays, nothing is half. */
static int cancelled(void)
{
    int ok = unmake("D:\\DST\\SRC") && prepare("C:\\", "SRC", "D:\\DST\\", 1, 30000) == 0;
    long before = free_on(4);
    short half = 0;

    cancel_at = 9;
    ok &= go() == COPY_CANCELLED && !asked;
    for (u16 i = 0; i < FILES; i++) {       /* each is in exactly one place, and complete */
        int there = file_right("D:\\DST\\SRC", i, 50), here = file_right("C:\\SRC", i, 50);

        ok &= there != here;
        half += there;
    }
    ok &= half > 0 && half < FILES && free_on(4) < before;
    /* and the rest of the move */
    ok &= prepare("C:\\", "SRC", "D:\\DST\\", 1, 0) == 0 && c->there == 0 && go() == 0 && right("D:\\DST\\SRC", 50);
    copy_text(c->path, "C:\\SRC");
    return ok && copy_look(c, c->path) == -33;
}

/* On one drive nothing is copied; a folder that is there takes in what is in the other. */
static int same_drive(void)
{
    long before = free_on(4);
    int ok = prepare("D:\\DST\\", "SRC", "D:\\DST\\SRC\\SUB\\", 1, 0) == COPY_INSIDE;

    copy_end(c);
    ok &= prepare("D:\\DST\\", "SRC", "D:\\", 1, 0) == 0 && c->names == 1 && c->names_room > 100 && go() == 0 && shown == 0 &&
          right("D:\\SRC", 50) && free_on(4) == before;
    ok &= Dcreate("D:\\DST\\SRC") == 0 && Dcreate("D:\\DST\\SRC\\SUB") == 0 && Dcreate("D:\\DST\\SRC\\SUB\\DEEP") == 0;
    copy_text(c->path, "D:\\DST\\SRC\\ONE.X");
    ok &= Fclose(Fcreate(c->path, 0)) == 0;
    ok &= prepare("D:\\", "SRC", "D:\\DST\\", 1, 0) == 0 && c->there == 1 && copy_equal(c->list[copy_next(c, 0)].name, "ONE.X");
    ok &= go() == 0 && file_right("D:\\SRC", 1, 50) && !file_right("D:\\SRC", 0, 50) && file_right("D:\\DST\\SRC", 5, 50);
    ok &= prepare("D:\\", "SRC", "D:\\DST\\", 1, 0) == 0;
    copy_replace(c, copy_next(c, 0), 1);
    ok &= go() == 0 && right("D:\\DST\\SRC", 50) && free_on(4) == before && Dsetpath("D:\\SRC") != 0;
    return ok;
}

/* A copy in the same folder has another name. */
static int beside(void)
{
    int ok = prepare("D:\\DST\\SRC\\", "SECTOR.X", "D:\\DST\\SRC\\", 0, 0) == 0 && c->there == 0 && go() == 0;

    copy_text(c->path, "D:\\DST\\SRC\\SECTOR_2.X");
    ok &= copy_look(c, c->path) == 0 && c->dta.size == 512;
    ok &= prepare("D:\\DST\\SRC\\", "SECTOR.X", "D:\\DST\\SRC\\", 0, 0) == 0 && go() == 0;
    copy_text(c->path, "D:\\DST\\SRC\\SECTOR_3.X");
    ok &= copy_look(c, c->path) == 0 && c->dta.size == 512;
    Fattrib("D:\\DST\\SRC\\SECTOR_2.X", 1, 0);
    Fattrib("D:\\DST\\SRC\\SECTOR_3.X", 1, 0);
    return ok & (Fdelete("D:\\DST\\SRC\\SECTOR_2.X") == 0 && Fdelete("D:\\DST\\SRC\\SECTOR_3.X") == 0);
}

/* Too much: what fits is copied, the rest is counted.  Then there really is no room, and a
   floppy says so. */
static int no_room(void)
{
    long before = free_on(3);
    int ok = prepare("D:\\DST\\", "SRC", "C:\\", 0, 0) == 0;

    c->room = c->need - 4;                  /* the last large ones do not fit */
    ok &= !copy_fits(c);
    c->fits = 1;
    ok &= go() == 0 && c->left > 0 && c->left < FILES && !asked && before - free_on(3) <= (long)c->room &&
          c->done == c->bytes << 1 && !file_right("C:\\SRC", 6, 50) + !file_right("C:\\SRC", 5, 50) + !file_right("C:\\SRC", 4, 50) == c->left;
    unmake("C:\\SRC");
    ok &= free_on(3) == before;
    /* no names left in a root folder */
    ok &= prepare("D:\\DST\\", "SRC", "C:\\", 0, 0) == 0;
    c->names_room = 0;
    ok &= !copy_fits(c);
    c->fits = 1;
    ok &= go() == 0 && c->left == FILES && free_on(3) == before;
    return ok;
}

/* A disk that is full although it was not expected: the question, and nothing half */
static int full(void)
{
    long before = free_on(1), h;
    u32 fill = (u32)(before - 30) << 10;
    int ok = (h = Fcreate("A:\\FILL.X", 0)) > 0;

    for (u32 n; fill; fill -= n) {          /* with whatever is in memory */
        n = fill < 200000 ? fill : 200000;
        ok &= Fwrite(h, n, 0x12000L) == (long)n;
    }
    ok &= Fclose(h) == 0;
    before = free_on(1);
    ok &= before > 0 && before <= 30 && prepare("D:\\DST\\SRC\\", "SUB", "A:\\", 0, 20000) == 0 && !copy_fits(c);
    ok &= go() == 0 && asked == 1 && asked_for == COPY_FULL && copy_equal(asked_name, "LARGE.X");
    copy_text(c->path, "A:\\SUB\\LARGE.X");
    ok &= copy_look(c, c->path) == -33 && file_right("A:", 3, 50) && file_right("A:", 5, 50);
    Fattrib("A:\\SUB\\HIDDEN.X", 1, 0);
    ok &= Fdelete("A:\\SUB\\HIDDEN.X") == 0 && Fdelete("A:\\SUB\\DEEP\\LAST.X") == 0 && Ddelete("A:\\SUB\\DEEP") == 0 &&
          Ddelete("A:\\SUB\\NONE") == 0 && Ddelete("A:\\SUB") == 0 && free_on(1) == before;
    return ok & (Fdelete("A:\\FILL.X") == 0);
}

/* With a single drive, A and B are two disks for it.  Here somebody always says that they
   have been changed, and leaves the same one in. */
static volatile short changes, refuse;
static long change(u32 error_and_drive)
{
    changes++;
    return refuse ? -17 : error_and_drive >> 16 == 0xFFEF ? 0x10000 : -1;
}

static int one_drive(void)
{
    long old = Setexc(0x101, change), h;
    int ok;

    changes = refuse = 0;
    copy_text(c->path, "B:\\SMALL.TXT");
    ok = copy_look(c, "A:\\SMALL.TXT") == 0 && !changes && copy_look(c, c->path) == 0 && changes == 1;
    ok &= free_on(2) == free_on(1) && changes == 2 && Mediach(0) >= 0 && changes == 2;      /* B, then A */
    h = Fopen(c->path, 0);
    ok &= h > 0 && changes == 3 && Fread(h, 100L, data) == 14 && Fclose(h) == 0 && changes == 3;
    refuse = 1;
    ok &= copy_look(c, "A:\\SMALL.TXT") == -17 && copy_look(c, c->path) == 0 && changes == 4;
    refuse = 0;
    ok &= copy_look(c, "A:\\SMALL.TXT") == 0 && changes == 5;
    Setexc(0x101, old);
    return ok;
}
static long floppies(void) { return *(volatile u16 *)0x4A6; }

static int make_one(const char *path)
{
    long h = Fcreate(path, 0);

    return h > 0 && Fwrite(h, 3L, path) == 3 && Fclose(h) == 0;
}

static int is_there(const char *path) { return copy_look(c, path) == 0; }

/* Move one or two names from D:\DST to its folder BIN, where nothing is ever replaced. */
static int throw(const char *name, const char *other)
{
    long r;

    copy_text(c->from, "D:\\DST\\");
    copy_text(c->to, "D:\\DST\\BIN\\");
    c->move = c->apart = 1;
    asked = 0;
    r = copy_begin(c);
    if (!r)
        r = copy_list(c, name);
    if (!r && other)
        r = copy_list(c, other);
    if (!r)
        r = copy_check(c);
    r |= !copy_fits(c) || c->there;
    return go() == 0 && !r && !asked;
}

/* Names that are taken get a number, and none is given twice.  Then everything is deleted,
   what is read only, too. */
static int thrown(void)
{
    long before = free_on(4);
    int ok = Dcreate("D:\\DST\\BIN") == 0 && Fattrib("D:\\DST\\BIN", 1, 0x12) == 0x12;

    ok &= make_one("D:\\DST\\A.X") && throw("A.X", 0) && is_there("D:\\DST\\BIN\\A.X");
    ok &= make_one("D:\\DST\\A.X") && make_one("D:\\DST\\A_2.X") && throw("A.X", "A_2.X");
    ok &= is_there("D:\\DST\\BIN\\A_2.X") && is_there("D:\\DST\\BIN\\A_3.X") && !is_there("D:\\DST\\A.X") && !is_there("D:\\DST\\A_2.X");
    for (u16 i = 0; i < 12; i++)
        ok &= make_one("D:\\DST\\LONGNAME.TXT") && throw("LONGNAME.TXT", 0);
    ok &= is_there("D:\\DST\\BIN\\LONGNAME.TXT") && is_there("D:\\DST\\BIN\\LONGNA_9.TXT") &&
          is_there("D:\\DST\\BIN\\LONGN_12.TXT") && !is_there("D:\\DST\\BIN\\LONGN_13.TXT");
    ok &= Dcreate("D:\\DST\\BIN\\SUB") == 0 && make_one("D:\\DST\\BIN\\SUB\\B.X") && Fattrib("D:\\DST\\BIN\\SUB\\B.X", 1, 1) == 1;

    copy_text(c->from, "D:\\DST\\BIN\\");
    c->to[0] = 0;
    c->move = 1;
    ok &= copy_begin(c) == 0 && copy_list_all(c) == 0 && copy_measure(c) == 0 && c->files == 16 && c->n == 17 && c->bytes == 48;
    ok &= copy_erase(c) == 0 && !asked;
    copy_end(c);
    return ok && Ddelete("D:\\DST\\BIN") == 0 && free_on(4) == before;
}

/* void test_copying(void): called in user mode. */
void test_copying(void)
{
    long most = Malloc(-1L);
    int tree, small, more, stay, stop, same, two, room, bin;
    long c_was = free_on(3), d_was = free_on(4);

    c = (struct copying *)Malloc((long)sizeof *c);
    data = (u8 *)Malloc(4096L);
    tree = make("C:\\SRC", 0) && Dcreate("D:\\DST") == 0;
    tree &= whole_tree(0);
    small = unmake("D:\\DST\\SRC") && whole_tree(30000);
    more = once_more();
    stay = not_moved();
    stop = cancelled();
    same = same_drive();
    two = beside();
    room = no_room();
    bin = thrown();
    check("copy a tree", tree);
    check("copy with little memory", small);
    check("copy: skip, replace, retry", more);
    check("move: what is skipped stays", stay);
    check("move: cancel, go on", stop);
    check("move on one drive", same);
    check("copy beside itself", two);
    check("copy what fits", room);
    check("move apart, delete", bin);
    check("copy to a full disk", full());
    if (Supexec(floppies) == 1)
        check("two disks, one drive", one_drive());
    check("copy: nothing is left", unmake("D:\\DST\\SRC") && Ddelete("D:\\DST") == 0 && free_on(3) == c_was &&
                                   free_on(4) == d_was);
    Mfree(data);
    Mfree(c);
    check("copy: memory", Malloc(-1L) == most);
}
