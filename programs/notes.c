/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * Keep notes in NOTES.TXT: shows them and the files beside them, and adds what is
 * typed.  Every line is on the disk before the next one is asked for.
 *
 *   make build/notes.prg                a program for any TOS
 */
#include "../test/trap.h"
#include "page.h"

static struct dta {
    char system[21];
    unsigned char attributes;
    unsigned short time, date, length[2];
    char name[14];
} dta;
static char text[1024];
static struct { unsigned char room, length; char typed[74]; } line __attribute__((aligned(4)));

/* Print a number below 10 million, right-aligned in 7 columns or as short as it is.
   There is no 32-bit division without libgcc. */
static void number(unsigned long n, short aligned)
{
    static const unsigned long tens[] = { 1000000, 100000, 10000, 1000, 100, 10, 1 };
    short begun = 0;

    for (short i = 0; i < 7; i++) {
        short digit = '0';

        for (; n >= tens[i]; n -= tens[i])
            digit++;
        begun |= digit > '0' || i == 6;
        if (begun)
            Cconout(digit);
        else if (aligned)
            Cconout(' ');
    }
}

/* Print the notes, or the last part of them. */
static void show_notes(void)
{
    short file = Fopen("NOTES.TXT", 0);
    long n;

    if (file < 0) {
        Cconws("There are no notes yet.\r\n");
        return;
    }
    if (Fseek(-600L, file, 2) < 0)
        Fseek(0L, file, 0);
    n = Fread(file, sizeof text - 1L, text);
    Fclose(file);
    text[n > 0 ? n : 0] = 0;
    Cconws(text);
}

static void show_files(void)
{
    Fsetdta(&dta);
    Cconws("\r\nOn this disk\r\n");
    for (short r = Fsfirst("*.*", 0); r == 0; r = Fsnext()) {
        number((unsigned long)dta.length[0] << 16 | dta.length[1], 1);
        Cconws("  ");
        Cconws(dta.name);
        Cconws("\r\n");
    }
}

/* Put the line that was typed at the end of the file. */
static short save(void)
{
    short file = Fopen("NOTES.TXT", 2), n = line.length, result;

    if (file == -33)
        file = Fcreate("NOTES.TXT", 0);
    if (file < 0)
        return file;
    line.typed[n] = '\r';
    line.typed[n + 1] = '\n';
    Fseek(0L, file, 2);
    result = Fwrite(file, n + 2L, line.typed) == n + 2 ? 0 : -1;
    n = Fclose(file);
    return result ? result : n;
}

/* Show the notes and ask for a line, until an empty one ends the program. */
long main(struct page *page)
{
    (void)page;
    for (;;) {
        short result;

        Cconws("\033E\033v\033e\033p Notes \033q\r\n\n");
        show_notes();
        show_files();
        Cconws("\r\nAdd a line, or Return to end:\r\n");
        line.room = 72;
        T_wl(1, 10, &line);
        if (!line.length)
            return 0;
        result = save();
        if (result) {
            Cconws("\r\n\nIt could not be saved: error ");
            if (result < 0)
                Cconws("-");
            number(result < 0 ? -result : result, 0);
            Cconws(".\r\nPress a key.");
            Cnecin();
        }
    }
}
