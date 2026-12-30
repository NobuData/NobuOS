/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * What the user has chosen in the System Settings.  The cookie "NOBU" has the address, and
 * programs may look, but not write.  New values come at the end, so old programs still work.
 */
#ifndef SETTINGS_H
#define SETTINGS_H

#define SETTINGS_COOKIE 0x4E4F4255L         /* NOBU */
#define SETTINGS_CHANGED 0x4E4F             /* a message for the desktop: look again */

enum setting {
    S_PEN,                                  /* the background, for low, medium and high */
    S_PATTERN = S_PEN + 3,
    S_SORT = S_PATTERN + 3, S_ASK,
    S_HOVER,
    S_SPEED, S_ACCELERATION, S_DOUBLE, S_LEFT_HAND,
    S_DELAY, S_REPEAT, S_CLICK,
    S_REZ, S_60HZ, S_INVERSE,
    S_VOLUME, S_BELL,
    S_12H,
    S_STEP, S_VERIFY,
    S_AUTO, S_ACCESSORIES,
    S_COUNT
};

struct settings {
    unsigned short size;                    /* of this structure */
    unsigned char value[32];                /* see enum setting */
    unsigned short colors[16], medium[4];   /* $RGB with four bits for each, as the hardware counts them */
    char start[64];                         /* a program, or "" */
};

#endif
