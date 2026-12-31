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

/* Show the document, and wait for a key at its end. */
long main(struct page *page)
{
    short columns = Getrez() ? 80 : 40, length = (unsigned char)page->command[0], row = 0, column = 0, file;
    char *name = page->command + 1;
    long n;

    name[length < 126 ? length : 126] = 0;
    while (*name == ' ')
        name++;
    Cconws("\033E\033v\033e");
    file = *name ? Fopen(name, 0) : -1;
    if (file < 0) {
        Cconws(*name ? "This document cannot be read:\r\n" : "Read shows a text.\r\nName a document for it.");
        Cconws(name);
        Cconws("\r\n\nPress a key.");
        Cnecin();
        return 1;
    }
    while ((n = Fread(file, (long)sizeof text, text)) > 0)
        for (short i = 0; i < n; i++) {
            char c = text[i];

            if (c == '\n' || column == columns) {
                column = 0;
                if (++row == 23) {
                    if (c != '\n')
                        Cconws("\r\n");
                    else
                        Cconout(c);
                    row = 0;
                    if (!more()) {
                        Fclose(file);
                        return 0;
                    }
                    if (c == '\n')
                        continue;
                }
            }
            if (c == '\t')
                c = ' ';
            if (c >= ' ')
                column++;
            if (c == 26)                    /* the end, in old texts */
                break;
            Cconout(c);
        }
    Fclose(file);
    Cconws("\r\n\033p The end. Press a key. \033q");
    Cnecin();
    return 0;
}
