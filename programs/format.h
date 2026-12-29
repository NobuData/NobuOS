/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * Formatting floppy disks, without anything on the screen: the desktop and the tests give it
 * functions to ask and to show how far it is.
 *
 * The disks are the ones that every Atari and every PC can read: 80 tracks with nine sectors,
 * on one side or on two.  Clusters with a bad sector are left out, so nothing is ever stored
 * there.  Boot sector, FATs and root folder come last: until then it is no disk with files.
 */
#ifndef FORMAT_H
#define FORMAT_H

enum { FORMAT_CANCELLED = -2000, FORMAT_USELESS, FORMAT_MEMORY };       /* errors */
enum { FORMAT_TRACKS = 80, FORMAT_SECTORS = 9, FORMAT_FAT = 5, FORMAT_FILES = 18 };  /* FILES: the first sector for them */

struct formatting {
    /* What the caller fills in */
    short drive, sides;
    short (*ask)(struct formatting *f, long error);         /* 1 = try again */
    short (*show)(struct formatting *f, short track);       /* 1 = cancel */
    /* What it can read afterwards */
    unsigned short bad;                     /* clusters that are left out */
    short written;                          /* what was on the disk is gone */
};

/* Never use that sector: its cluster gets $FF7 in both FATs.  0, or it cannot be done without */
static long format_leave_out(struct formatting *f, unsigned char *disk, unsigned short sector)
{
    unsigned short cluster, at;

    if (sector < FORMAT_FILES)
        return FORMAT_USELESS;
    cluster = ((sector - FORMAT_FILES) >> 1) + 2;
    at = 512 + cluster + (cluster >> 1);
    if (cluster & 1 ? disk[at + 1] : disk[at])
        return 0;                           /* its other sector was bad, too */
    f->bad++;
    for (short i = 0; i < 2; i++, at += FORMAT_FAT * 512) {
        if (cluster & 1) {
            disk[at] |= 0x70;
            disk[at + 1] = 0xFF;
        } else {
            disk[at] = 0xF7;
            disk[at + 1] |= 0x0F;
        }
    }
    return 0;
}

/* Everything on the disk is lost.  0 or an error */
static long format_disk(struct formatting *f)
{
    unsigned char *track_buffer = (unsigned char *)Malloc(8192L + FORMAT_FILES * 512L), *disk = track_buffer + 8192;
    long r = 0;

    if (!track_buffer)
        return FORMAT_MEMORY;
    f->bad = f->written = 0;
    for (unsigned short i = 0; i < FORMAT_FILES * 512 / 4; i++)
        ((unsigned long *)disk)[i] = 0;
    for (short track = 0; track < FORMAT_TRACKS && !r; track++)
        for (short side = 0; side < f->sides && !r; side++) {
            const unsigned short *bad = (const unsigned short *)track_buffer;

            while ((r = Flopfmt(track_buffer, 0L, f->drive, FORMAT_SECTORS, track, side, 1, 0xE5E5)) && r != -16)
                if (f->ask(f, r) != 1)
                    break;
            f->written |= !r || r == -16;
            if (r == -16)
                for (r = 0; *bad && !r; bad++)
                    r = format_leave_out(f, disk, (unsigned short)((track << (f->sides >> 1)) + side) * FORMAT_SECTORS + *bad - 1);
            /* between the sides there is time for it: the head stays where it is */
            if (!side && !r && f->show(f, track))
                r = FORMAT_CANCELLED;
        }
    if (!r) {
        for (short i = 0; i < 8; i++)       /* PCs want to see a jump, and the end */
            disk[i] = "\xEB\x3C\x90NOBU "[i];
        disk[510] = 0x55;
        disk[511] = 0xAA;
        Protobt(disk, 0x1000000L, f->sides == 2 ? 3 : 2, 0);
        for (unsigned short at = 512; at <= 512 + FORMAT_FAT * 512; at += FORMAT_FAT * 512) {
            disk[at] = disk[0x15];
            disk[at + 1] = disk[at + 2] = 0xFF;
        }
        for (short i = 0; i < 2 && !r; i++)
            while ((r = Flopwr(disk + (i ? FORMAT_SECTORS * 512 : 0), f->drive, 1, f->sides == 1 ? i : 0, f->sides == 1 ? 0 : i, FORMAT_SECTORS)))
                if (f->ask(f, r) != 1)
                    break;
    }
    Mfree(track_buffer);
    return r;
}

#endif
