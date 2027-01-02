/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/* NobuOS tests - what a test program and its parent both know. */
#ifndef CHILD_H
#define CHILD_H

#include "../programs/page.h"

struct answer {
    long page, parent, environment, block, result;
    short runs, clear, fixed_up, length, user_mode, layout;
    const void *image;
    long (*load)(const void *image, const char *command, const char *environment);
};

/* Where the program is: on the test disk, or beside a program of the test suite */
#ifndef PROGRAM
#define CHILD "A:\\CHILD.PRG"
#else
#define CHILD "CHILD.PRG"
#endif

/* Starts CHILD.PRG or another file with a letter for what to do; see files.c. */
long run_child(char what, unsigned short mode, const char *path);

#endif
