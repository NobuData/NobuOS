/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - floppy disks, from user mode.  The disks are made by
 * tools/testdisk.py.  Those that were written are looked at once more from outside by
 * tools/runtests.py: they must be free of damage and hold what LEFT below says.
 *
 * As FILES.TOS of the test suite (-DPROGRAM) the beginning of this file is used by
 * test_files at its end, which works in a folder it makes on any disk.
 */
#include "../src/boot.h"
#include "trap.h"
#include "draw.h"
#include "child.h"
#include "../programs/aes.h"

struct dta {
    char system[21];
    u8 attributes;
    u16 time, date, length[2];
    char name[14];
};

#ifndef PROGRAM
#define buffer (*(u8 (*)[2048])TEST_BUFFER)     /* the tests of programs use it too */
#else
static u8 buffer[2048] __attribute__((aligned(2)));
extern void check(const char *name, int ok);
#endif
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

/* The Blitter copies between the cache and the program, also when one address is odd and
   the other even: every pairing, at lengths around where it takes over and around a
   sector, and nothing before or behind the bytes may change. */
static int read_parities(const char *path, u8 seed)
{
    static const u16 sizes[] = { 1, 2, 93, 95, 96, 97, 98, 99, 511, 512, 513, 1500, 2040 };
    long h = Fopen(path, 0);
    int ok = h >= 6;

    for (u16 k = 0; ok && k < 13 * 4; k++) {
        u16 n = sizes[k >> 2];
        u32 at = 700 + (k & 1) + (k >> 2) * 300;
        u8 *p = buffer + 2 + (k >> 1 & 1);

        p[-1] = 0xA5;
        p[n] = 0x5A;
        ok = Fseek(at, h, 0) == (long)at && Fread(h, (long)n, p) == n && holds(p, at, n, seed) &&
             p[-1] == 0xA5 && p[n] == 0x5A;
    }
    return Fclose(h) == 0 && ok;
}

/* The same for writing: pieces of another pattern into a file, each read back with the
   byte before it and the byte behind it. */
static int write_parities(void)
{
    static const u16 sizes[] = { 95, 96, 97, 513, 1500 };
    long h = Fcreate("PARITY.BIN", 0);
    int ok = h >= 6;

    for (u16 i = 0; i < 2000; i++)
        buffer[i] = pattern(i, 5);          /* repeats every 2000: byte i is pattern(i % 2000) */
    for (u16 k = 0; ok && k < 24; k++)
        ok = Fwrite(h, 2000L, buffer) == 2000;
    for (u16 k = 0; ok && k < 5 * 4; k++) {
        u16 n = sizes[k >> 2], first = 101 + (k & 1);
        u32 at = (k + 1) * 2000UL + first;          /* every 2000 bytes the old pattern is the same */
        u8 *p = buffer + (k >> 1 & 1);

        for (u16 i = 0; i < n; i++)
            p[i] = pattern(i, 6);
        ok = Fseek(at, h, 0) == (long)at && Fwrite(h, (long)n, p) == n && Fseek(at - 1, h, 0) == (long)at - 1 &&
             Fread(h, n + 2L, buffer) == n + 2 && buffer[0] == pattern(first - 1, 5) && holds(buffer + 1, 0, n, 6) &&
             buffer[n + 1] == pattern(first + n, 5);
    }
    return Fclose(h) == 0 && Fdelete("PARITY.BIN") == 0 && ok;
}

static u16 count(const char *path, u16 attributes)
{
    u16 n = 0;

    for (long r = Fsfirst(path, attributes); r == 0; r = Fsnext())
        n++;
    return n;
}

static u32 length(void) { return (u32)dta.length[0] << 16 | dta.length[1]; }

#ifndef PROGRAM     /* what follows needs the test disks */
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
    ok &= count("\\FOLDER\\*.*", 0) == 41 && count("\\FOLDER\\*.*", 0x10) == 44;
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

    ok &= Mediach(0) == 0 && Mediach(9) == -15 && Getbpb(9) == 0;
    /* the same sectors, the BIOS way and the XBIOS way: 16 to 18 are track 0, side 1 */
    ok &= Rwabs(0, buffer, 3, 15, 0) == 0;
    a = *(u32 *)buffer;
    c = *(u32 *)(buffer + 1024);
    *(u32 *)buffer = ~a;
    ok &= Floprd(buffer, 0, 7, 0, 1, 1) == 0 && *(u32 *)buffer == a;
    ok &= Floprd(buffer, 0, 9, 0, 1, 1) == 0 && *(u32 *)buffer == c;
    /* to an odd address: every byte of the sector, and none before or behind it */
    ok &= Rwabs(0, buffer + 1024, 1, 15, 0) == 0;
    for (u16 i = 0; i < 512; i++)
        buffer[1 + i] = ~buffer[1024 + i];
    buffer[0] = buffer[513] = 0x5A;
    ok &= Rwabs(0, buffer + 1, 1, 15, 0) == 0 && buffer[1] == a >> 24 && buffer[0] == 0x5A && buffer[513] == 0x5A;
    for (u16 i = 0; i < 512; i++)
        ok &= buffer[1 + i] == buffer[1024 + i];
    ok &= Floprd(buffer, 0, 12, 0, 0, 1) == -8 && Rwabs(0, buffer, 1, 0, 9) == -15;
    ok &= Floprate(0, -1) == 3;
    return ok;
}

/* Programs from the disk, told what to do like those in programs.c */
static volatile struct answer answer;
/* long run_child(...): start one of them.  -> what Pexec says */
long run_child(char what, u16 mode, const char *path)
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
    /* a program of the AES, by its name, and gone with its end */
    aes(10);
    ok &= run_child('e', 0, "\\CHILD.PRG") == 0 && answer.block != aes_global[2];
    aes_from[0] = "CHILD";
    ok &= aes(13) == -1 && aes(10) == aes_global[2] && aes(19) == 1;
    ok &= run_child('g', 0, "\\CHILD.PRG") == 0 && (page = Fopen("SMALL.TXT", 0)) >= 6 && Fclose(page) == 0;
    return ok;
}

/* tools/runtests.py watches this count and changes the disk; see SWAPS there */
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

/* ---------------------------------------------------------------- writing --- */

/* Write n bytes of a pattern from place `from` on, in pieces of changing size. */
#endif

static int put(long h, u32 from, u32 n, u8 seed)
{
    static const u16 sizes[] = { 700, 1, 512, 1024, 333, 2000, 512, 5 };
    u16 k = from;

    while (n) {
        u16 now = sizes[k & 7], odd = k >> 2 & 1;

        k++;
        if (now > n)
            now = n;
        for (u16 i = 0; i < now; i++)
            buffer[odd + i] = pattern(from + i, seed);
        if (Fwrite(h, (long)now, buffer + odd) != now)
            return 0;
        from += now;
        n -= now;
    }
    return 1;
}

static int make(const char *path, u32 n, u8 seed)
{
    long h = Fcreate(path, 0);

    return h >= 6 && put(h, 0, n, seed) && Fclose(h) == 0;
}

static long free_clusters(void)
{
    long space[4];

#ifndef PROGRAM
    return Dfree(space, 1) == 0 ? space[0] : -1;
#else
    return Dfree(space, 0) == 0 ? space[0] : -1;    /* the disk the program is on */
#endif
}

#ifndef PROGRAM

static int writing_files(void)
{
    long h, h2, room = free_clusters();
    u8 *p = (u8 *)Malloc(70001L);
    int ok = make("A:\\SHORT.TXT", 5, 1) && read_all("SHORT.TXT", 5, 1);

    ok &= Fsfirst("SHORT.TXT", 0) == 0 && dta.attributes == 0x20 && length() == 5;
    ok &= make("\\PIECES.BIN", 40000, 2) && read_all("PIECES.BIN", 40000, 2);
    /* at once, from an even and from an odd address */
    for (u16 odd = 0; odd < 2; odd++) {
        for (u32 i = 0; i < 70000; i++)
            p[odd + i] = pattern(i, 3 + odd);
        h = Fcreate("ONCE.BIN", 0);         /* the second time over the first */
        ok &= h >= 6 && Fwrite(h, 70000L, p + odd) == 70000 && Fseek(0L, h, 1) == 70000 && Fclose(h) == 0 &&
              read_all("ONCE.BIN", 70000, 3 + odd);
    }
    Mfree(p);
    ok &= room - free_clusters() == 1 + 40 + 69;
    /* in the middle, over the end, and behind it */
    h = Fopen("PIECES.BIN", 2);
    ok &= Fseek(3000L, h, 0) == 3000 && put(h, 3000, 9000, 5) && Fseek(39990L, h, 0) == 39990 &&
          put(h, 39990, 2000, 5) && Fseek(0L, h, 1) == 41990 && Fseek(0L, h, 0) == 0;
    ok &= Fread(h, 2000L, buffer) == 2000 && holds(buffer, 0, 2000, 2) && Fseek(2999L, h, 0) == 2999 &&
          Fread(h, 2L, buffer) == 2 && buffer[0] == pattern(2999, 2) && buffer[1] == pattern(3000, 5);
    ok &= Fseek(11999L, h, 0) == 11999 && Fread(h, 2L, buffer) == 2 && buffer[0] == pattern(11999, 5) &&
          buffer[1] == pattern(12000, 2) && Fseek(-1L, h, 2) == 41989 && Fread(h, 2L, buffer) == 1 &&
          buffer[0] == pattern(41989, 5);
    /* the same file through a second handle */
    h2 = Fopen("PIECES.BIN", 0);
    ok &= Fseek(0L, h2, 2) == 41990 && Fseek(0L, h, 2) == 41990 && put(h, 41990, 10, 5) &&
          Fread(h2, 100L, buffer) == 10 && holds(buffer, 41990, 10, 5) && Fwrite(h2, 1L, buffer) == -36;
    ok &= Fdelete("PIECES.BIN") == -36 && Fcreate("PIECES.BIN", 0) == -36;
    ok &= Fclose(h2) == 0 && Fclose(h) == 0;
    ok &= Fsfirst("PIECES.BIN", 0) == 0 && length() == 42000;
    /* an empty one, one of exactly a cluster, and nothing written */
    ok &= make("EMPTY.NEW", 0, 0) && make("EXACT.NEW", 1024, 7) && read_all("EXACT.NEW", 1024, 7);
    h = Fopen("EXACT.NEW", 1);
    ok &= Fwrite(h, 0L, buffer) == 0 && Fclose(h) == 0;
    ok &= Fdelete("EMPTY.NEW") == 0 && Fdelete("EXACT.NEW") == 0 && Fdelete("ONCE.BIN") == 0 &&
          Fdelete("PIECES.BIN") == 0 && Fopen("ONCE.BIN", 0) == -33 && free_clusters() == room - 1;
    return ok;
}

static int refused(void)
{
    long room = free_clusters();
    int ok = Fcreate("\\NOWHERE\\X.TXT", 0) == -34 && Fcreate("*.TXT", 0) == -36 && Fcreate("", 0) == -36 &&
             Fcreate("\\OLD\\", 0) == -36 && Fcreate("OLD", 0) == -36 && Fcreate("LOCKED.TXT", 0) == -36;

    ok &= Fdelete("LOCKED.TXT") == -36 && Fdelete("NOTHERE.TXT") == -33 && Fdelete("OLD") == -33 &&
          Fdelete("*.*") == -33;
    ok &= Dcreate("OLD") == -36 && Dcreate("\\NOWHERE\\X") == -34 && Dcreate("..") == -36 && Dcreate("\\OLD\\") == -36;
    ok &= Ddelete("OLD") == -36 && Ddelete("NOTHERE") == -34 && Ddelete("LOCKED.TXT") == -34;
    ok &= Frename("LOCKED.TXT", "FREE.TXT") == -36 && Frename("NOTHERE.TXT", "X.TXT") == -33 &&
          Frename("SCATTER.BIN", "LOCKED.TXT") == -36 && Frename("SCATTER.BIN", "\\NOWHERE\\X") == -34 &&
          Frename("SCATTER.BIN", "OLD") == -36 && Frename("OLD", "OLD\\OLDER") == -36 && Frename("OLD", "NOWHERE\\OLD") == -34;
    return ok && free_clusters() == room;
}

/* A folder that has to grow, and holes in it */
static int writing_folders(void)
{
    char name[] __attribute__((aligned(4))) = "FILE00.X";
    long room = free_clusters();
    int ok = Dcreate("\\NEW") == 0 && Dcreate("A:\\NEW\\INNER") == 0 && Dsetpath("\\NEW\\INNER") == 0;
    char path[40];

    ok &= Dgetpath(path, 0) == 0 && equal(path, "\\NEW\\INNER") && Ddelete("\\NEW\\INNER") == -36 &&
          Ddelete("\\NEW") == -36 && Dsetpath("..") == 0;
    ok &= room - free_clusters() == 2;
    for (u16 i = 0; i < 40; i++) {
        name[4] = '0' + i / 10, name[5] = '0' + i % 10;
        ok &= make(name, i * 3, i);
    }
    ok &= count("*.*", 0) == 40 && room - free_clusters() == 3 + 39;
    for (u16 i = 0; i < 40; i++) {
        name[4] = '0' + i / 10, name[5] = '0' + i % 10;
        ok &= i == 7 || i == 38 ? read_all(name, i * 3, i) : Fdelete(name) == 0;
    }
    ok &= count("\\NEW\\*.*", 0x10) == 5 && make("REUSED.X", 100, 9) && room - free_clusters() == 3 + 3;
    ok &= Ddelete("INNER") == 0 && Dsetpath("INNER") == -34 && Dsetpath("\\") == 0;
    return ok;
}

/* Folders go into others with all they have, and out again; ".." leads to the new place. */
static int moving_folders(void)
{
    char path[40];
    long room = free_clusters();
    int ok = Dcreate("\\ONE") == 0 && Dcreate("\\ONE\\TWO") == 0 && Dcreate("\\ONE\\TWO\\THREE") == 0 &&
             make("\\ONE\\TWO\\THREE\\DEEP.X", 2000, 5);

    ok &= Frename("\\ONE\\TWO", "\\NEW\\TWO") == 0 && read_all("\\NEW\\TWO\\THREE\\DEEP.X", 2000, 5) &&
          Fopen("\\ONE\\TWO\\THREE\\DEEP.X", 0) == -34 && Dsetpath("\\NEW\\TWO\\THREE") == 0;
    ok &= Dgetpath(path, 0) == 0 && equal(path, "\\NEW\\TWO\\THREE") && Dsetpath("..\\..") == 0 && Dgetpath(path, 0) == 0 &&
          equal(path, "\\NEW") && Dsetpath("\\") == 0;
    /* into itself, one it contains, a name that is taken */
    ok &= Frename("\\NEW\\TWO", "\\NEW\\TWO\\X") == -36 && Frename("\\NEW\\TWO", "\\NEW\\TWO\\THREE\\X") == -36 &&
          Dcreate("\\ONE\\TWO") == 0 && Frename("\\NEW\\TWO", "\\ONE\\TWO") == -36 && Ddelete("\\ONE\\TWO") == 0;
    /* into the root folder, with another name */
    ok &= Frename("\\NEW\\TWO\\THREE", "\\TOP") == 0 && read_all("\\TOP\\DEEP.X", 2000, 5) && Dsetpath("\\TOP\\..") == 0 &&
          Dgetpath(path, 0) == 0 && !path[0];
    ok &= Fdelete("\\TOP\\DEEP.X") == 0 && Ddelete("\\TOP") == 0 && Ddelete("\\NEW\\TWO") == 0 && Ddelete("\\ONE") == 0;
    return ok && free_clusters() == room;
}

static int renaming(void)
{
    int ok = make("FIRST.TXT", 3000, 11) && Frename("FIRST.TXT", "second.txt") == 0 &&
             Fopen("FIRST.TXT", 0) == -33 && read_all("SECOND.TXT", 3000, 11);
    long room = free_clusters(), h;

    ok &= Frename("SECOND.TXT", "\\NEW\\MOVED.TXT") == 0 && Fopen("SECOND.TXT", 0) == -33 &&
          read_all("\\NEW\\MOVED.TXT", 3000, 11) && free_clusters() == room;
    ok &= Frename("\\NEW\\MOVED.TXT", "\\NEW\\MOVED.TXT") == 0 && Frename("\\NEW", "\\NEWER") == 0 &&
          read_all("\\NEWER\\MOVED.TXT", 3000, 11) && Frename("\\NEWER", "\\NEW") == 0;
    ok &= moving_folders();
    /* a file keeps its new name when it is closed */
    h = Fcreate("OPEN.TXT", 0);
    ok &= put(h, 0, 600, 12) && Frename("OPEN.TXT", "NEW\\OPEN.TXT") == -36 && Frename("OPEN.TXT", "NAMED.TXT") == 0 &&
          Fclose(h) == 0 && read_all("NAMED.TXT", 600, 12) && Fdelete("NAMED.TXT") == 0;
    return ok;
}

static int attributes_and_times(void)
{
    static const u16 midnight = 23 << 11 | 59 << 5 | 29, leap = (2028 - 1980) << 9 | 2 << 5 | 28;
    u16 when[2] = { 10 << 11 | 20 << 5 | 15, (1999 - 1980) << 9 | 12 << 5 | 31 };
    int ok = Tsetdate(leap) == 0 && Tsettime(midnight) == 0 && Tgetdate() == leap && Tgettime() == midnight;
    long h;

    for (u16 i = 0; i < 180; i++)
        Vsync();
    ok &= Tgetdate() == leap + 1 && Tgettime() <= 2;
    ok &= Tsetdate((2027 - 1980) << 9 | 2 << 5 | 29) == -1 && Tsetdate(13 << 5 | 1) == -1 && Tsetdate(1 << 5) == -1 &&
          Tsettime(24 << 11) == -1 && Tsettime(60 << 5) == -1 && Tsettime(30) == -1;
    Settime((u32)((2026 - 1980) << 9 | 12 << 5 | 31) << 16 | midnight);
    ok &= Gettime() == (long)((u32)((2026 - 1980) << 9 | 12 << 5 | 31) << 16 | midnight);
    for (u16 i = 0; i < 180; i++)
        Vsync();
    ok &= Tgetdate() == ((2027 - 1980) << 9 | 1 << 5 | 1);

    ok &= make("DATED.TXT", 10, 13) && Fsfirst("DATED.TXT", 0) == 0 && dta.date == ((2027 - 1980) << 9 | 1 << 5 | 1) &&
          dta.time <= 1 << 5;
    h = Fopen("DATED.TXT", 0);
    ok &= Fdatime(when, h, 1) == 0 && Fclose(h) == 0 && Fsfirst("DATED.TXT", 0) == 0 && dta.time == when[0] &&
          dta.date == when[1] && length() == 10;
    ok &= Fattrib("DATED.TXT", 1, 1) == 1 && Fopen("DATED.TXT", 2) == -36 && Fattrib("DATED.TXT", 0, 0) == 1 &&
          Fdelete("DATED.TXT") == -36 && Fattrib("DATED.TXT", 1, 2) == 2 && Fsfirst("DATED.TXT", 0) == -33 &&
          Fattrib("OLD", 1, 1) == -36 && Fattrib("OLD", 1, 0x13) == 0x12 && Fattrib("OLD", 0, 0) == 0x12 &&
          Fsfirst("OLD", 0x10) == -33 && Fsfirst("OLD", 0x12) == 0 && Fattrib("OLD", 1, 0x10) == 0x10 && Fattrib("DATED.TXT", 1, 0x10) == 0 && read_all("DATED.TXT", 10, 13) && Fdelete("DATED.TXT") == 0;
    h = Fcreate("THE DISK.NEW", 8);         /* a label: the old one is replaced */
    ok &= h >= 6 && Fclose(h) == 0 && Fsfirst("\\*.*", 8) == 0 && equal(dta.name, "THE DISK.NEW") && Fsnext() == -49;
    return ok;
}

static int full(void)
{
    char name[] __attribute__((aligned(4))) = "R000";
    long room = free_clusters(), h = Fcreate("HUGE.BIN", 0), n = 0, got;
    u8 *p = (u8 *)Malloc(32000L);
    u16 i, made;
    int ok;

    while ((got = Fwrite(h, 32000L, p)) == 32000)
        n += got;
    ok = got >= 0 && n + got == room * 1024 && Fwrite(h, 100L, p) == 0 && free_clusters() == 0;
    ok &= Dcreate("NOROOM") == -36 && Fcreate("NOBYTE.TXT", 0) >= 6;
    ok &= Fclose(h) == 0 && Fsfirst("HUGE.BIN", 0) == 0 && length() == (u32)room * 1024;
    ok &= Fdelete("HUGE.BIN") == 0 && free_clusters() == room;
    Mfree(p);
    Fclose(h + 1);
    ok &= Fdelete("NOBYTE.TXT") == 0;
    /* the root folder cannot grow */
    for (made = 0; made < 120; made++) {
        name[1] = '0' + made / 100, name[2] = '0' + made / 10 % 10, name[3] = '0' + made % 10;
        h = Fcreate(name, 0);
        if (h < 6)
            break;
        ok &= Fclose(h) == 0;
    }
    ok &= h == -36 && made > 90 && made < 112 && Dcreate("NOROOM") == -36 && count("\\R???", 0) == made;
    for (i = 0; i < made; i++) {
        name[1] = '0' + i / 100, name[2] = '0' + i / 10 % 10, name[3] = '0' + i % 10;
        ok &= Fdelete(name) == 0;
    }
    return ok && free_clusters() == room;
}

/* Sectors, past the files: in clusters that are free */
static int writing_sectors(void)
{
    int ok = 1;

    for (u16 i = 0; i < 2048; i++)
        buffer[i] = pattern(i, 21);
    ok &= Rwabs(1, buffer + 1, 3, 1437, 0) == 0 && Flopver(buffer + 1600, 0, 1, 79, 1, 9) == 0 &&
          *(u16 *)(buffer + 1600) == 0;
    for (u16 i = 0; i < 1600; i++)
        buffer[i] = 0;
    ok &= Floprd(buffer, 0, 7, 79, 1, 3) == 0 && holds(buffer, 1, 1536, 21);
    ok &= Flopwr(buffer, 0, 2, 79, 1, 2) == 0 && Rwabs(0, buffer, 2, 1432, 0) == 0 && holds(buffer, 1, 1024, 21);
    ok &= Flopver(buffer, 0, 8, 79, 1, 4) == 0 && ((u16 *)buffer)[0] == 10 && ((u16 *)buffer)[1] == 11 &&
          ((u16 *)buffer)[2] == 0;
    /* files see it at once: hide the second entry of the root folder */
    ok &= Fsfirst("SCATTER.BIN", 0) == 0 && Rwabs(0, buffer, 1, 11, 0) == 0 && buffer[32] == 'S';
    buffer[32 + 11] = 0x22;
    ok &= Rwabs(1, buffer, 1, 11, 0) == 0 && Fsfirst("SCATTER.BIN", 0) == -33;
    buffer[32 + 11] = 0x20;
    ok &= Rwabs(1, buffer, 1, 11, 0) == 0 && Fsfirst("SCATTER.BIN", 0) == 0;
    ok &= Rwabs(1, buffer, 1, 0, 9) == -15 && Flopwr(buffer + 1, 0, 1, 79, 1, 1) == -5;
    return ok;
}

/* Many changes in no order, against a record of what should be there.  Every file is
   a pattern with a part that was overwritten with another one. */
enum { MANY = 10 };
static struct { u32 length, from, to; u8 there, seed, inside, folder; } model[MANY];
static u32 dice;

static u32 roll(u16 most)
{
    dice ^= dice << 13;
    dice ^= dice >> 17;
    dice ^= dice << 5;
    return (u16)(dice >> 8) % most;
}

static const char *path_of(u16 i)
{
    static char path[16];
    const char *from = "\\MANY\\M0.BIN";

    for (u16 k = 0; k < 13; k++)
        path[k] = from[k];
    path[7] = '0' + i;
    return model[i].folder ? path : path + 5;
}

static int matches(u16 i)
{
    long h = Fopen(path_of(i), 0), got;
    u32 at = 0;

    if (!model[i].there)
        return h == -33;
    if (h < 6)
        return 0;
    while ((got = Fread(h, 2048L, buffer)) > 0)
        for (u16 k = 0; k < got; k++, at++)
            if (buffer[k] != pattern(at, at >= model[i].from && at < model[i].to ? model[i].inside : model[i].seed))
                return 0;
    return at == model[i].length && Fclose(h) == 0;
}

static int many_changes(u32 start)
{
    int ok = Dcreate("\\MANY") == 0;

    dice = start;
    for (u16 i = 0; i < MANY; i++)
        model[i].there = model[i].folder = 0;
    for (u16 n = 0; n < 120 && ok; n++) {
        u16 i = roll(MANY), what = roll(10);
        long h;

        if (!model[i].there || what == 0) {
            model[i].length = roll(5) ? roll(9000) : roll(60000);
            model[i].from = model[i].to = 0;
            model[i].there = 1;
            model[i].seed = n;
            ok &= make(path_of(i), model[i].length, n);
        } else if (what < 4) {              /* longer; what is inside is written back first */
            u32 more = roll(3) ? roll(1500) : roll(20000);

            h = Fopen(path_of(i), 2);
            ok &= h >= 6 && Fseek(model[i].from, h, 0) >= 0 &&
                  put(h, model[i].from, model[i].to - model[i].from, model[i].seed) && Fseek(0L, h, 2) >= 0 &&
                  put(h, model[i].length, more, model[i].seed) && Fclose(h) == 0;
            model[i].to = model[i].from = 0;
            model[i].length += more;
        } else if (what < 6 && model[i].length) {
            h = Fopen(path_of(i), 2);
            ok &= h >= 6 && put(h, 0, model[i].to, model[i].seed);
            model[i].from = roll(model[i].length > 60000 ? 60000 : model[i].length);
            model[i].to = model[i].from + roll(4000);
            model[i].inside = n + 128;
            ok &= Fseek(model[i].from, h, 0) >= 0 &&
                  put(h, model[i].from, model[i].to - model[i].from, model[i].inside) && Fclose(h) == 0;
            if (model[i].to > model[i].length)
                model[i].length = model[i].to;
        } else if (what < 8) {
            ok &= Fdelete(path_of(i)) == 0;
            model[i].there = 0;
        } else if (what == 8) {
            char old[16];
            const char *p = path_of(i);
            u16 k = 0;

            while ((old[k] = p[k]))
                k++;
            model[i].folder ^= 1;
            ok &= Frename(old, path_of(i)) == 0;
        } else {
            ok &= matches(roll(MANY));
        }
    }
    for (u16 i = 0; i < MANY; i++)
        ok &= matches(i);
    /* LEFT: the name says what tools/runtests.py has to find inside */
    for (u16 i = 0; i < MANY && ok; i++)
        if (model[i].there) {
            char name[] __attribute__((aligned(4))) = "\\L0000000.000";
            u32 v = model[i].length;
            long h = Fopen(path_of(i), 1);

            ok &= Fseek(model[i].from, h, 0) >= 0 &&
                  put(h, model[i].from, model[i].to - model[i].from, model[i].seed) && Fclose(h) == 0;
            for (u16 k = 8; k > 1; k--, v >>= 4)
                name[k] = "0123456789ABCDEF"[v & 15];
            name[10] = '0' + i;
            name[11] = "0123456789ABCDEF"[model[i].seed >> 4];
            name[12] = "0123456789ABCDEF"[model[i].seed & 15];
            ok &= Frename(path_of(i), name) == 0;
        }
    return ok && Ddelete("\\MANY") == 0;
}

static int protected_disk(void)
{
    long space = free_clusters();
    u16 before = count("\\*.*", 0x16);
    int ok = Fcreate("NOT.TXT", 0) == -13 && Dcreate("NOT") == -13 && Fdelete("SHORT.TXT") == -13 &&
             Frename("SHORT.TXT", "LONG.TXT") == -13 && Rwabs(1, buffer, 1, 1439, 0) == -13;
    long h = Fopen("SHORT.TXT", 2);

    /* it is only found out when the file is closed */
    ok &= h >= 6 && Fwrite(h, 3L, "abc") == 3 && Fclose(h) == -13;
    return ok && count("\\*.*", 0x16) == before && free_clusters() == space && read_all("SHORT.TXT", 5, 1) &&
           Fopen("NOT.TXT", 0) == -33;
}

/* The disk went out and came back, so nothing is lost, though it has changed since it was
   first looked at. */
static int same_disk(long h)
{
    return Fread(h, 2L, buffer) == 2 && holds(buffer, 0, 2, 1) && Fclose(h) == 0;
}

/* Take the disk out while a file is being written: the other disk must not get it,
   neither by writing on nor by closing the file.  tools/runtests.py makes sure that
   disk is as it was. */
static int pulled_out(void)
{
    long h = Fcreate("LOST.TXT", 0);
    int ok = h >= 6 && Fwrite(h, 10L, "0123456789") == 10;

    change_disk();
    ok &= Fwrite(h, 10L, "0123456789") == -14 && Fclose(h) == -14;
    change_disk();
    ok &= (h = Fcreate("LOST.TXT", 0)) >= 6 && Fwrite(h, 10L, "0123456789") == 10;
    change_disk();
    ok &= Fclose(h) == -14 && Fclose(h) == -37;
    /* or by using another drive so much that the cache needs the room */
    change_disk();
    ok &= (h = Fcreate("LOST.TXT", 0)) >= 6 && Fwrite(h, 10L, "0123456789") == 10;
    change_disk();
    ok &= make("C:\\LONG.BIN", 60000, 5) && read_all("D:\\FAR.BIN", 5000, 9) && read_all("C:\\LONG.BIN", 60000, 5) &&
          Fdelete("C:\\LONG.BIN") == 0 && Fclose(h) == -14;
    ok &= Fopen("LOST.TXT", 0) == -33 && (h = Fopen("NEW.TXT", 0)) >= 6 && Fclose(h) == 0;
    return ok;
}

static void test_writing(void)
{
    u16 today = Tgetdate();
    static u32 rounds;
    long h;

    change_disk();
    check("disk for writing", Fsfirst("A:\\SCATTER.BIN", 0) == 0 && Dsetpath("\\") == 0);
    check("Fcreate Fwrite Fdelete", writing_files());
    check("odd and even addresses, writing", write_parities());
    check("changes refused", refused());
    check("Dcreate Ddelete", writing_folders());
    check("Frename", renaming());
    check("Fattrib Fdatime, clock", attributes_and_times());
    Tsetdate(today);
    check("disk full", full());
    check("write sectors", writing_sectors());
    check("written by a child", run_child('k', 0, "CHILD.PRG") == 0 && Fsfirst("CHILD.OUT", 0) == 0 && length() == 26);
    check("many changes", many_changes(0x1234567 + rounds++));
    h = Fopen("SHORT.TXT", 0);
    change_disk();
    check("same disk again", same_disk(h));
    check("write protected", protected_disk());
    change_disk();
    check("disk taken out", pulled_out());
    change_disk();
}

/* ------------------------------------------------------------- hard disks --- */

/* What tools/mkhard.py made */
static const struct { u16 bytes, clusters; } parts[] = {
    { 512, 16300 }, { 1024, 20400 }, { 512, 5070 }, { 512, 4860 }, { 512, 51100 }, { 512, 20360 }
};

/* Files behind sector 65535 of a partition, and behind 1 GB of a disk */
static int far_away(u16 drive)
{
    const u16 *b = (const u16 *)Getbpb(drive);
    long space[4], h = Fopen("FAR.BIN", 2), room;
    int ok;

    if (!b || h < 6)
        return 0;
    ok = Mediach(drive) == 0 && b[0] == parts[drive - 2].bytes && b[8] == 1 && Dgetdrv() == drive;

    ok &= b[7] >= parts[drive - 2].clusters && b[7] < parts[drive - 2].clusters + 100;
    ok &= Dfree(space, 0) == 0 && (u16)space[1] == b[7] && (u32)(u16)space[2] * (u16)space[3] == b[2];
    room = space[0];
    ok &= read_all("FAR.BIN", 5000, 9) && read_at_once("FAR.BIN", 5000, 9, 1);
    ok &= Fseek(100L, h, 0) == 100 && put(h, 100, 3000, 77) && Fseek(99L, h, 0) == 99 &&
          Fread(h, 2L, buffer) == 2 && buffer[0] == pattern(99, 9) && buffer[1] == pattern(100, 77);
    ok &= Fseek(100L, h, 0) == 100 && put(h, 100, 3000, 9) && Fclose(h) == 0 && read_all("FAR.BIN", 5000, 9);
    /* the space that is left is only counted once: it has to stay right */
    ok &= make("ONE.BIN", 100, 1) && Dfree(space, drive + 1) == 0 && space[0] == room - 1 && Fdelete("ONE.BIN") == 0 &&
          Dfree(space, 0) == 0 && space[0] == room;
    return ok;
}

static int hard_sectors(void)
{
    u32 *p = (u32 *)buffer, first;
    int ok = Dmaread(0L, 1, buffer, 0) == 0 && buffer[0x1C7] == 'G' && buffer[0x1C9] == 'M';

    ok &= Dmaread(0L, 1, buffer, 1) == 0 && buffer[0x1FE] == 0x55 && Dmaread(0L, 1, buffer, 5) != 0 &&
          Dmaread(0L, 1, buffer, 9) == -15;
    /* sector 1 of drive D has 1024 bytes: the third of 512 */
    ok &= Rwabs(0, buffer, 1, 1, 3) == 0 && p[0] == 0xF8FFFFFFUL;
    first = 16 * 2048L + 2 + 1;
    ok &= Dmaread(first + 2, 1, buffer + 1024, 0) == 0 && p[256] == 0xF8FFFFFFUL;
    /* the last sectors of drive G, by their long number, to an odd address and back */
    ok &= Rwabsl(0, buffer + 1, 2, 819198L, 6) == 0 && Rwabsl(1, buffer + 1, 2, 819198L, 6) == 0;
    ok &= Rwabsl(0, buffer, 1, 819200L, 6) == -8 && Rwabsl(0, buffer, 3, 819198L, 6) == -8 &&
          Rwabs(0, buffer, 1, 32767, 4) == -8 && Rwabs(0, buffer, 1, 0, 8) == -15;
    /* the last sector of the first disk belongs to nobody */
    for (u16 i = 0; i < 512; i++)
        buffer[i] = pattern(i, 33);
    ok &= Dmawrite(68 * 2048L - 1, 1, buffer, 0) == 0;
    buffer[0] = 0;
    ok &= Dmaread(68 * 2048L - 1, 1, buffer + 1, 0) == 0 && holds(buffer + 1, 0, 512, 33);
    return ok;
}

/* Up to the last cluster, and not one further */
static int hard_full(void)
{
    long space[4], room, h = Fcreate("FULL.BIN", 0), n = 0, got;
    u8 *p = (u8 *)Malloc(32000L);
    int ok = Dfree(space, 0) == 0;

    room = space[0];
    while ((got = Fwrite(h, 32000L, p)) == 32000)
        n += got;
    Mfree(p);
    ok &= n + got == room * 1024 && Dfree(space, 0) == 0 && space[0] == 0 && Fclose(h) == 0;
    ok &= read_all("FAR.BIN", 5000, 9) && Fdelete("FULL.BIN") == 0 && Dfree(space, 0) == 0 && space[0] == room;
    return ok;
}

static void test_hard(void)
{
    static u32 rounds;

    check("hard disks found", (Drvmap() & 0xFC) == 0xFC && Drvmap() < 0x100);
    check("Dmaread, large sectors", hard_sectors());
    for (u16 d = 2; d < 8; d++) {
        Dsetdrv(d);
        check("far away", far_away(d));
        if (d == 4 || d == 5)
            check("hard disk full", hard_full());
        check("many changes, hard disk", many_changes(0x7654321 + d * 8 + rounds));
    }
    /* from one drive to another, and nothing gets mixed up */
    check("two drives", make("D:\\COPY.ONE", 3000, 3) && read_all("F:\\FAR.BIN", 5000, 9) &&
                        read_all("D:\\COPY.ONE", 3000, 3) && Fdelete("D:\\COPY.ONE") == 0 &&
                        Frename("C:\\FAR.BIN", "D:\\F.BIN") == -48);
    Dsetdrv(0);
    rounds++;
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
    check("odd and even addresses, reading", read_parities("BIG.BIN", 1));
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
    test_writing();
    test_hard();
}
#else

/* ---------------------------------------------------------------- FILES.TOS --- */

static int ends(const char *text, const char *end)
{
    const char *a = text, *b = end;

    while (*a)
        a++;
    while (*b)
        b++;
    while (b > end && a > text && a[-1] == b[-1])
        a--, b--;
    return b == end;
}

static int writing(void)
{
    long h = Fopen("PIECES.BIN", 2), h2;
    int ok = h >= 6;

    /* in the middle, over the end, and behind it */
    ok &= Fseek(3000L, h, 0) == 3000 && put(h, 3000, 9000, 5) && Fseek(39990L, h, 0) == 39990 &&
          put(h, 39990, 2000, 5) && Fseek(0L, h, 1) == 41990 && Fseek(0L, h, 0) == 0;
    ok &= Fread(h, 2000L, buffer) == 2000 && holds(buffer, 0, 2000, 2) && Fseek(2999L, h, 0) == 2999 &&
          Fread(h, 2L, buffer) == 2 && buffer[0] == pattern(2999, 2) && buffer[1] == pattern(3000, 5);
    ok &= Fseek(11999L, h, 0) == 11999 && Fread(h, 2L, buffer) == 2 && buffer[0] == pattern(11999, 5) &&
          buffer[1] == pattern(12000, 2) && Fseek(-1L, h, 2) == 41989 && Fread(h, 2L, buffer) == 1 &&
          buffer[0] == pattern(41989, 5);
    /* the same file through a second handle, which may only read */
    h2 = Fopen("PIECES.BIN", 0);
    ok &= Fseek(0L, h2, 2) == 41990 && Fseek(0L, h, 2) == 41990 && put(h, 41990, 10, 5) &&
          Fread(h2, 100L, buffer) == 10 && holds(buffer, 41990, 10, 5) && Fwrite(h2, 1L, buffer) == -36;
    ok &= Fclose(h2) == 0 && Fclose(h) == 0 && Fsfirst("PIECES.BIN", 0) == 0 && length() == 42000;
    return ok;
}

static int seeks(void)
{
    static const u32 places[] = { 39999, 0, 20000, 19999, 1024, 1023, 30000, 512 };
    long h = Fopen("SEEK.BIN", 0);
    int ok = h >= 6;

    for (u16 i = 0; i < 8; i++)
        ok &= Fseek(places[i], h, 0) == (long)places[i] && Fread(h, 1L, buffer) == 1 &&
              buffer[0] == pattern(places[i], 4);
    ok &= Fseek(-10L, h, 2) == 39990 && Fread(h, 100L, buffer) == 10 && holds(buffer, 39990, 10, 4);
    ok &= Fseek(-20L, h, 1) == 39980 && Fseek(0L, h, 1) == 39980;
    ok &= Fseek(1L, h, 2) == -64 && Fseek(-1L, h, 0) == -64;
    return Fclose(h) == 0 && ok;
}

static int finds(void)
{
    int ok = Fgetdta() == (long)&dta && make("A1.TXT", 10, 1) && make("A2.TXT", 700, 2) && make("B1.DAT", 0, 3);

    ok &= Fsfirst("A2.TXT", 0) == 0 && equal(dta.name, "A2.TXT") && length() == 700 && Fsnext() == -49;
    ok &= count("*.TXT", 0) == 2 && count("A?.*", 0) == 2 && count("*.DAT", 0) == 1 && count("?1.*", 0) == 2;
    ok &= count("*.*", 0) == 6 && count("*.*", 0x10) == 8;      /* the folder has "." and ".." */
    ok &= Fsfirst("NONE.*", 0) == -33 && Fsfirst("NOWHERE\\*.*", 0) == -34;
    ok &= Fsfirst("B1.DAT", 0) == 0 && length() == 0 && read_all("B1.DAT", 0, 0);
    return ok;
}

static int attributes(void)
{
    u16 when[2] = { 10 << 11 | 20 << 5 | 15, (1999 - 1980) << 9 | 12 << 5 | 31 }, got[2];
    int ok = Fattrib("A1.TXT", 1, 1) == 1 && Fattrib("A1.TXT", 0, 0) == 1 && Fopen("A1.TXT", 2) == -36 &&
             Fdelete("A1.TXT") == -36 && read_all("A1.TXT", 10, 1);
    long h;

    ok &= Fattrib("A1.TXT", 1, 2) == 2 && count("*.TXT", 0) == 1 && count("*.TXT", 2) == 2 &&
          Fattrib("A1.TXT", 1, 0) == 0 && count("*.TXT", 0) == 2 && Fattrib("NONE.TXT", 0, 0) == -33;
    h = Fopen("A2.TXT", 0);
    ok &= h >= 6 && Fdatime(when, h, 1) == 0 && Fdatime(got, h, 0) == 0 && got[0] == when[0] && got[1] == when[1] &&
          Fclose(h) == 0 && Fsfirst("A2.TXT", 0) == 0 && dta.time == when[0] && dta.date == when[1] && length() == 700;
    return ok;
}

static int renames(void)
{
    int ok = Frename("A2.TXT", "c2.txt") == 0 && Fopen("A2.TXT", 0) == -33 && read_all("C2.TXT", 700, 2);

    ok &= Frename("C2.TXT", "A1.TXT") == -36 && Frename("NONE.TXT", "X.TXT") == -33 &&
          Frename("C2.TXT", "NOWHERE\\X.TXT") == -34;
    ok &= Dcreate("SUB") == 0 && Frename("C2.TXT", "SUB\\MOVED.TXT") == 0 && Fopen("C2.TXT", 0) == -33 &&
          read_all("SUB\\MOVED.TXT", 700, 2) && Frename("SUB\\MOVED.TXT", "A2.TXT") == 0 && read_all("A2.TXT", 700, 2);
    return ok;
}

static int paths(void)
{
    char path[128];
    int ok = Dcreate("SUB\\INNER") == 0 && Dcreate("SUB") == -36 && Ddelete("SUB") == -36;

    ok &= Dsetpath("SUB\\INNER") == 0 && Dgetpath(path, 0) == 0 && ends(path, "\\FILES.TMP\\SUB\\INNER");
    ok &= make("DEEP.X", 2000, 5) && read_all("..\\.\\inner\\deep.x", 2000, 5) && Fopen("..\\DEEP.X", 0) == -33;
    ok &= Dsetpath("..\\..") == 0 && Dgetpath(path, 0) == 0 && ends(path, "\\FILES.TMP") &&
          read_all("SUB\\INNER\\DEEP.X", 2000, 5);
    ok &= Dsetpath("NOTHERE") == -34 && Dsetpath("A1.TXT") == -34 && Fopen("NOTHERE\\X.X", 0) == -34 &&
          Fopen("X.X", 0) == -33 && Fcreate("NOTHERE\\X.X", 0) == -34 && Ddelete("NOTHERE") == -34;
    ok &= Ddelete("SUB\\INNER") == -36 && Fdelete("SUB\\INNER\\DEEP.X") == 0 && Ddelete("SUB\\INNER") == 0 &&
          Dsetpath("SUB\\INNER") == -34;
    return ok;
}

/* A folder that has to grow, and holes in it */
static int growing(void)
{
    char name[] __attribute__((aligned(4))) = "FILE00.X";
    int ok = Dsetpath("SUB") == 0;

    for (u16 i = 0; i < 40; i++) {
        name[4] = '0' + i / 10, name[5] = '0' + i % 10;
        ok &= make(name, i * 3, i);
    }
    ok &= count("*.*", 0) == 40;
    for (u16 i = 0; i < 40; i++) {
        name[4] = '0' + i / 10, name[5] = '0' + i % 10;
        ok &= i == 7 || i == 38 ? read_all(name, i * 3, i) : Fdelete(name) == 0;
    }
    ok &= count("*.*", 0) == 2 && make("REUSED.X", 100, 9) && count("*.*", 0) == 3 && read_all("FILE38.X", 114, 38);
    ok &= Fdelete("REUSED.X") == 0 && Fdelete("FILE07.X") == 0 && Fdelete("FILE38.X") == 0 && count("*.*", 0) == 0;
    ok &= Dsetpath("..") == 0 && Ddelete("SUB") == 0;
    return ok;
}

static int inputs(void)
{
    long h = Fcreate("HELLO.TXT", 0), h2, saved;
    int ok = h >= 6 && Fwrite(h, 14L, "Hello, disk.\r\n") == 14 && Fclose(h) == 0;

    /* standard input from a file, and back */
    h = Fopen("HELLO.TXT", 0);
    saved = Fdup(0);
    ok &= h >= 6 && saved >= 6 && Fforce(0, h) == 0 && Fread(0, 5L, buffer) == 5 && buffer[0] == 'H' &&
          Fread(h, 1L, buffer) == 1 && buffer[0] == ',';
    h2 = Fdup(0);
    ok &= h2 >= 6 && Fforce(0, saved) == 0 && Fclose(saved) == 0;
    ok &= Fclose(h) == 0 && Fread(h2, 1L, buffer) == 1 && buffer[0] == ' ' && Fclose(h2) == 0 && Fclose(h2) == -37;
    ok &= Fread(h2, 1L, buffer) == -37 && Fread(99, 1L, buffer) == -37 && Fdelete("HELLO.TXT") == 0;
    return ok;
}

/* void test_files(void): the tests of FILES.TOS, in a folder FILES.TMP beside it */
void test_files(void)
{
    static const char *const left[] = { "PIECES.BIN", "ONCE.BIN", "SEEK.BIN", "A1.TXT", "A2.TXT", "B1.DAT" };
    char path[128];
    long room, space[4];
    u8 *p = (u8 *)Malloc(70001L);
    int ok;

    Fsetdta(&dta);
    ok = Dfree(space, 0) == 0 && space[0] > 0 && space[0] <= space[1] && space[2] >= 512 && space[3] >= 1;
    check("Dfree", ok);
    room = space[0];
    if (!ok || !p || room < 400) {
        check("400 clusters free on the disk, 70 KB of memory", 0);
        return;
    }
    ok = Dcreate("FILES.TMP") == 0 && Dsetpath("FILES.TMP") == 0 && Dgetpath(path, 0) == 0 && ends(path, "\\FILES.TMP");
    check("Dcreate Dsetpath Dgetpath", ok);
    if (!ok) {
        check("a new folder FILES.TMP (delete an old one first)", 0);
        return;
    }
    check("Fcreate Fwrite, Fread in pieces", make("PIECES.BIN", 40000, 2) && read_all("PIECES.BIN", 40000, 2) &&
          Fsfirst("PIECES.BIN", 0) == 0 && length() == 40000 && free_clusters() < room);
    /* at once, from an even and from an odd address; the second time over the first */
    ok = 1;
    for (u16 odd = 0; odd < 2; odd++) {
        long h;

        for (u32 i = 0; i < 70000; i++)
            p[odd + i] = pattern(i, 3 + odd);
        h = Fcreate("ONCE.BIN", 0);
        ok &= h >= 6 && Fwrite(h, 70000L, p + odd) == 70000 && Fseek(0L, h, 1) == 70000 && Fclose(h) == 0 &&
              read_all("ONCE.BIN", 70000, 3 + odd) && read_at_once("ONCE.BIN", 70000, 3 + odd, odd);
    }
    Mfree(p);
    check("70000 bytes at once", ok);
    check("odd and even addresses, reading", read_parities("ONCE.BIN", 4));
    check("odd and even addresses, writing", write_parities());
    check("writing into a file, two handles", writing());
    check("Fseek", make("SEEK.BIN", 40000, 4) && seeks());
    check("Fsfirst Fsnext", finds());
    check("Fattrib Fdatime", attributes());
    check("Frename", renames());
    check("folders and paths", paths());
    check("a folder that grows", growing());
    check("Fdup Fforce, handles", inputs());
    check("Pexec, no such program", Pexec(0, "NOTHERE.PRG", "", 0L) == -33);
    ok = 1;
    for (u16 i = 0; i < 6; i++)
        ok &= Fdelete(left[i]) == 0;
    ok &= count("*.*", 0) == 0 && Dsetpath("..") == 0 && Ddelete("FILES.TMP") == 0 && Dsetpath("FILES.TMP") == -34;
    check("all deleted, the space is back", ok && free_clusters() == room);
}
#endif
