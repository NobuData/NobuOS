/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - the shell and the desktop, from user mode: what is started next, what is
 * kept meanwhile, and the desktop itself, with a mouse and keys that a script moves.
 */
#include "../src/boot.h"
#include "trap.h"
#include "../programs/aes.h"
#include "../programs/objects.h"
#include "script.h"
#include "child.h"

extern const u16 rom_program[];
static u32 *first;                          /* the screen, three times */

/* ------------------------------------------------------------------- calls --- */

/* These are programs of the AES for as long as the call takes. */
static short shel_write(short go, short gem, const char *command, const char *tail)
{
    short is;

    aes(10);
    aes_set(0, go, gem, 1, 0, 0);
    aes_from[0] = (void *)command;
    aes_from[1] = (void *)tail;
    is = aes(121);
    aes(19);
    return is;
}

static short shel_read(char *command, char *tail)
{
    short is;

    aes(10);
    aes_from[0] = command;
    aes_from[1] = tail;
    is = aes(120);
    aes(19);
    return is;
}

static short shel_keep(short call, void *data, short n)
{
    aes_in[0] = n;
    aes_from[0] = data;
    return aes(call);
}

static int same_text(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

/* shel_write says what is next, shel_read what it was. */
static int next_program(void)
{
    static const char tail[] = "\3one two";
    char command[128], other[128];
    int ok = shel_write(1, 1, "A:\\FOLDER\\THIS.PRG", tail) == 1;

    ok &= shel_read(command, other) == 1 && same_text(command, "A:\\FOLDER\\THIS.PRG") && same_text(other, "\3one");
    ok &= shel_write(7, 1, "B:\\NO.PRG", tail) == 0;
    ok &= shel_read(command, other) == 1 && same_text(command, "A:\\FOLDER\\THIS.PRG");
    ok &= shel_write(0, 0, 0, 0) == 1 && shel_read(command, other) == 1 && !command[0] && !other[0];
    return ok;
}

/* shel_put keeps up to 4 KB, not in the memory of the program. */
static int kept(void)
{
    unsigned char *data = (unsigned char *)Malloc(4200L);
    long most;
    int ok = data != 0 && shel_keep(122, data, -1) == 4096;

    ok &= shel_keep(123, data, 0) == 1;
    most = Malloc(-1L);
    for (short i = 0; i < 4200; i++)
        data[i] = i * 5 + (i >> 8);
    ok &= shel_keep(123, data, 4096) == 1 && shel_keep(123, data, 4097) == 0;
    ok &= shel_keep(123, data + 100, 10) == 1;                              /* the rest stays */
    for (short i = 0; i < 4200; i++)
        data[i] = 0xEE;
    ok &= shel_keep(122, data, 4096) == 1 && shel_keep(122, data, 4097) == 0;
    for (short i = 0; i < 4200; i++) {
        short from = i < 10 ? i + 100 : i;

        ok &= data[i] == (i < 4096 ? (unsigned char)(from * 5 + (from >> 8)) : 0xEE);
    }
    ok &= Malloc(-1L) == most;
    for (short i = 0; i < 4096; i++)
        data[i] = 0;
    ok &= shel_keep(123, data, 4096) == 1;
    Mfree(data);
    return ok;
}

/* A resource file that is already in memory: as if rsrc_load had read it */
static int in_memory(void)
{
    char *block = (char *)Malloc(3016L), *file = block + 16;
    struct object *mine, *loaded;
    short h = Fopen("A:\\FOLDER\\TEST.RSC", 0);
    int ok = block && h > 0 && Fread(h, 3000L, file) > 36;

    Fclose(h);
    aes_from[0] = file;
    ok &= aes(115) == 1;
    aes_in[0] = aes_in[1] = 0;
    ok &= aes(112) == 1;
    mine = aes_to[0];
    ok &= (char *)mine > file && (char *)mine < file + 3000;
    ok &= aes(111) == 0;                    /* it is not the memory of rsrc_load */
    aes_from[0] = (void *)"A:\\FOLDER\\TEST.RSC";
    ok &= aes(110) == 1;
    aes_in[0] = aes_in[1] = 0;
    ok &= aes(112) == 1;
    loaded = aes_to[0];
    ok &= loaded != mine;
    for (short i = 0; i < 5; i++) {
        ok &= mine[i].type == loaded[i].type && mine[i].next == loaded[i].next && mine[i].x == loaded[i].x &&
              mine[i].y == loaded[i].y && mine[i].w == loaded[i].w && mine[i].h == loaded[i].h;
        if (mine[i].type == G_BUTTON)
            ok &= same_text((char *)mine[i].spec, "A button") && mine[i].spec != loaded[i].spec;
    }
    aes(111);
    return ok && Mfree(block) == 0;
}

/* ---------------------------------------------------------------- progress --- */

static u32 last, whole;
static short told, in_order;

static void watch(u32 done, u32 total)
{
    in_order &= total == 20000 && done > last && done <= total;
    last = done;
    whole = total;
    told++;
}
static long begin_watching(void)
{
    last = told = 0;
    in_order = 1;
    load_watch = watch;
    return 0;
}
static long stop_watching(void)
{
    load_watch = 0;
    return 0;
}

/* Someone who watches hears of every step to the end, and the program is as it should be. */
static int watched(void)
{
    const u32 *text;
    long page;
    int ok;

    Supexec(begin_watching);
    page = Pexec(3, "A:\\LARGE.PRG", "", 0L);
    Supexec(stop_watching);
    if (page <= 0)
        return 0;
    text = (const u32 *)((struct page *)page)->text;
    ok = in_order && told >= 10 && last == 20000 && whole == 20000;
    for (u16 i = 0; i < 5000; i++)
        ok &= text[i] == (((i & 3) == 1 && i < 4000) || i == 4900 ? i + (u32)text : i);
    Mfree(((struct page *)page)->environment);
    Mfree(page);
    return ok;
}

/* ------------------------------------------------------------- shell_start --- */

static long start_it(void) { shell_start(); return 0; }

/* What the shell does with it: the program runs in its folder, and a key ends its screen. */
static int started(void)
{
    /* late enough that everything is loaded, and it waits */
    static const struct act typed[] = { { 500, 'k', 0x1E }, { 0 } }, back[] = { { 500, 'k', 0x1C }, { 0 } };
    struct answer answer = { 0 };
    char tail[128], path[128];
    u32 at = (u32)&answer;
    long most = Malloc(-1L);
    int ok;

    tail[0] = 9;
    tail[1] = 'i';
    for (short i = 9; i >= 2; i--, at >>= 4)
        tail[i] = "0123456789ABCDEF"[at & 15];
    Dsetpath("\\FOLDER");
    ok = shel_write(1, 0, "A:\\CHILD.PRG", tail) == 1;
    play(typed);
    Supexec(start_it);
    ok &= !script;
    finish_script();
    while (Cconis())
        Cnecin();
    ok &= answer.runs == 1 && answer.fixed_up && answer.layout && answer.length == 9;
    ok &= Dgetpath(path, 0) == 0 && !path[0];
    /* nothing of these is left, only an alert each */
    ok &= shel_write(1, 1, "A:\\FOLDER\\NOTHERE.PRG", "") == 1;
    play(back);
    Supexec(start_it);
    ok &= !script;
    finish_script();
    ok &= Dgetpath(path, 0) == 0 && same_text(path, "\\FOLDER");
    ok &= shel_write(1, 1, "A:\\NOPRG.PRG", "") == 1;
    play(back);
    Supexec(start_it);
    ok &= !script;
    finish_script();
    ok &= shel_write(0, 0, 0, 0) == 1;
    return ok && Malloc(-1L) == most;
}

/* ------------------------------------------------------------- the desktop --- */

static long load_desktop(void) { return load_image(rom_program, 0, 0); }

/* -> what the desktop wants to start when it has done all of that */
static int desktop(const struct act *what, char *command)
{
    char tail[128];
    long most = Malloc(-1L), page = Supexec(load_desktop);
    int ok;

    if (page <= 0)
        return 0;
    play(what);
    ok = Pexec(6, 0L, page, 0L) == 0;
    ok &= !script && Malloc(-1L) == most;   /* all has happened, and all memory is back */
    ok &= shel_read(command, tail) == 1 && !tail[0];
    return ok;
}

static struct act *a;                       /* room for 72 */
static short n;

static __attribute__((noinline)) void step(u16 after, char what, u16 value, short x, short y)
{
    struct act *to = &a[n++];

    to->after = after;
    to->what = what;
    to->value = value;
    to->x = x;
    to->y = y;
    to[1].what = 0;
}

enum { K_RETURN = 0x1C, K_LEFT = 0x4B, K_RIGHT = 0x4D, K_DOWN = 0x50, K_BACK = 0x0E };

/* The dock, the drives, a folder and out again, and a program is started; when the desktop
   comes back the windows are where they were. */
static int whole_way(void)
{
    short high = Getrez() == 2, wide = Getrez() ? 640 : 320;
    short dock_x = ((wide - 88) >> 1 & -8) + 20, dock_y = (high ? 400 : 200) - 14;
    char command[128];
    int ok, same = 1;

    snapshot = first;
    n = 0;
    step(100, 'p', 16000, 0, 0);
    step(5, 'm', 0, dock_x, dock_y);
    step(5, 'b', 2, 0, 0);
    step(5, 'b', 0, 0, 0);
    step(100, 'k', K_RIGHT, 0, 0);
    step(20, 'k', K_RETURN, 0, 0);                     /* A */
    step(400, 'k', K_RIGHT, 0, 0);
    step(20, 'k', K_RETURN, 0, 0);                     /* FOLDER, which is first */
    step(500, 'k', K_BACK, 0, 0);
    step(500, 'm', 0, 4, dock_y);
    step(5, 's', 0x01, 0, 0);                          /* Escape reads it again: nothing is chosen */
    step(1, 's', 0x81, 0, 0);
    step(400, 'p', 0, 0, 0);
    for (short i = 0; i < 4; i++)
        step(10, 'k', K_RIGHT, 0, 0);
    step(20, 'k', K_RETURN, 0, 0);                     /* CHILD.PRG */
    ok = desktop(a, command) && same_text(command, "A:\\CHILD.PRG");

    /* the second time only the last part */
    snapshot = first + 8000;
    a[n - 8].after = 1200;
    ok &= desktop(a + n - 8, command) && same_text(command, "A:\\CHILD.PRG");
    for (short i = 0; i < 8000; i++)
        same &= first[i] == first[i + 8000];
    /* before any window: the dock is white inside its frame, and there is a background */
    {
        u16 bytes = high ? 80 : 160, planes = high ? 1 : wide == 640 ? 2 : 4;
        const u8 *row = (const u8 *)(first + 16000) + (u16)(dock_y - 14) * bytes;
        const u16 *inside = (const u16 *)row + (u16)((dock_x + 15) >> 4) * planes, *above = inside - (bytes >> 1) * 3;
        u16 color = 0;

        for (u16 i = 0; i < planes; i++) {
            same &= inside[i] == 0;
            color |= above[i];
        }
        same &= color != 0;
    }
    return ok && same;
}

static long size_of(const char *path)
{
    u32 dta[11];

    Fsetdta(dta);
    return Fsfirst(path, 0x16) ? -1 : (long)((dta[6] << 16) | (dta[7] >> 16));
}

static void click_at(u16 after, short x, short y)
{
    step(after, 'm', 0, x, y);
    step(10, 'b', 2, 0, 0);
    step(6, 'b', 0, 0, 0);
}

/* What is at x, y goes to the folder. */
static void drag_from(short x, short y, short to_x, short to_y)
{
    step(30, 'm', 0, x, y);
    step(10, 'b', 2, 0, 0);
    step(5, 'm', 2, to_x + 20, to_y);
    step(20, 'm', 2, to_x, to_y);
    step(5, 'm', 2, to_x + 1, to_y);        /* it is lit now, and still the target */
    step(20, 'b', 0, 0, 0);
}

static int make_small(const char *path)
{
    long h = Fcreate(path, 0);

    return Fwrite(h, 5L, path) == 5 && Fclose(h) == 0;
}

/* Two programs are dragged into the folder, with Control: copies.  It has files with these
   names, so there is a question, whose answer is for both.  Then an empty file without
   Control: it moves.  The windows are open from whole_way. */
static int dragged(void)
{
    short high = Getrez() == 2, wide = Getrez() ? 640 : 320, cell = high ? 104 : 80;
    short x = wide == 640 ? 60 + 1 + (cell >> 1) : 61, y = high ? 108 : 58, left = (wide - 272) >> 1, top = high ? 137 : 69;
    short x3 = wide == 640 ? x + 3 * cell : x, y3 = wide == 640 ? y : y + 33;       /* CHILD.PRG */
    char command[128];
    int ok = size_of("A:\\BAD.PRG") == 600 && make_small("A:\\FOLDER\\BAD.PRG") && make_small("A:\\FOLDER\\CHILD.PRG");

    n = 0;
    snapshot = first;
    step(1200, 's', 0x01, 0, 0);            /* nothing is chosen */
    step(1, 's', 0x81, 0, 0);
    click_at(400, x + cell, y);
    step(60, 's', 0x2A, 0, 0);              /* Shift: both */
    click_at(5, x3, y3);
    step(5, 's', 0xAA, 0, 0);
    step(5, 's', 0x1D, 0, 0);               /* Control */
    drag_from(x3, y3, x, y);
    step(5, 's', 0x9D, 0, 0);
    click_at(500, left + 24, top + (high ? 91 : 47));           /* Apply to All */
    click_at(20, left + 52, top + (high ? 122 : 62));           /* Replace */
    step(1500, 'b', 0, 0, 0);
    drag_from(x3 + cell, y3, x, y);         /* EMPTY.DAT */
    step(1000, 'k', K_RIGHT, 0, 0);
    for (short k = 0; k < 3; k++)
        step(10, 'k', K_RIGHT, 0, 0);
    step(20, 'k', K_RETURN, 0, 0);
    ok &= desktop(a, command) && same_text(command, "A:\\CHILD.PRG");
    ok &= size_of("A:\\BAD.PRG") == 600 && size_of("A:\\FOLDER\\BAD.PRG") == 600 && size_of("A:\\CHILD.PRG") > 5 &&
          size_of("A:\\FOLDER\\CHILD.PRG") == size_of("A:\\CHILD.PRG");
    ok &= size_of("A:\\EMPTY.DAT") < 0 && size_of("A:\\FOLDER\\EMPTY.DAT") == 0;
    ok &= Fdelete("A:\\FOLDER\\CHILD.PRG") == 0 && Fdelete("A:\\FOLDER\\BAD.PRG") == 0;
    return ok & (Frename("A:\\FOLDER\\EMPTY.DAT", "A:\\EMPTY.DAT") == 0);
}

enum { K_CONTROL = 0x1D, K_ESC = 0x01, K_F2 = 0x3C };

static void with_control(u16 after, u16 k)
{
    step(after, 's', K_CONTROL, 0, 0);
    step(5, 'k', k, 0, 0);
    step(5, 's', K_CONTROL | 0x80, 0, 0);
}

/* Without anything chosen, the nth item becomes the one. */
static void go_right(u16 after, short times)
{
    step(after, 'k', K_RIGHT, 0, 0);
    while (--times > 0)
        step(20, 'k', K_RIGHT, 0, 0);
}

/* A new folder gets another name at once, and one more after a click on it; what is taken, or
   given up with Esc, changes nothing.  Then a file becomes "read only". */
static int managed(void)
{
    short high = Getrez() == 2, wide = Getrez() ? 640 : 320, cell = high ? 104 : 80;
    short x = wide == 640 ? 60 + 1 + (cell >> 1) : 61, y = high ? 108 : 58, left = (wide - 272) >> 1, top = high ? 137 : 69;
    char command[128];
    int ok;

    n = 0;
    step(1200, 'k', K_ESC, 0, 0);           /* nothing is chosen */
    with_control(400, 0x31);                /* ^N */
    step(600, 'k', 0x2D, 0, 0);             /* X, instead of all of FOLDER_2 */
    step(10, 'k', 0x15, 0, 0);              /* Y */
    step(10, 'k', K_BACK, 0, 0);
    step(10, 'k', K_RETURN, 0, 0);
    step(600, 'k', K_F2, 0, 0);
    step(60, 'k', 0x15, 0, 0);
    step(10, 'k', K_ESC, 0, 0);             /* it is still X */
    click_at(60, x + cell, y + (high ? 14 : 13));               /* its name: another way to change it */
    step(100, 'k', K_RIGHT, 0, 0);          /* behind the X */
    for (short i = 0; i < 9; i++)           /* 1, seven times: no more than eight letters */
        step(10, 'k', 0x02, 0, 0);
    step(10, 'k', K_LEFT, 0, 0);
    step(10, 'k', K_BACK, 0, 0);
    step(10, 'k', 0x15, 0, 0);              /* X11111Y1 */
    step(10, 'k', K_RETURN, 0, 0);
    /* EMPTY.DAT */
    step(600, 'k', K_ESC, 0, 0);
    go_right(400, 6);
    with_control(20, 0x17);                 /* ^I */
    click_at(200, left + 24, top + (high ? 91 : 47));
    step(20, 'k', K_RETURN, 0, 0);
    step(100, 'k', K_ESC, 0, 0);
    go_right(400, 5);
    step(20, 'k', K_RETURN, 0, 0);          /* CHILD.PRG */
    ok = desktop(a, command) && same_text(command, "A:\\CHILD.PRG");
    ok &= Fattrib("A:\\X11111Y1", 0, 0) == 0x10 && Ddelete("A:\\X11111Y1") == 0;
    ok &= Fattrib("A:\\EMPTY.DAT", 0, 0) == 0x21 && Fattrib("A:\\EMPTY.DAT", 1, 0x20) >= 0;
    return ok;
}

enum { K_DELETE = 0x53, K_D = 0x20, K_W = 0x11 };

/* On a hard disk a file goes to the hidden folder, and is gone when the trash is emptied with
   the right button.  From a floppy it is gone at once, after a question. */
static int in_trash(void)
{
    short high = Getrez() == 2, wide = Getrez() ? 640 : 320, left = (wide - 272) >> 1, top = high ? 137 : 69;
    short dock_x = ((wide - 88) >> 1 & -8) + 64, dock_y = (high ? 400 : 200) - 14;
    static const char mine[] = "C:\\0FIRST.X", there[] = "C:\\TRASH.SYS\\0FIRST.X";
    char command[128];
    long before[4], after[4];
    int ok = Dfree(before, 3) == 0 && make_small(mine);

    n = 0;
    with_control(1200, K_D);                /* the drives, and the third one */
    go_right(200, 2);                       /* from the first one */
    step(20, 'k', K_RETURN, 0, 0);
    go_right(400, 1);
    step(20, 'k', K_DELETE, 0, 0);
    with_control(400, K_W);
    with_control(200, K_W);
    step(200, 'k', K_ESC, 0, 0);
    go_right(400, 4);
    step(20, 'k', K_RETURN, 0, 0);          /* CHILD.PRG */
    ok &= desktop(a, command) && same_text(command, "A:\\CHILD.PRG");
    ok &= size_of(mine) < 0 && size_of(there) == 5 && Fattrib("C:\\TRASH.SYS", 0, 0) == 0x12;

    ok &= make_small("A:\\0FIRST.X");
    n = 0;
    step(1200, 'm', 0, dock_x, dock_y);
    step(10, 'b', 1, 0, 0);
    step(6, 'b', 0, 0, 0);
    click_at(60, dock_x + 20, dock_y - (high ? 24 : 22));               /* Empty Trash */
    click_at(200, left + 27 * 8, top + (high ? 122 : 62));              /* Empty */
    step(300, 'k', K_ESC, 0, 0);
    go_right(400, 2);
    step(20, 'k', K_DELETE, 0, 0);
    click_at(100, left + 27 * 8, top + (high ? 122 : 62));              /* Delete */
    step(500, 'k', K_ESC, 0, 0);
    go_right(400, 4);
    step(20, 'k', K_RETURN, 0, 0);
    ok &= desktop(a, command) && same_text(command, "A:\\CHILD.PRG");
    ok &= size_of("A:\\0FIRST.X") < 0 && size_of(there) < 0 && Fattrib("C:\\TRASH.SYS", 0, 0) == -33;
    return ok && Dfree(after, 3) == 0 && after[0] == before[0];
}

/* void test_launch(void): called in user mode. */
void test_launch(void)
{
    int next, keeps, resource, start, all, drag, manage, trash;

    first = (u32 *)Malloc(96000L);
    a = (struct act *)Malloc(72L * sizeof *a);
    Supexec(hook);
    all = first && whole_way();
    drag = first && dragged();
    manage = first && managed();
    trash = first && in_trash();
    next = next_program();
    aes(10);
    keeps = kept();
    resource = in_memory();
    aes(19);
    shel_write(0, 0, 0, 0);
    start = started();
    Supexec(unhook);
    Dsetpath("\\");
    if (first)
        Mfree(first);
    Mfree(a);
    check("shel_write _read", next);
    check("shel_put _get", keeps);
    check("rsrc_rcfix", resource);
    check("loading, with progress", watched());
    check("the desktop", all);
    check("the desktop, dragging", drag);
    check("the desktop, names and information", manage);
    check("the desktop, trash", trash);
    check("the shell starts it", start);
}
