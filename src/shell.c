/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS - the shell: what runs after what.
 *
 * At boot the programs of the AUTO folder, then the accessories, then the desktop.  The
 * desktop is a program like any other, only that it comes from the ROM.  When something is
 * to be started it says so with shel_write and ends, so its memory is free, too.  Before
 * that it hands its windows to shel_put, and finds them there when it comes back.  They are
 * text, and the settings file has them, too, so they are there again after a restart.
 */
#include "boot.h"
#include "../test/trap.h"
#include "../programs/page.h"
#include "../programs/objects.h"
#include "../programs/settings.h"
#include "aes.h"

extern const u16 rom_program[];             /* the desktop */

struct dta {
    char system[21];
    u8 attributes;
    u16 time, date, length[2];
    char name[14];
};

/* What runs next */
static struct { u16 go, gem; char command[128], tail[128]; } next;

/* What the desktop wants to find again.  The memory belongs to the ROM.  Behind it is the
   folder of the clipboard. */
enum { KEPT = SHELL_KEPT, SCRAP = 128 };
static char *kept;

extern const struct page *run;              /* the program GEMDOS works for */

/* ------------------------------------------------------------------- calls --- */

/* short shel_read(...): what was started last, and with what */
short shel_read(char *command, char *tail)
{
    for (u16 i = 0; i < 128; i++) {
        command[i] = next.command[i];
        tail[i] = next.tail[i];
    }
    return 1;
}

/* short shel_write(...): start a program when this one has ended; 0 for the desktop.  `tail`
   begins with its length, as for Pexec. */
short shel_write(short go, short gem, const char *command, const char *tail)
{
    if (go != 0 && go != 1)
        return 0;                           /* 2 and more came with other systems */
    next.go = go;
    next.gem = gem;
    for (u16 i = 0; i < 127; i++) {
        next.command[i] = go ? command[i] : 0;
        if (!next.command[i])
            break;
    }
    for (u16 i = 0; i < 128; i++)
        next.tail[i] = go && tail && (!i || i <= (u8)tail[0]) ? tail[i] : 0;
    return 1;
}

/* void shell_init(void): before any program, so that this is not in the middle of what they get */
void shell_init(void)
{
    kept = (char *)Malloc((long)KEPT + SCRAP);
    for (u16 i = 0; kept && i < KEPT + SCRAP; i++)
        kept[i] = 0;
}

/* short shel_get(...): n bytes of what shel_put has kept; -1 for its size */
short shel_get(char *to, u16 n)
{
    if (n == 0xFFFF)
        return KEPT;
    if (!kept || n > KEPT)
        return 0;
    for (u16 i = 0; i < n; i++)
        to[i] = kept[i];
    return 1;
}

/* short shel_put(...): keep n bytes until the machine is switched off. */
short shel_put(const char *from, u16 n)
{
    if (!kept || n > KEPT)
        return 0;
    for (u16 i = 0; i < n; i++)
        kept[i] = from[i];
    return 1;
}

/* char *shell_kept(void): what shel_put has kept, SHELL_KEPT bytes, or 0.  Text that begins
   with [ goes into the settings file, and is back after a restart. */
char *shell_kept(void)
{
    return kept;
}

/* After `name` in the environment of the program that asks, or 0 */
static const char *in_environment(const char *name)
{
    const char *e = run ? run->environment : 0;

    while (e && *e) {
        const char *a = e, *b = name;

        while (*b && *a == *b) {
            a++;
            b++;
        }
        if (!*b)
            return a;
        while (*e++)
            ;
    }
    return 0;
}

/* short shel_envrn(...): where the value of `name` is ("PATH=", with its =), or 0 */
short shel_envrn(const char **value, const char *name)
{
    *value = in_environment(name);
    return 1;
}

static int is_there(const char *name)
{
    long file = Fopen(name, 0);

    if (file < 0)
        return 0;
    Fclose(file);
    return 1;
}

/* short shel_find(...): look for a file here, then in the folders of PATH (between ; or ,),
   then on the drive the system started from.  -> 1, and `name` is where it is, in at least
   128 bytes; or 0, and `name` is as it was. */
short shel_find(char *name)
{
    const char *path = in_environment("PATH=");
    char full[128];
    short length = 0;
    int first = 1;

    if (is_there(name))
        return 1;
    while (name[length])
        if (name[length] == ':' || name[length++] == '\\')
            return 0;                       /* it says where it is, and is not */
    for (;;) {
        short n = 0;

        if (path && *path) {
            while (*path && *path != ';' && *path != ',' && n < 110)
                full[n++] = *path++;
            while (*path && *path != ';' && *path != ',')
                path++;
            if (*path)
                path++;
            if (!n)
                continue;
        } else if (first) {
            first = 0;
            full[n++] = 'A' + *(volatile u16 *)0x446;
            full[n++] = ':';
        } else {
            return 0;
        }
        if (full[n - 1] != '\\')
            full[n++] = '\\';
        if (n + length > 127)
            continue;
        for (short i = 0; i <= length; i++)
            full[n + i] = name[i];
        if (is_there(full)) {
            for (short i = 0; i <= n + length; i++)
                name[i] = full[i];
            return 1;
        }
    }
}

/* short scrp_write(...): programs agree on a folder for what is cut and copied. */
short scrp_write(const char *path)
{
    u16 i = 0;

    if (!kept)
        return 0;
    for (; i < SCRAP - 1 && path[i]; i++)
        kept[KEPT + i] = path[i];
    kept[KEPT + i] = 0;
    return 1;
}

/* short scrp_read(...): that folder, in at least 128 bytes.  -> 0 if nobody has named one */
short scrp_read(char *path)
{
    u16 i = 0;

    if (!kept)
        return path[0] = 0;
    do
        path[i] = kept[KEPT + i];
    while (path[i++]);
    return path[0] != 0;
}

/* -------------------------------------------------------------------- boot --- */

static void number(u16 n)
{
    char s[8], *p = s + 7;

    *p = 0;
    do
        *--p = '0' + n % 10;
    while (n /= 10);
    Cconws(p);
}

static void copy_name(char *to, const char *from)
{
    while ((*to++ = *from++))
        ;
}

/* A line of its own for a file that is being loaded: what it prints comes below. */
static void announce(const char *what, const char *name)
{
    Cconws("\033q\033v\r\033p");
    Cconws(what);
    Cconws("\033q ");
    Cconws(name);
    Cconws("\r\n");
}

/* Why a file could not be loaded */
static void complain(long error)
{
    Cconws(error == -39 ? "  Not enough memory" : error == -66 ? "  Not a program, or damaged"
                                                                : "  It could not be loaded");
    Cconws(" (-");
    number(-error);
    Cconws(").\r\n");
}

/* Every program in the AUTO folder of the current drive, in the order of the folder, as TOS
   does.  -> how many there were */
static u16 run_auto(void)
{
    static struct dta found;
    static char path[24];
    u16 n = 0;

    Fsetdta(&found);
    for (long r = Fsfirst("\\AUTO\\*.PRG", 7); r == 0; r = Fsnext(), n++) {
        long result;

        announce(" AUTO ", found.name);
        copy_name(path, "\\AUTO\\");
        copy_name(path + 6, found.name);
        result = Pexec(0, path, "", 0L);
        Fsetdta(&found);
        if (result < 0) {
            complain(result);
        } else if (result) {
            Cconws("\r  It ended with ");
            Cconws((short)result == -32 ? "Control-C.\r\n" : "an error.\r\n");
        }
    }
    return n;
}

/*
 * long accessory(...): load an accessory and start it.  It keeps its base page, text, data
 * and bss, and half a kilobyte for those that do not bring a stack; the rest of memory stays
 * free.   -> its number in the AES, or an error
 */
long accessory(const char *path)
{
    struct page *page = (struct page *)Pexec(3, path, "", 0L);
    u8 *room;
    long size, number;

    if ((long)page < 0)
        return (long)page;
    size = 256 + page->text_size + page->data_size + page->bss_size + 512;
    size = (size + 3) & ~3;
    Mshrink(page, size);
    page->high = (char *)page + size;
    room = (u8 *)Malloc((long)AES_ROOM);
    number = -39;
    if (room) {
        accessory_page(page, room);
        number = aes_start(page, room);
        if (number >= 0)
            return number;
        number = -39;
        Mfree(room);
    }
    Mfree(page->environment);
    Mfree(page);
    return number;
}

/* Every accessory in the root folder.  Each one runs until it waits for something, so what it
   prints is below its name, and the first menu has it.  -> how many there were */
static u16 load_accessories(void)
{
    static struct dta found;
    static char path[20];
    u16 n = 0;

    Fsetdta(&found);
    for (long r = Fsfirst("\\*.ACC", 7); r == 0; r = Fsnext(), n++) {
        long result;

        announce(" ACC  ", found.name);
        copy_name(path, "\\");
        copy_name(path + 1, found.name);
        result = accessory(path);
        Fsetdta(&found);
        if (result < 0) {
            complain(result);
        } else {
            const char *name;

            aes_turn();
            Cconws("\033q\033v");
            name = aes_named(result, -1);
            if (name) {
                while (*name == ' ')
                    name++;
                Cconws("  In the N menu: ");
                Cconws(name);
                Cconws("\r\n");
            }
        }
    }
    return n;
}

/* Wait, in 5 ms, or until a key is pressed. */
static void pause(u16 time)
{
    u32 until = REG32(0x4BA) + time;

    while (REG32(0x4BA) < until && !Cconis())
        ;
    while (Cconis())
        Cnecin();
}

/* ----------------------------------------------------------------- loading --- */

enum { WIDE = 248, BAR_W = 224 };
static short box_x, box_y;

/* How far it is: the bar only grows. */
static void progress(u32 done, u32 total)
{
    static short was;
    short line = line_height(), bar_y = box_y + 2 * line + 8, w, n = 0;
    char s[5];
    u16 percent;

    while (total >= 0x10000) {
        total >>= 1;
        done >>= 1;
    }
    if (!done)
        was = 0;
    if (!total)
        total = done = 1;
    w = divide((u32)(u16)done * BAR_W, total);
    percent = divide((u32)(u16)done * 100, total);
    set_clip(0, 0, 640, 400);
    aes_rect(box_x + 12 + was, bar_y + 1, w - was, line + 2, accent_pen(), SOLID, REPLACE);
    was = w;
    s[n++] = percent >= 100 ? '1' : ' ';
    s[n++] = percent >= 100 ? '0' : percent >= 10 ? '0' + percent / 10 : ' ';
    s[n++] = '0' + percent % 10;
    s[n++] = '%';
    aes_rect(box_x + WIDE - 12 - 32, box_y + line, 32, line, 0, SOLID, REPLACE);
    draw_letters(box_x + WIDE - 12 - 32, box_y + line, s, n, 1, OVER);
}

/* The box that stays until the program runs */
static void show_loading(const char *name)
{
    short line = line_height(), h = 4 * line + 12, high = REG8(0x44C) == 2 ? 400 : 200, wide = REG8(0x44C) ? 640 : 320;

    box_x = ((wide - WIDE) >> 1) & -8;
    box_y = (high - h) >> 1;
    set_clip(0, 0, 640, 400);
    aes_rect(box_x - 3, box_y - 3, WIDE + 6, h + 6, 1, SOLID, REPLACE);
    aes_rect(box_x - 2, box_y - 2, WIDE + 4, h + 4, 0, SOLID, REPLACE);
    aes_rect(box_x, box_y, WIDE, h, 1, SOLID, REPLACE);
    aes_rect(box_x + 1, box_y + 1, WIDE - 2, h - 2, 0, SOLID, REPLACE);
    draw_letters(box_x + 12, box_y + line, "Loading", 7, 1, OVER);
    draw_letters(box_x + 12 + 64, box_y + line, name, text_length(name), 1, OVER);
    aes_rect(box_x + 11, box_y + 2 * line + 8, BAR_W + 2, line + 4, 1, SOLID, REPLACE);
    aes_rect(box_x + 12, box_y + 2 * line + 9, BAR_W, line + 2, 0, SOLID, REPLACE);
    progress(0, 1);
}

/* Why it could not be started */
static void explain(const char *name, long error)
{
    char text[100];
    const char *why = error == -39 ? "|There is not enough memory." : error == -66 ? "|This is not a program,|or it is damaged."
                    : error == -33 || error == -34 ? "|It was not found." : "|It could not be read.";
    short n = 0;

    for (const char *s = "[1]["; *s;)
        text[n++] = *s++;
    while (*name)
        text[n++] = *name++;
    while (*why)
        text[n++] = *why++;
    for (const char *s = "][ OK ]"; *s;)
        text[n++] = *s++;
    text[n] = 0;
    aes_say(text);
}

/* void shell_start(void): the program that shel_write has named.  It runs in its own folder. */
void shell_start(void)
{
    static char folder[128];
    const char *name = next.command;
    u8 rez = REG8(0x44C);
    long page;
    short n = 0, gem = next.gem;

    next.go = 0;
    for (short i = 0; next.command[i]; i++)
        if (next.command[i] == '\\' || next.command[i] == ':')
            name = next.command + i + 1;
    if (next.command[1] == ':')
        Dsetdrv((next.command[0] & 0x5F) - 'A');
    for (const char *s = next.command + (next.command[1] == ':' ? 2 : 0); s < name; s++)
        folder[n++] = *s;
    folder[n > 1 ? n - 1 : n] = 0;
    if (n)
        Dsetpath(folder);

    aes_draws();
    wind_blank(name);
    show_loading(name);
    load_watch = progress;
    page = Pexec(3, next.command, next.tail, 0L);
    load_watch = 0;
    if (page < 0) {
        wind_blank("");
        explain(name, page);
        return;
    }
    if (gem)
        wind_blank(name);
    else
        Cconws("\033E\033q\033v\033e");
    aes_used = 0;
    Pexec(6, 0L, page, 0L);
    if (!aes_used && !next.go) {            /* what it has printed can still be read */
        Cconws("\033q\033v\r\nPress a key.");
        while (Cconis())
            Cnecin();
        Cnecin();
    }
    Cconws("\033f");
    if (REG8(0x44C) != rez && rez != 2)
        Setscreen(-1L, -1L, rez);
    set_palette();
}

/* The resolution of the System Settings, on a color monitor */
static void set_resolution(void)
{
    u8 want = settings.value[S_REZ];

    if (REG8(0x44C) != 2 && REG8(0x44C) != want)
        Setscreen(-1L, -1L, want);
    set_palette();
}

/* void shell(void): never comes back. */
void shell(void)
{
    u32 start = REG32(0x4BA);

    floppy_init();
    if (!(REG8(REG32(0xE00024)) & 8))       /* Alternate held: leave hard disks alone */
        hard_init();
    while (REG32(0x4BA) < start + 300)      /* leave the RAM result up a moment */
        ;
    set_palette();
    console_init();
    shell_init();
    if (REG32(0x4C2) & 4) {                 /* start from drive C */
        *(volatile u16 *)0x446 = 2;
        Dsetdrv(2);
    }
    if (REG8(REG32(0xE00024)) & 4) {        /* Control held: nothing but the ROM */
        Cconws("Control is held: AUTO programs and\r\naccessories are left out.\r\n");
        settings_apply();
        pause(400);
    } else {
        settings_load();
        settings_apply();
        set_resolution();
        if ((settings.value[S_AUTO] ? run_auto() : 0) + (settings.value[S_ACCESSORIES] ? load_accessories() : 0))
            pause(300);                     /* long enough to read the end of it */
        if (settings.start[0]) {
            const char *s = settings.start;

            while (*s)
                s++;
            shel_write(1, s[-1] != 'S' && s[-2] != 'T', settings.start, 0);     /* .TOS, .TTP */
        }
    }
    Cconws("\033f");
    while (next.go)
        shell_start();
    for (;;) {
        long page;

        set_resolution();
        page = load_image(rom_program, 0, 0);

        if (page < 0) {
            Cconws("\033ENot enough memory for the desktop.");
            for (;;)
                ;
        }
        desktop_runs = 1;
        Pexec(6, 0L, page, 0L);
        desktop_runs = 0;
        while (next.go)                     /* a program may name another one */
            shell_start();
    }
}
