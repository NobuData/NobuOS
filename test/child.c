/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - the program that test/programs.c starts.  The command line is
 * one letter for what to do and the address of a record to answer in.
 */
#include "trap.h"
#include "child.h"
#include "../programs/vdi.h"
#include "../programs/aes.h"

static const char *const words[] = { "relocated", "pointers" };     /* need fixing up */
static long nothing[400];
static struct answer *to;


static long quit_inside(void)
{
    Pterm(31);
    return 0;
}

static long read_sr(void)
{
    unsigned short sr;

    __asm__("move.w sr,%0" : "=d"(sr));
    return sr;
}

/* Do what the command line says, and answer in the record it points to. */
long main(const struct page *page)
{
    const char *s = page->command + 2;
    unsigned long at = 0;
    long clear = 0;

    for (short i = 0; i < 8; i++, s++)
        at = at << 4 | (*s <= '9' ? *s - '0' : *s - 'A' + 10);
    to = (struct answer *)at;
    to->runs++;

    switch (page->command[1]) {
    case 'i':                               /* describe yourself */
        for (short i = 0; i < 400; i++)
            clear |= nothing[i];
        to->clear = !clear;
        to->fixed_up = words[0][0] == 'r' && words[1][8 - 1] == 's' && words[1][0] == 'p';
        to->page = (long)page;
        to->parent = (long)page->parent;
        to->length = page->command[0];
        to->environment = (long)page->environment;
        to->user_mode = Super(1L) == 0;
        to->layout = page->low == (char *)page && page->text == (char *)page + 256 &&
                     page->data == page->text + page->text_size &&
                     page->bss == page->data + page->data_size &&
                     page->dta == page->command;
        return 7;
    case 'm':                               /* leave memory behind */
        for (short i = 0; i < 20; i++)
            to->block = Malloc(1000L + i);
        return 1;
    case 's':                               /* end in supervisor mode, own stack */
        Super(0L);
        Pterm(30);
        break;                              /* never gets here */
    case 'b': {                             /* another program in front: no menu bar */
        short *screen = (short *)Logbase();

        aes(10);
        aes_in[0] = aes_global[2];              /* a whole pipe to itself, and back */
        aes_in[1] = 256;
        aes_from[0] = nothing;
        aes(12);
        aes(11);
        aes_in[0] = -1;
        to->block = aes(30) == -1;
        graf_mouse(256);
        for (short i = Getrez() == 2 ? 759 : 879; i >= 0; i--)  /* it draws where the bar was */
            screen[i] = 0x55AA;
        graf_mouse(257);
        return 12;
    }
    case 'x':                               /* end inside Supexec */
        Supexec(quit_inside);
        break;                              /* never gets here */
    case '0':
        Pterm0();
        break;                              /* never gets here */
    case 'n':                               /* a negative result */
        Pterm(-5);
        break;                              /* never gets here */
    case 'r':                               /* stay, with 4 KB */
        to->block = Malloc(2000L);
        to->page = (long)page;
        Ptermres(4096L, 9);
        break;                              /* never gets here */
    case 'c':                               /* read a key */
        to->block = Cnecin();
        return 2;
    case 'w':                               /* read a key, Control-C included */
        to->block = Crawcin();
        return 3;
    case 'p': {                             /* start another: 'm' */
        long child;
        char command[16];

        for (short i = 0; i < 12; i++)
            command[i] = page->command[i];
        command[1] = 'm';
        child = to->load(to->image, command, 0L);
        to->result = Pexec(6, 0L, child, 0L);
        to->parent = (long)page;
        return 4;
    }
    case 'd':                               /* leave workstations open */
        to->block = open_vdi(100);
        to->result = open_vdi(100);
        return 6;
    case 'h':                               /* leave a mouse vector pointing here */
        open_vdi(100);
        contrl[7] = (long)read_sr >> 16;
        contrl[8] = (long)read_sr;
        vdi(126, 0, 0);
        vdi(118, 0, 0);
        to->block = contrl[9];
        to->block = to->block << 16 | (unsigned short)contrl[10];
        vdi1(122, 0);
        return 8;
    case 'f':                               /* forget to close two files */
        Fopen("A:\\EMPTY.DAT", 0);
        to->block = Fopen("A:\\SMALL.TXT", 0);
        return 10;
    case 'k':                               /* write, and forget to close it */
        to->block = Fcreate("A:\\CHILD.OUT", 0);
        return Fwrite(to->block, 26L, "written by another program") != 26;
    case 'e': {                             /* a GEM program that never says it ends */
        short id = aes(10);

        aes_from[0] = "CHILD";
        to->block = id;
        aes_in[0] = 5;
        return id < 0 || aes(13) != id || aes(24) != 1;
    }
    case 'j':                               /* start where the parent is */
        return Fopen("NAME01.DAT", 0) < 6;
    case 'g':                               /* go to another folder */
        return Dsetpath("A:\\FOLDER") != 0 || Fopen("NAME01.DAT", 0) < 6;
    case 'a':                               /* end with a dialog on the screen */
        aes(10);
        aes_in[0] = 0;
        for (short i = 1; i < 9; i++)
            aes_in[i] = 16 * (to->runs & 7) + 16;    /* never the same place */
        aes(51);
        to->block = aes_out[0];
        return 13;
    case 'y':                               /* end with two windows open */
        aes(10);
        for (short i = 0; i < 2; i++) {
            short handle;

            aes_in[0] = 0xFEF;
            aes_set(1, 0, 20, 320, 180, 0);
            aes_in[0] = handle = aes(100);
            aes_set(1, 30 + 60 * i, 40 + 30 * i, 150, 90, 0);
            aes(101);
            to->block = handle;
        }
        aes_in[0] = 1;
        aes(107);
        return 14;
    case 'v':                               /* leave a vector pointing here */
        Setexc(0x102, (long)read_sr);
        Setexc(0x101, (long)read_sr);
        return 5;
    }
    return -1;
}
