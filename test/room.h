/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - system memory for the tests, never given to a program: there is little
 * room for their variables below the stack.  Not cleared.
 */
#ifndef ROOM_H
#define ROOM_H

#define TEST_STACK  0x10800UL               /* 2 KB, from here down */
#define TEST_BUFFER 0x10800UL               /* 3 KB */
#define TEST_WINDOWS 0x11400UL              /* 3 KB, for test/frames.c */

#endif
