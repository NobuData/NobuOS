/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - memory and programs, from user mode.
 */
#include "../src/boot.h"
#include "trap.h"
#include "room.h"
#include "child.h"

#define Bconstat(d) T_ww(13, 1, d)

/* ------------------------------------------------------------------ memory --- */

enum { SLOTS = 60 };
static struct { u32 *at; u32 size; u32 mark; } slot[SLOTS];
static u32 noise;

static u32 rnd(void)
{
    noise ^= noise << 13;
    noise ^= noise >> 17;
    noise ^= noise << 5;
    return noise;
}

static u32 last_word(u16 i)
{
    return (slot[i].size >> 2) - 1;
}

static int intact(u16 i)
{
    return slot[i].at[0] == slot[i].mark && slot[i].at[last_word(i)] == ~slot[i].mark;
}

static void mark(u16 i)
{
    slot[i].mark = rnd();
    slot[i].at[0] = slot[i].mark;
    slot[i].at[last_word(i)] = ~slot[i].mark;
}

/* No block may touch another one or leave the memory there is. */
static int apart(u16 n, u32 low, u32 high)
{
    u32 a = (u32)slot[n].at, b = a + slot[n].size;

    if (a < low || b > high || a & 3)
        return 0;
    for (u16 i = 0; i < SLOTS; i++)
        if (i != n && slot[i].at && a < (u32)slot[i].at + slot[i].size && (u32)slot[i].at < b)
            return 0;
    return 1;
}

/* Allocate, shrink and free at random.  Everything must come back at the end. */
static int workload(u32 most)
{
    u32 low = Malloc(most), high = low + most;
    int ok = low != 0 && Malloc(4L) == 0;

    ok &= Mfree(low) == 0;
    for (u16 round = 0; round < 1500 && ok; round++) {
        u16 i = (u16)rnd() % SLOTS;
        u32 r = rnd();

        if (!slot[i].at) {
            /* small, large, and multiples of 256 */
            u32 size = r & 1 ? (r >> 8 & 0xFFF) + 8 : r & 2 ? (r >> 8 & 0x3FFF) + 8 : (r >> 8 & 31) * 256 + 256;

            slot[i].at = (u32 *)Malloc(size);
            if (!slot[i].at) {
                ok = Malloc(-1L) < (long)size;
                continue;
            }
            slot[i].size = (size + 3) & ~3UL;
            ok = apart(i, low, high);
            mark(i);
        } else if (r & 1) {
            ok = intact(i) && Mfree(slot[i].at) == 0;
            slot[i].at = 0;
        } else {
            u32 size = (slot[i].size >> 1) + 5;

            if (size > slot[i].size) {
                ok = Mshrink(slot[i].at, slot[i].size + 1) == -67;
                continue;
            }
            ok = intact(i) && Mshrink(slot[i].at, size) == 0;
            slot[i].size = (size + 3) & ~3UL;
            ok &= slot[i].at[0] == slot[i].mark;
            mark(i);
        }
    }
    for (u16 i = 0; i < SLOTS; i++)
        if (slot[i].at) {
            ok &= intact(i) && Mfree(slot[i].at) == 0;
            slot[i].at = 0;
        }
    return ok && Malloc(-1L) == (long)most;
}

#define buffer (*(u8 (*)[3072])TEST_BUFFER)     /* as in files.c; one test at a time */

/* Take small blocks until no more can be had; the list must survive. */
static int run_out(u32 most)
{
    u32 *blocks = (u32 *)buffer;
    u16 n = 0, i;
    int ok = 1;

    while (n < 300 && (blocks[n] = Malloc(8L)) != 0)
        n++;
    for (i = 0; i < n; i += 2)
        ok &= Mfree(blocks[i]) == 0;
    for (i = 1; i < n; i += 2)
        ok &= Mfree(blocks[i]) == 0;
    return ok && n > 200 && n < 300 && Malloc(-1L) == (long)most;
}

/* Malloc, Mfree and Mshrink.  Called in user mode; leaves all memory free. */
void test_memory(void)
{
    u32 most = Malloc(-1L), a, b;

    noise = 0x2545F491;
    check("Malloc workload", workload(most));
    check("Malloc run out", run_out(most));
    check("Malloc refuses", Malloc(0L) == 0 && Malloc(most + 1) == 0 && Malloc(-2L) == 0 &&
                            Malloc(0x7FFFFFFFL) == 0);
    a = Malloc(65536L);
    b = Malloc(100L);
    check("Mfree errors", Mfree(a + 4) == -40 && Mfree(0L) == -40 && Mfree(b) == 0 &&
                          Mfree(b) == -40 && Mshrink(b, 8L) == -40);
    check("Mshrink", a && Mshrink(a, 65537L) == -67 && Mshrink(a, 65536L) == 0 &&
                     Mshrink(a, 256L) == 0 && (b = Malloc(8L)) == a + 256 && Mfree(b) == 0 &&
                     Mfree(a) == 0 && Malloc(-1L) == (long)most);
}

/* ---------------------------------------------------------------- programs --- */

extern const u8 child[];
static volatile struct answer answer;
static char command[16];

/* load_image runs in the system, so go through Supexec */
static const char *with_environment;
static const void *with_image;
static const char *with_command;
static long load_it(void) { return load_image(with_image, with_command, with_environment); }
static long load(const void *image, const char *line, const char *environment)
{
    with_image = image;
    with_command = line;
    with_environment = environment;
    return Supexec(load_it);
}

/* Start the child, telling it what to do. */
static long start(char what, const char *environment)
{
    u32 at = (u32)&answer;
    long page;

    command[0] = 9;
    command[1] = what;
    for (u16 i = 9; i >= 2; i--, at >>= 4)
        command[i] = "0123456789ABCDEF"[at & 15];
    page = load(child, command, environment);
    return page < 0 ? page : Pexec(6, 0L, page, 0L);
}

static volatile u16 ended_with, endings;   /* changed behind the compiler's back */
__attribute__((used)) void note_end(u32 result) { ended_with = result; endings++; }
/* etv_term: finds the result, a word, at 4(sp) */
extern void on_end(void);
__asm__(".text\n.globl on_end\non_end:\tmoveq #0,d0\n\tmove.w 4(sp),d0\n\tmove.l d0,-(sp)\n\t"
        "jsr note_end\n\taddq.l #4,sp\n\trts\n");

/* Pexec must give back every register but d0-d2/a0-a2. */
static int registers_kept(long page)
{
    register long d0 __asm__("d0") = page;

    __asm__ volatile("movem.l d3-d7/a3-a6,-(sp)\n\t"
                     "move.l #0x33333333,d3\n\tmove.l #0x44444444,d4\n\tmove.l #0x55555555,d5\n\t"
                     "move.l #0x66666666,d6\n\tmove.l #0x77777777,d7\n\t"
                     "move.l #0x3A3A3A3A,a3\n\tmove.l #0x4A4A4A4A,a4\n\tmove.l #0x5A5A5A5A,a5\n\tmove.l sp,a6\n\t"
                     "clr.l -(sp)\n\tmove.l d0,-(sp)\n\tclr.l -(sp)\n\tmove.w #6,-(sp)\n\tmove.w #0x4B,-(sp)\n\t"
                     "trap #1\n\tlea 16(sp),sp\n\tmoveq #0,d0\n\t"
                     "cmp.l #0x33333333,d3\n\tbne 1f\n\tcmp.l #0x44444444,d4\n\tbne 1f\n\t"
                     "cmp.l #0x55555555,d5\n\tbne 1f\n\tcmp.l #0x66666666,d6\n\tbne 1f\n\t"
                     "cmp.l #0x77777777,d7\n\tbne 1f\n\tcmp.l #0x3A3A3A3A,a3\n\tbne 1f\n\t"
                     "cmp.l #0x4A4A4A4A,a4\n\tbne 1f\n\tcmp.l #0x5A5A5A5A,a5\n\tbne 1f\n\t"
                     "cmp.l sp,a6\n\tbne 1f\n\tmoveq #1,d0\n1:\tmove.l a6,sp\n\t"
                     "movem.l (sp)+,d3-d7/a3-a6"
                     : "+d"(d0) : : CLOBBER);
    return d0;
}

static long type_c(void)
{
    keyboard_byte(0x1D);                    /* Control-C */
    keyboard_byte(0x2E);
    keyboard_byte(0xAE);
    keyboard_byte(0x9D);
    return 0;
}

static long move_mouse(void)
{
    keyboard_byte(0xF8);
    keyboard_byte(5);
    keyboard_byte(5);
    return 0;
}

static int same(const char *a, const char *b, u16 n)
{
    while (n--)
        if (*a++ != *b++)
            return 0;
    return 1;
}

static u32 checked_header(void)
{
    /* os_run in the ROM header tells programs which one is running */
    return **(u32 **)(*(u32 *)0x4F2 + 0x28);
}

/* Pexec, the ways to end, and the loader.  Called in user mode; Ptermres keeps
   a few bytes. */
void test_programs(void)
{
    static const char strings[] = "PATH=A:\\\0TEMP=B:\\\0";
    static const u16 broken[16] = { 0x601B };
    u8 *patched = buffer;
    u32 most = Malloc(-1L), root = Supexec(checked_header), old_critic, old_term;
    long page, r;

    answer.runs = 0;
    answer.image = child;
    answer.load = load;

    r = start('i', strings);
    check("Pexec result", r == 7 && answer.runs == 1);
    check("base page", answer.layout && answer.length == 9 && answer.parent == (long)root);
    check("relocation, bss", answer.fixed_up && answer.clear);
    check("user mode", answer.user_mode);
    check("memory back", Malloc(-1L) == (long)most);

    /* mode 5, looked at before it goes; mode 4 leaves its memory to us */
    page = Pexec(5, 0L, "\3abc", strings);
    check("Pexec 5", page > 0 && ((struct page *)page)->command[0] == 3 &&
                     same(((struct page *)page)->command + 1, "abc", 4) &&
                     ((struct page *)page)->environment != strings &&
                     same(((struct page *)page)->environment, strings, sizeof strings) &&
                     ((struct page *)page)->text_size == 0);
    check("Mfree a page", Mfree(((struct page *)page)->environment) == 0 && Mfree(page) == 0 &&
                          Malloc(-1L) == (long)most);
    page = load(child, command, 0);
    r = Pexec(4, 0L, page, 0L);
    check("Pexec 4", r == 7 && Malloc(-1L) < (long)most && Mfree(((struct page *)page)->environment) == 0 &&
                     Mfree(page) == 0 && Malloc(-1L) == (long)most);

    r = start('m', 0);
    check("reclaims memory", r == 1 && answer.block && Malloc(-1L) == (long)most);
    r = start('p', 0);
    check("program in program", r == 4 && answer.result == 1 && Malloc(-1L) == (long)most);

    check("Pterm0", start('0', 0) == 0);
    check("Pterm negative", start('n', 0) == 0xFFFB);
    check("ends after Super", start('s', 0) == 30 && Super(1L) == 0);
    check("ends in Supexec", start('x', 0) == 31 && Super(1L) == 0);
    check("all freed", Malloc(-1L) == (long)most);

    old_critic = Setexc(0x101, -1L);
    old_term = Setexc(0x102, (long)on_end);
    ended_with = endings = 0;
    r = start('n', 0);
    check("etv_term called", r == 0xFFFB && endings == 1 && ended_with == 0xFFFB);
    Setexc(0x102, old_term);
    r = start('v', 0);
    check("vectors restored", r == 5 && Setexc(0x101, -1L) == (long)old_critic && Setexc(0x102, -1L) == (long)old_term);
    check("os_run", Supexec(checked_header) == (long)root);

    r = start('d', 0);
    page = answer.block;
    {
        u32 timer = Setexc(0x100, -1L);

        r = start('h', 0);
        check("mouse let go", r == 8 && Setexc(0x100, -1L) == (long)timer && answer.block == (long)timer);
        for (u16 i = 0; i < 3; i++)         /* must not call the program that has gone */
            Supexec(move_mouse);
        r = start('d', 0);
        page = answer.block;
    }
    check("closes the VDI", r == 6 && page > 0 && answer.result > page && start('d', 0) == 6 && answer.block == page);

    command[1] = 'i';
    check("registers kept", registers_kept(load(child, command, 0)));

    Supexec(type_c);
    answer.block = 0;
    check("Control-C ends", start('c', 0) == 0xFFE0 && answer.block == 0);
    Supexec(type_c);
    check("Crawcin gives it", start('w', 0) == 3 && answer.block == 0x002E0003);

    check("bad program", load(broken, 0, 0) == -66 && Malloc(-1L) == (long)most);
    for (u16 i = 0; i < sizeof buffer; i++)
        patched[i] = child[i];
    *(u32 *)(patched + 10) = 0x01000000;    /* 16 MB of bss */
    check("too large", load(patched, 0, 0) == -39 && Malloc(-1L) == (long)most);
    check("Pexec errors", Pexec(0, "A:\\NONE.PRG", "", 0L) == -33 && Pexec(1, 0L, 0L, 0L) == -32 &&
                          Pexec(9, 0L, 0L, 0L) == -32);

    /* not a fast loader: all of its memory must be clear, not just the bss */
    *(u32 *)(patched + 10) = *(const u32 *)(child + 10);
    patched[25] = 0;
    {
        u32 *p = (u32 *)Malloc(most), dirty = 0;

        p[(most >> 2) - 3] = p[most >> 3] = 0x12345678;
        Mfree(p);
        page = load(patched, 0, 0);
        dirty = p[(most >> 2) - 3] | p[most >> 3];
        check("clears its memory", page > 0 && dirty == 0);
        Mfree(((struct page *)page)->environment);
        Mfree(page);
    }

    /* longwords to relocate at 4, 604 and 1112: gaps of 600 and 508 = 2 * 254 */
    {
        static const u8 places[] = { 0, 0, 0, 4, 1, 1, 92, 1, 254, 0 };
        const u32 *text;
        u32 base;
        int ok = 1;

        for (u16 i = 0; i < sizeof buffer; i++)
            patched[i] = 0;
        *(u16 *)patched = 0x601A;
        *(u32 *)(patched + 2) = 1200;
        for (u16 i = 0; i < 300; i++)
            ((u32 *)(patched + 28))[i] = i;
        for (u16 i = 0; i < sizeof places; i++)
            patched[28 + 1200 + i] = places[i];
        page = load(patched, 0, 0);
        text = (const u32 *)((struct page *)page)->text;
        base = (u32)text;
        for (u16 i = 0; i < 300; i++)
            ok &= text[i] == (i == 1 || i == 151 || i == 278 ? i + base : i);
        check("far relocations", page > 0 && ok);
        Mfree(((struct page *)page)->environment);
        Mfree(page);
    }

    r = start('r', 0);
    check("Ptermres stays", r == 9 && Malloc(-1L) < (long)most && Mshrink(answer.page, 4097L) == -67 &&
                            Mfree(answer.block) == 0 && Mfree(answer.page) == 0);
    /* its environment stays too: the lowest block, so nothing is cut in two */
    check("Ptermres memory", Malloc(-1L) >= (long)most - 8);
}
