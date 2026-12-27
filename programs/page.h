/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/* The base page: what a program finds at the start of its memory. */
#ifndef PAGE_H
#define PAGE_H

struct page {
    char *low, *high, *text;
    long text_size;
    char *data;
    long data_size;
    char *bss;
    long bss_size;
    char *dta;
    struct page *parent;
    long reserved;
    char *environment;
    char more[0x50];
    char command[0x80];
};

#endif
