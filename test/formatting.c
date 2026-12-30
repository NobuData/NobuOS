/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - formatting, from user mode: Flopfmt, Protobt, and programs/format.h, as the
 * desktop does it.  tools/runtests.py puts a disk in that has never had files, and looks for
 * damage afterwards.  Hatari can write whole tracks only with web/hatari.patch.
 */
#include "../src/boot.h"
#include "trap.h"
#include "../programs/format.h"

extern void check(const char *name, int ok);
extern volatile u32 test_disk;              /* see test/files.c */

static u8 *data;                            /* 8 KB for a track, and 512 bytes for a sector */
static short shown, cancel_at, asked;
static long asked_for;

static void change_disk(void)
{
    for (u16 i = 0; i < 75; i++)
        Vsync();
    test_disk++;
    for (u16 i = 0; i < 120; i++)
        Vsync();
}

/* The sum of the words of a sector: $1234 if it is to be started */
static u16 sum(const u8 *p)
{
    u16 n = 0;

    for (u16 i = 0; i < 512; i += 2)
        n += p[i] << 8 | p[i + 1];
    return n;
}

static int same(const u8 *p, const u8 *q, u16 n)
{
    while (n--)
        if (*p++ != *q++)
            return 0;
    return 1;
}

/* Each part of a boot sector is set or left alone, also at an odd address. */
static int boot_sector(void)
{
    static const u8 kinds[4][19] = {
        { 0, 2, 1, 1, 0, 2, 64, 0, 0x68, 1, 0xFC, 2, 0, 9, 0, 1, 0, 0, 0 },
        { 0, 2, 2, 1, 0, 2, 112, 0, 0xD0, 2, 0xFD, 2, 0, 9, 0, 2, 0, 0, 0 },
        { 0, 2, 2, 1, 0, 2, 112, 0, 0xD0, 2, 0xF8, 5, 0, 9, 0, 1, 0, 0, 0 },
        { 0, 2, 2, 1, 0, 2, 112, 0, 0xA0, 5, 0xF9, 5, 0, 9, 0, 2, 0, 0, 0 }
    };
    u8 *b = data, was[4];
    int ok = 1;

    for (u16 i = 0; i < 520; i++)
        data[i] = i * 7;
    for (short odd = 0; odd < 2; odd++, b++)
        for (short k = 0; k < 4; k++) {
            b[600] = 0x99;
            Protobt(b, 0x123456L, k, k & 1);
            ok &= b[8] == 0x56 && b[9] == 0x34 && b[10] == 0x12 && same(b + 11, kinds[k], 19);
            ok &= (sum(b) == 0x1234) == (k & 1);
            was[0] = b[100];
            Protobt(b, -1L, -1, -1);        /* nothing, and it is still started or not */
            ok &= b[8] == 0x56 && b[10] == 0x12 && same(b + 11, kinds[k], 19) && (sum(b) == 0x1234) == (k & 1);
            Protobt(b, 0xABCDEFL, -1, -1);
            ok &= b[8] == 0xEF && b[9] == 0xCD && b[10] == 0xAB && (sum(b) == 0x1234) == (k & 1);
            Protobt(b, -1L, -1, 1);
            ok &= sum(b) == 0x1234;
            Protobt(b, -1L, -1, 0);
            ok &= sum(b) != 0x1234 && b[100] == was[0] && b[600] == 0x99 && b[8] == 0xEF;
        }
    b = data;
    Protobt(b, 0x1000000L, -1, -1);         /* any number, and another one each time */
    for (u16 i = 0; i < 3; i++)
        was[i] = b[8 + i];
    Protobt(b, 0x7FFFFFFFL, -1, -1);
    return ok && !same(was, b + 8, 3);
}

/* The sectors in the order in which the buffer had them, as one number.  The list of bad ones
   has overwritten only the beginning. */
static u32 order_in_buffer(void)
{
    u32 n = 0;

    for (u16 i = 4; i < 7000; i++)
        if (data[i] == 0xFE && data[i - 1] == 0xF5 && data[i - 2] == 0xF5 && data[i - 3] == 0xF5 && data[i + 4] == 2)
            n = n << 4 | data[i + 3];
    return n;
}

static int all(const u8 *p, u16 n, u8 even, u8 odd)
{
    for (u16 i = 0; i < n; i += 2)
        if (p[i] != even || p[i + 1] != odd)
            return 0;
    return 1;
}

/* Single tracks.  The disk has nine sectors in each, so a tenth one turns out to be bad. */
static int tracks(void)
{
    static const short order[9] = { 9, 7, 5, 3, 1, 2, 4, 6, 8 };
    const u16 *bad = (const u16 *)data;
    int ok = Flopfmt(data, 0L, 0, 9, 5, 1, 1, 0x1234) == 0 && bad[0] == 0 && order_in_buffer() == 0x23456789UL;

    ok &= Mediach(0) == 2;                  /* another disk, as far as anybody knows */
    ok &= Floprd(data, 0, 1, 5, 1, 9) == 0 && all(data, 4608, 0x12, 0x34);
    ok &= Floprd(data, 0, 1, 5, 0, 1) == 0 && all(data, 512, 0x11, 0x11);
    ok &= Flopfmt(data, 0L, 0, 9, 6, 0, 3, 0xE5E5) == 0 && order_in_buffer() == 0x47258369UL;
    ok &= Flopfmt(data, order, 0, 9, 6, 0, -1, 0xE5E5) == 0 && order_in_buffer() == 0x75312468UL;
    ok &= Floprd(data, 0, 1, 6, 0, 9) == 0 && all(data, 4608, 0xE5, 0xE5);
    ok &= Flopfmt(data, 0L, 0, 10, 79, 1, 1, 0xE5E5) == -16 && bad[0] == 10 && bad[1] == 0;
    /* what cannot be */
    ok &= Flopfmt(data, 0L, 7, 9, 5, 1, 1, 0xE5E5) == -5 && Flopfmt(data, 0L, 0, 0, 5, 1, 1, 0xE5E5) == -5 &&
          Flopfmt(data, 0L, 0, 11, 5, 1, 1, 0xE5E5) == -5 && Flopfmt(data, 0L, 0, 9, 5, 2, 1, 0xE5E5) == -5 &&
          Flopfmt(data, 0L, 0, 9, 99, 0, 1, 0xE5E5) == -5 && Flopfmt(data + 1, 0L, 0, 9, 5, 0, 1, 0xE5E5) == -5;
    return ok;
}

static short ask(struct formatting *f, long error)
{
    (void)f;
    asked_for = error;
    return ++asked < 3;
}

static short show(struct formatting *f, short track)
{
    (void)f;
    shown++;
    return track == cancel_at;
}

/* Clusters with a bad sector are left out; without its first tracks a disk is useless. */
static int left_out(void)
{
    static struct formatting f;
    int ok;

    for (u16 i = 0; i < 6000; i++)
        data[i] = 0;
    f.bad = 0;
    ok = format_leave_out(&f, data, 17) == FORMAT_USELESS && !f.bad;
    ok &= format_leave_out(&f, data, 18) == 0 && format_leave_out(&f, data, 19) == 0 && f.bad == 1;     /* 2 */
    ok &= format_leave_out(&f, data, 21) == 0 && f.bad == 2;                                          /* 3 */
    ok &= format_leave_out(&f, data, 25) == 0 && f.bad == 3;                                          /* 5 */
    ok &= format_leave_out(&f, data, 1439) == 0 && f.bad == 4;                                        /* 712 */
    for (u16 at = 512; at < 6000 && at <= 512 + 2560; at += 2560) {
        ok &= data[at + 3] == 0xF7 && data[at + 4] == 0x7F && data[at + 5] == 0xFF;
        ok &= data[at + 6] == 0 && data[at + 7] == 0x70 && data[at + 8] == 0xFF && data[at + 9] == 0;
        ok &= data[at + 1067] == 0 && data[at + 1068] == 0xF7 && data[at + 1069] == 0x0F && data[at + 1070] == 0;
    }
    return ok;
}

static int make(const char *path)
{
    long h = Fcreate(path, 0);

    return h >= 6 && Fwrite(h, 9L, "formatted") == 9 && Fclose(h) == 0;
}

/* A disk with one side, then one with two; each works at once. */
static int disks(void)
{
    static struct formatting f;
    long space[4], most = Malloc(-1L);
    int ok;

    f.drive = 0;
    f.sides = 1;
    f.ask = ask;
    f.show = show;
    shown = asked = 0;
    cancel_at = 3;
    ok = format_disk(&f) == FORMAT_CANCELLED && shown == 4 && f.written && !asked && Malloc(-1L) == most;
    cancel_at = -1;
    shown = 0;
    ok &= format_disk(&f) == 0 && shown == 80 && !asked && !f.bad;
    ok &= Dfree(space, 1) == 0 && space[0] == 351 && space[1] == 351 && space[3] == 2;
    ok &= make("A:\\ONE.TXT") && Floprd(data, 0, 1, 40, 1, 9) == 0 && !all(data, 4608, 0xE5, 0xE5);
    f.sides = 2;
    ok &= format_disk(&f) == 0 && shown == 160 && !f.bad;
    ok &= Dfree(space, 1) == 0 && space[0] == 711 && space[1] == 711 && space[3] == 2;
    ok &= Fsfirst("A:\\*.*", 0x16) == -33 && Dcreate("A:\\FOLDER") == 0 && make("A:\\FOLDER\\TWO.TXT");
    ok &= Floprd(data, 0, 1, 79, 1, 9) == 0 && all(data, 4608, 0xE5, 0xE5);
    return ok && Malloc(-1L) == most;
}

/* It is asked again as often as somebody wants, and nothing changes. */
static int protected_disk(void)
{
    static struct formatting f;

    f.drive = 0;
    f.sides = 2;
    f.ask = ask;
    f.show = show;
    shown = asked = 0;
    return Flopfmt(data, 0L, 0, 9, 5, 1, 1, 0xE5E5) == -13 && *(u16 *)data == 0 && format_disk(&f) == -13 && asked == 3 &&
           asked_for == -13 && !shown && !f.written;
}

/* Called in user mode. */
void test_formatting(void)
{
    static u32 dta[11];

    data = (u8 *)Malloc(8800L);
    Fsetdta(dta);
    check("Protobt", boot_sector());
    check("bad sectors are left out", left_out());
    change_disk();
    if (Flopfmt(data, 0L, 0, 9, 70, 0, 1, 0x1111) == -10) {
        check("Flopfmt: not with this Hatari", 1);
        change_disk();
    } else {
        check("Flopfmt", tracks());
        check("formatting disks", disks());
        change_disk();
        check("formatting, protected", protected_disk());
    }
    change_disk();
    Mfree(data);
}
