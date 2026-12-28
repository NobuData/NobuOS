/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - reading floppy disks, from user mode.  The disk in drive A is made
 * by tools/testdisk.py.
 */
#include "../src/boot.h"
#include "trap.h"
#include "child.h"

struct dta {
    char system[21];
    u8 attributes;
    u16 time, date, length[2];
    char name[14];
};

static u8 buffer[2048];
static struct dta dta;

/* Byte i of a test file */
static u8 pattern(u32 i, u8 seed)
{
    u16 low = i;                            /* see ODD in the Makefile */

    return low * 7 + (low >> 8) * 13 + seed;
}

static int equal(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

static int holds(const u8 *b, u32 from, u32 n, u8 seed)
{
    for (u32 i = 0; i < n; i++)
        if (b[i] != pattern(from + i, seed))
            return 0;
    return 1;
}

/* Read a file in pieces of changing size, to even and odd addresses. */
static int read_all(const char *path, u32 length, u8 seed)
{
    static const u16 sizes[] = { 1, 512, 77, 1024, 513, 2000, 3, 1500 };
    long h = Fopen(path, 0);
    u32 at = 0;
    u16 k = 0;

    if (h < 6)
        return 0;
    for (;;) {
        u16 n = sizes[k & 7], odd = k >> 3 & 1;
        long got = Fread(h, (long)n, buffer + odd);

        k++;
        if (got < 0 || !holds(buffer + odd, at, got, seed))
            return 0;
        at += got;
        if (got < (long)n)
            break;
    }
    return at == length && Fread(h, 10L, buffer) == 0 && Fclose(h) == 0;
}

/* All of it at once, into memory of its own */
static int read_at_once(const char *path, u32 length, u8 seed, u16 odd)
{
    long h = Fopen(path, 0);
    u8 *p = (u8 *)Malloc(length + 1000);
    int ok;

    p[length + odd] = 0x5A;
    ok = Fread(h, 0x7FFFFFFFL, p + odd) == (long)length && holds(p + odd, 0, length, seed) && p[length + odd] == 0x5A;
    Mfree(p);
    return Fclose(h) == 0 && ok;
}

static u16 count(const char *path, u16 attributes)
{
    u16 n = 0;

    for (long r = Fsfirst(path, attributes); r == 0; r = Fsnext())
        n++;
    return n;
}

static u32 length(void) { return (u32)dta.length[0] << 16 | dta.length[1]; }

static int seeking(void)
{
    long h = Fopen("A:\\BIG.BIN", 0);
    static const u32 places[] = { 99999, 0, 50000, 49999, 1024, 1023, 70000, 512 };
    int ok = h >= 6;

    for (u16 i = 0; i < 8; i++)
        ok &= Fseek(places[i], h, 0) == (long)places[i] && Fread(h, 1L, buffer) == 1 &&
              buffer[0] == pattern(places[i], 1);
    ok &= Fseek(-10L, h, 2) == 99990 && Fread(h, 100L, buffer) == 10 && holds(buffer, 99990, 10, 1);
    ok &= Fseek(-20L, h, 1) == 99980 && Fseek(0L, h, 1) == 99980;
    ok &= Fseek(1L, h, 2) == -64 && Fseek(-1L, h, 0) == -64 && Fseek(0L, h, 1) == 99980;
    return Fclose(h) == 0 && ok;
}

static int folders(void)
{
    char path[80];
    int ok = Dgetpath(path, 1) == 0 && equal(path, "");
    long h;

    ok &= Dsetpath("\\FOLDER\\DEEP") == 0 && Dgetpath(path, 0) == 0 && equal(path, "\\FOLDER\\DEEP");
    ok &= Dsetpath("deeper") == 0 && Dgetpath(path, 1) == 0 && equal(path, "\\FOLDER\\DEEP\\DEEPER");
    h = Fopen("LAST.TXT", 0);
    ok &= h >= 6 && Fread(h, 100L, buffer) == 8 && buffer[7] == 'e' && Fclose(h) == 0;
    ok &= Dsetpath("..") == 0 && Dgetpath(path, 0) == 0 && equal(path, "\\FOLDER\\DEEP");
    ok &= Dsetpath("NOTHERE") == -34 && Dsetpath("..\\NAME01.DAT") == -34;
    ok &= Fopen("LAST.TXT", 0) == -33;
    h = Fopen("..\\.\\deep\\DEEPER\\last.txt", 0);
    ok &= h >= 6 && Fclose(h) == 0;
    ok &= Fopen("A:\\FOLDER\\NOWHERE\\LAST.TXT", 0) == -34 && Fopen("\\..\\SMALL.TXT", 0) == -34;
    ok &= Dsetpath("\\") == 0 && Dgetpath(path, 0) == 0 && equal(path, "");
    return ok;
}

static int finding(void)
{
    int ok = Fgetdta() == (long)&dta;

    ok &= Fsfirst("A:\\BIG.BIN", 0) == 0 && equal(dta.name, "BIG.BIN") && length() == 100000 &&
          dta.attributes == 0x20 && dta.time == (12 << 11 | 34 << 5 | 28) && dta.date == (46 << 9 | 12 << 5 | 27);
    ok &= Fsnext() == -49;
    ok &= count("\\*.*", 0) == 10 && count("*.TXT", 0) == 2 && count("*.TXT", 2) == 3;
    ok &= count("\\*.*", 0x16) == 12 && count("\\FOLDER\\NAME?5.DAT", 0) == 4;
    ok &= count("\\FOLDER\\*.*", 0) == 40 && count("\\FOLDER\\*.*", 0x10) == 43;
    ok &= Fsfirst("\\*.*", 8) == 0 && equal(dta.name, "NOBUOS T.EST") && Fsnext() == -49;
    ok &= Fsfirst("\\GONE.TXT", 0x17) == -33 && Fsfirst("\\FOLDER\\X\\*.*", 0) == -34 && Fsfirst("Q:\\*.*", 0) == -46;
    return ok;
}

static int handles(void)
{
    long h = Fopen("SMALL.TXT", 2), h2, saved;
    u16 when[2], n = 0;
    long many[45];
    int ok = h >= 6;

    ok &= Fdatime(when, h, 0) == 0 && when[0] == (12 << 11 | 34 << 5 | 28) && when[1] == (46 << 9 | 12 << 5 | 27);
    /* standard input from a file, and back */
    saved = Fdup(0);
    ok &= saved >= 6 && Fforce(0, h) == 0 && Fread(0, 5L, buffer) == 5 && buffer[0] == 'H' && Fread(h, 1L, buffer) == 1 &&
          buffer[0] == ',';
    h2 = Fdup(0);
    ok &= h2 >= 6 && Fforce(0, saved) == 0 && Fclose(saved) == 0;
    ok &= Fclose(h) == 0 && Fread(h2, 1L, buffer) == 1 && buffer[0] == ' ' && Fclose(h2) == 0 && Fclose(h2) == -37;
    ok &= Fread(h2, 1L, buffer) == -37 && Fread(99, 1L, buffer) == -37;
    h = Fopen("con:", 1);
    ok &= h >= 6 && Fwrite(h, 5L, "\033j\033k\r") == 5 && Fwrite(1, 2L, "\r\r") == 2 && Fclose(h) == 0;
    ok &= Fopen("READONLY.TXT", 1) == -36 && Fattrib("READONLY.TXT", 0, 0) == 1 && Fattrib("FOLDER", 0, 0) == 0x10;
    while (n < 45 && (many[n] = Fopen("EMPTY.DAT", 0)) >= 0)
        n++;
    ok &= n == 40 && many[n] == -35;
    while (n)
        ok &= Fclose(many[--n]) == 0;
    return ok;
}

static int bios(void)
{
    const u16 *b = (const u16 *)Getbpb(0);
    int ok = b && b[0] == 512 && b[1] == 2 && b[2] == 1024 && b[3] == 7 && b[4] == 5 && b[5] == 6 && b[6] == 18 &&
             b[7] == 711 && b[8] == 0;
    u32 a, c;

    ok &= Mediach(0) == 0 && Mediach(5) == -15 && Getbpb(5) == 0;
    /* the same sectors, the BIOS way and the XBIOS way: 16 to 18 are track 0, side 1 */
    ok &= Rwabs(0, buffer, 3, 15, 0) == 0;
    a = *(u32 *)buffer;
    c = *(u32 *)(buffer + 1024);
    *(u32 *)buffer = ~a;
    ok &= Floprd(buffer, 0, 7, 0, 1, 1) == 0 && *(u32 *)buffer == a;
    ok &= Floprd(buffer, 0, 9, 0, 1, 1) == 0 && *(u32 *)buffer == c;
    ok &= Rwabs(0, buffer + 1, 1, 15, 0) == 0 && buffer[1] == a >> 24;
    ok &= Floprd(buffer, 0, 12, 0, 0, 1) == -8 && Rwabs(0, buffer, 1, 0, 9) == -15;
    ok &= Floprate(0, -1) == 3;
    return ok;
}

/* Programs from the disk, told what to do like those in programs.c */
static volatile struct answer answer;
static long run_child(char what, u16 mode, const char *path)
{
    static char command[16];
    u32 at = (u32)&answer;

    command[0] = 9;
    command[1] = what;
    for (u16 i = 9; i >= 2; i--, at >>= 4)
        command[i] = "0123456789ABCDEF"[at & 15];
    return Pexec(mode, path, command, 0L);
}

static int programs(void)
{
    long most = Malloc(-1L), page;
    int ok;

    answer.runs = 0;
    ok = run_child('i', 0, "A:\\CHILD.PRG") == 7 && answer.runs == 1 && answer.layout && answer.fixed_up &&
         answer.clear && answer.user_mode && Malloc(-1L) == most;
    page = run_child('i', 3, "CHILD.PRG");
    ok &= page > 0 && answer.runs == 1 && Pexec(6, 0L, page, 0L) == 7 && answer.runs == 2 && Malloc(-1L) == most;
    ok &= run_child('i', 0, "BAD.PRG") == -66 && run_child('i', 0, "NOPRG.PRG") == -66 &&
          run_child('i', 0, "SMALL.TXT") == -66 && run_child('i', 0, "NONE.PRG") == -33 && Malloc(-1L) == most;
    page = Pexec(3, "LARGE.PRG", "", 0L);
    ok &= page > 0;
    if (page > 0) {
        const struct page *p = (const struct page *)page;
        const u32 *text = (const u32 *)p->text;

        for (u16 i = 0; i < 5000; i++)
            ok &= text[i] == (((i & 3) == 1 && i < 4000) || i == 4900 ? i + (u32)text : i);
        ok &= Mfree(p->environment) == 0 && Mfree(page) == 0;
    }
    /* files a program forgets are closed: 25 times two would be too many */
    for (u16 i = 0; i < 25; i++)
        ok &= run_child('f', 0, "\\CHILD.PRG") == 10 && answer.block >= 6;
    /* it begins in our folder, but then its folder is its own */
    ok &= Dsetpath("\\FOLDER") == 0 && run_child('j', 0, "\\CHILD.PRG") == 0 && Dsetpath("\\") == 0;
    ok &= run_child('g', 0, "\\CHILD.PRG") == 0 && (page = Fopen("SMALL.TXT", 0)) >= 6 && Fclose(page) == 0;
    return ok;
}

/* tools/runtests.py watches this count and changes the disk: odd = the other one */
volatile u32 test_disk;

static void change_disk(void)
{
    for (u16 i = 0; i < 75; i++)            /* it is only looked at after a while */
        Vsync();
    test_disk++;
    for (u16 i = 0; i < 120; i++)
        Vsync();
}

/* Nothing of the old disk may be seen again: not from the cache, not through an open
   file, not as current folder. */
static int another_disk(void)
{
    long h = Fopen("A:\\SMALL.TXT", 0), other;
    char path[80];
    int ok = h >= 6 && Fread(h, 5L, buffer) == 5 && buffer[0] == 'H' && Dsetpath("A:\\FOLDER") == 0;

    change_disk();
    ok &= Fopen("A:\\BIG.BIN", 0) == -33 && Fread(h, 5L, buffer) == -14;
    ok &= Dgetpath(path, 1) == 0 && equal(path, "");
    other = Fopen("SMALL.TXT", 0);
    ok &= other >= 6 && Fread(other, 100L, buffer) == 9 && buffer[0] == 'O' && Fclose(other) == 0;
    ok &= Fsfirst("A:\\*.*", 0) == 0 && equal(dta.name, "SMALL.TXT") && Fsnext() == 0 &&
          equal(dta.name, "NEW.TXT") && Fsnext() == -49;
    change_disk();
    ok &= Fread(h, 5L, buffer) == -14 && Fclose(h) == 0;
    h = Fopen("A:\\SMALL.TXT", 0);
    return h >= 6 && Fread(h, 5L, buffer) == 5 && buffer[0] == 'H' && Fclose(h) == 0 && ok;
}

/* Called in user mode. */
void test_files(void)
{
    long space[4], h;

    Fsetdta(&dta);
    if (Fsfirst("A:\\SMALL.TXT", 0) != 0) {
        check("test disk in drive A", 0);
        return;
    }
    check("Dsetdrv Dgetdrv", Dsetdrv(0) == Drvmap() && Dgetdrv() == 0);
    h = Fopen("A:\\SMALL.TXT", 0);
    check("Fopen Fread", h >= 6 && Fread(h, 1000L, buffer) == 14 && buffer[0] == 'H' && buffer[13] == '\n' &&
                         Fclose(h) == 0);
    check("read scattered file", read_all("\\BIG.BIN", 100000, 1) && read_at_once("BIG.BIN", 100000, 1, 0));
    check("read whole file", read_all("\\WHOLE.BIN", 60000, 2) && read_at_once("whole.bin", 60000, 2, 0) &&
                             read_at_once("WHOLE.BIN", 60000, 2, 1));
    check("read exact, empty", read_all("EXACT.BIN", 2048, 3) && read_all("EMPTY.DAT", 0, 0) &&
                               read_all("\\FOLDER\\NAME39.DAT", 390, 39));
    check("Fseek", seeking());
    check("Dsetpath Dgetpath", folders());
    check("Fsfirst Fsnext", finding());
    check("Dfree", Dfree(space, 0) == 0 && space[1] == 711 && space[2] == 512 && space[3] == 2 &&
                   space[0] > 400 && space[0] < 600);
    check("handles", handles());
    check("Rwabs Getbpb Floprd", bios());
    check("Pexec from disk", programs());
    check("disk changed", another_disk());
}
