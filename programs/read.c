/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * Reads a text: the document that is named on the command line, one screen after the other.
 * On the desktop of NobuOS a document opens with it once it has been named for its kind.
 *
 *   make build/read.prg                 a program for any TOS; it wants a text screen (.TOS)
 */
#include "../test/trap.h"
#include "page.h"

static char text[1024];

/* A key when the screen is full.  -> 0 if the user has read enough */
static int more(void)
{
    short key;

    Cconws("\033p Space: more   Esc: end \033q");
    key = Cnecin() & 0xFF;
    Cconws("\r\033K");
    return key != 27 && key != 'q' && key != 'Q';
}

static short columns, row, column;

/* The next line.  -> 0 if the screen was full and the user has read enough */
static int new_line(void)
{
    Cconws("\r\n");
    column = 0;
    if (++row < 23)
        return 1;
    row = 0;
    return more();
}

/* A word goes to the next line if it does not fit; one longer than a line is cut. */
static int put_word(const char *word, short length)
{
    if (column && column + length > columns && !new_line())
        return 0;
    while (length--) {
        if (column == columns && !new_line())
            return 0;
        Cconout(*word++);
        column++;
    }
    return 1;
}

/* Show the document.  Lines may end as on the Atari or as elsewhere. */
long main(struct page *page)
{
    static char word[80];
    short length = (unsigned char)page->command[0], n_word = 0, file;
    char *name = page->command + 1;
    long n;

    name[length < 126 ? length : 126] = 0;
    while (*name == ' ')
        name++;
    columns = Getrez() ? 80 : 40;
    Cconws("\033E\033w\033e");
    file = *name ? Fopen(name, 0) : -1;
    if (file < 0) {
        Cconws(*name ? "This document cannot be read:\r\n" : "Read shows a text.\r\nName a document for it.");
        Cconws(name);
        Cconws("\r\n");
        return 1;
    }
    while ((n = Fread(file, (long)sizeof text, text)) > 0)
        for (short i = 0; i < n; i++) {
            char c = text[i] == '\t' ? ' ' : text[i];

            if (c > ' ' && n_word < 80) {
                word[n_word++] = c;
                continue;
            }
            if (!put_word(word, n_word))
                goto done;
            n_word = 0;
            if (c > ' ') {                  /* a very long word goes on */
                word[n_word++] = c;
            } else if (c == ' ') {
                if (column && column < columns) {
                    Cconout(c);
                    column++;
                }
            } else if (c == '\n') {
                if (!new_line())
                    goto done;
            } else if (c == 26) {           /* the end, in old texts */
                goto done;
            }
        }
    put_word(word, n_word);
done:
    Fclose(file);
    Cconws("\r\n");
    return 0;
}
