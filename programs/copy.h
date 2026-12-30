/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * Copying and moving files and folders, without anything on the screen: the desktop and the
 * tests give it functions to ask and to show how far it is.
 *
 * Everything that was chosen goes into a list first, also what is inside folders.  So it is
 * known before anything is written whether it fits and what is there already.  Then as many
 * files are read as memory can hold, and all of them are written: fewer ways for the heads
 * of a drive, and with a single floppy drive the disks change once and not for every file.
 *
 *     copy_begin, copy_list, copy_check, the questions, copy_go, copy_end
 *     copy_begin, copy_list, copy_measure, the question, copy_erase, copy_end
 */
#ifndef COPY_H
#define COPY_H

enum { COPY_RETRY = 1, COPY_SKIP, COPY_CANCEL };                        /* answers */
enum { COPY_FULL = -1000, COPY_LONG, COPY_INSIDE, COPY_MEMORY, COPY_CANCELLED };        /* errors */
/* What became of something */
enum { C_WAITS, C_DONE, C_LEFT, C_SKIPPED };

struct dta { char system[21], attribute; unsigned short time, date; unsigned long size; char name[14]; };

struct entry {
    char name[14], as[14];                  /* where it is, and what it will be called */
    short attribute, there, state, parent;  /* there: the target has one of that name */
    short replace;                          /* then: replace it, or leave it alone */
    unsigned short kids, time, date;
    unsigned long size, old;                /* old: the size of the one that is there */
};

struct copying {
    /* What the caller fills in */
    char from[128], to[128];                /* folders; they end with a backslash */
    short move, fits;                       /* fits: leave out the rest */
    short apart;                            /* names that are taken there get a number, nobody is asked */
    short (*ask)(struct copying *c, const char *name, long error, char drive);
    short (*show)(struct copying *c, const char *name);    /* 1 = cancel */
    /* What it can read */
    long need, room;                        /* in clusters */
    short shift;                            /* a cluster has 1 << shift bytes */
    short names, names_room;                /* new ones in a root folder; room is -1 elsewhere */
    unsigned short files, file, there, left;    /* file: the one it is at; there: files that exist */
    unsigned long bytes, done;              /* each byte counts twice: read, written */
    const char *trouble;                    /* the name that an error is about */
    /* Its own */
    struct entry *list;
    short n;
    short same;                             /* a move on one drive: nothing is copied */
    char *memory, *buffer;
    unsigned long size;                     /* of the buffer */
    long old_critic;
    struct dta dta;
    char path[140], other[140], temp[140];
};

/* The handler for errors of drives while copying: they come back at once, because the
   question here has one more answer.  A disk that has to be changed is still asked for. */
long copy_critic(void);
extern long copy_critic_before;
__asm__("\t.comm copy_critic_before,4\n\t.text\n\t.globl copy_critic\ncopy_critic:\n\t"
        "cmpi.w #-17,4(sp)\n\tbeq 1f\n\tcmpi.w #-14,4(sp)\n\tbeq 1f\n\t"
        "move.w 4(sp),d0\n\text.l d0\n\trts\n1:\tmove.l copy_critic_before,a0\n\tjmp (a0)");

static char *copy_text(char *to, const char *s)
{
    while (*s)
        *to++ = *s++;
    *to = 0;
    return to;
}

static int copy_equal(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

static short copy_length(const char *s)
{
    short n = 0;

    while (s[n])
        n++;
    return n;
}

static unsigned long copy_clusters(const struct copying *c, unsigned long size)
{
    return (size + (1UL << c->shift) - 1) >> c->shift;
}

/* The path of number i, where it is or where it goes; it has been checked that it fits. */
static void copy_path(const struct copying *c, char *to, short i, int target)
{
    short chain[64], n = 0;

    for (; i >= 0 && n < 64; i = c->list[i].parent)
        chain[n++] = i;
    to = copy_text(to, target ? c->to : c->from);
    while (n--) {
        const struct entry *e = &c->list[chain[n]];

        to = copy_text(to, target ? e->as : e->name);
        if (n)
            *to++ = '\\', *to = 0;
    }
}

/* Is there something of that name?  0, or an error; it is in c->dta. */
static long copy_look(struct copying *c, const char *path)
{
    Fsetdta(&c->dta);
    return Fsfirst(path, 0x16);
}

/* 0, or COPY_MEMORY */
static long copy_begin(struct copying *c)
{
    long most = Malloc(-1L) - 16384;        /* alerts and windows may need some */

    c->memory = 0;
    if (most < 8192)
        return COPY_MEMORY;
    c->memory = (char *)Malloc(most);
    c->list = (struct entry *)c->memory;
    c->size = most;
    c->n = 0;
    c->files = c->file = c->there = c->left = 0;
    c->bytes = c->done = c->need = 0;
    c->names = 0;
    c->fits = 0;
    c->trouble = "";
    c->same = c->move && c->from[0] == c->to[0];
    c->old_critic = copy_critic_before = Setexc(0x101, copy_critic);
    return 0;
}

static void copy_end(struct copying *c)
{
    if (!c->memory)
        return;
    Setexc(0x101, c->old_critic);
    Mfree(c->memory);
    c->memory = 0;
}

static struct entry *copy_add(struct copying *c, short parent)
{
    struct entry *e = &c->list[c->n];
    const char *end = (const char *)(e + 2);

    if (end > c->memory + c->size - 4096 || c->n == 32000)
        return 0;
    copy_text(e->name, c->dta.name);
    copy_text(e->as, c->dta.name);
    e->attribute = c->dta.attribute & 0x3F;
    e->time = c->dta.time;
    e->date = c->dta.date;
    e->size = e->attribute & 0x10 ? 0 : c->dta.size;
    e->old = 0;
    e->parent = parent;
    e->kids = 0;
    e->there = e->replace = 0;
    e->state = C_WAITS;
    c->n++;
    return e;
}

/* Everything that is in c->from.  0 or an error */
static __attribute__((unused)) long copy_list_all(struct copying *c)
{
    long r;

    c->trouble = c->from;
    copy_text(copy_text(c->path, c->from), "*.*");
    for (r = copy_look(c, c->path); !r; r = Fsnext())
        if (c->dta.name[0] != '.' && !copy_add(c, -1))
            return COPY_MEMORY;
    return r == -33 || r == -49 ? 0 : r;
}

/* Something that was chosen, by its name in c->from.  0 or an error */
static long copy_list(struct copying *c, const char *name)
{
    struct entry *e;
    long r;

    c->trouble = name;
    copy_text(copy_text(c->path, c->from), name);
    r = copy_look(c, c->path);
    if (r)
        return r;
    if (c->dta.attribute & 0x10) {          /* not into itself */
        short n = copy_length(c->path);

        c->path[n] = '\\';
        c->path[n + 1] = 0;
        for (n = 0; c->path[n] && c->path[n] == c->to[n]; n++)
            ;
        if (!c->path[n])
            return COPY_INSIDE;
    }
    e = copy_add(c, -1);
    return e ? 0 : COPY_MEMORY;
}

/* A name that is taken gets a number: NAME_2.EXT, up to NAM_999.EXT */
static long copy_rename(struct copying *c, struct entry *e)
{
    short stem = 0, dot;

    while (e->name[stem] && e->name[stem] != '.')
        stem++;
    dot = stem;
    for (short n = 2; n < 1000; n++) {
        short digits = n < 10 ? 1 : n < 100 ? 2 : 3, at = stem > 7 - digits ? 7 - digits : stem, k;
        unsigned short left = n;
        long r;

        e->as[at] = '_';
        for (k = digits; k; k--, left /= 10)
            e->as[at + k] = '0' + left % 10;
        copy_text(e->as + at + digits + 1, e->name + dot);
        for (k = 0; k < c->n; k++)          /* nor may it be the name of another one of these */
            if (&c->list[k] != e && (copy_equal(c->list[k].name, e->as) || copy_equal(c->list[k].as, e->as)))
                break;
        if (k < c->n)
            continue;
        copy_text(copy_text(c->path, c->to), e->as);
        r = copy_look(c, c->path);
        if (r == -33)
            return 0;
        if (r)
            return r;
    }
    return -36;
}

/* What is in folder number i comes into the list; `longer`: how much longer paths are there
   where it goes */
static long copy_inside(struct copying *c, short i, short longer)
{
    long r;

    copy_path(c, c->path, i, 0);
    if (copy_length(c->path) + 15 + longer > 126)
        return COPY_LONG;
    copy_text(c->path + copy_length(c->path), "\\*.*");
    for (r = copy_look(c, c->path); !r; r = Fsnext()) {
        if (c->dta.name[0] == '.')
            continue;
        if (!copy_add(c, i))
            return COPY_MEMORY;
        c->list[i].kids++;
    }
    return r == -33 || r == -49 ? 0 : r;
}

/* Instead of copy_check, to know how much it is: `n`, `files` and `bytes`.  0 or an error */
static __attribute__((unused)) long copy_measure(struct copying *c)
{
    for (short i = 0; i < c->n; i++) {
        c->trouble = c->list[i].name;
        if (c->list[i].attribute & 0x10) {
            long r = copy_inside(c, i, 0);

            if (r)
                return r;
        } else {
            c->files++;
            c->bytes += c->list[i].size;
        }
    }
    return 0;
}

/* The rest of the list, and what the target has.  0 or an error; then `need`, `room` and
   the like are known.  First everything on the one drive, then everything on the other. */
static long copy_check(struct copying *c)
{
    unsigned long space[4];
    short longest = copy_length(c->from) > copy_length(c->to) ? copy_length(c->from) : copy_length(c->to), top = c->n;
    long r;

    if (c->apart || copy_equal(c->from, c->to))
        for (short i = 0; i < c->n; i++) {
            c->trouble = c->list[i].name;
            copy_text(copy_text(c->path, c->to), c->trouble);
            r = copy_look(c, c->path);
            if (r == -33)
                continue;
            if (!r)
                r = copy_rename(c, &c->list[i]);
            if (r)
                return r;
        }
    for (short pass = 0; pass < 2; pass++)
        for (short i = 0; i < c->n; i++) {
            struct entry *e = &c->list[i];

            c->trouble = e->name;
            if (pass || c->same) {          /* the target.  Where the folder is new there is nothing. */
                if ((e->parent < 0 || c->list[e->parent].there) && !(pass && c->same)) {
                    copy_path(c, c->path, i, 1);
                    r = copy_look(c, c->path);
                    if (r && r != -33)
                        return r;
                    e->there = !r;
                    e->old = r ? 0 : c->dta.size;
                    if (!r && (c->dta.attribute ^ e->attribute) & 0x10)
                        return -36;         /* a file for a folder, or the other way */
                }
            }
            if (!pass && e->attribute & 0x10 && !(c->same && !e->there)) {
                r = copy_inside(c, i, longest - copy_length(c->from));
                if (r)
                    return r;
            }
        }
    c->trouble = "";
    r = Dfree(space, (c->to[0] & 0x5F) - 'A' + 1);
    if (r)
        return r;
    c->room = space[0];
    c->shift = 0;
    while (space[2] >>= 1)
        c->shift++;
    while (space[3] >>= 1)
        c->shift++;
    for (short i = 0; i < c->n; i++) {
        struct entry *e = &c->list[i];

        if (e->attribute & 0x10) {
            if (!e->there && !c->same)
                c->need += copy_clusters(c, (unsigned long)(e->kids + 2) << 5);
            continue;
        }
        c->files++;
        c->bytes += e->size;
        if (e->there) {
            c->there++;
        } else if (!c->same) {
            c->need += copy_clusters(c, e->size);
        }
    }
    c->names_room = -1;
    if (!c->to[3]) {                        /* the root folder cannot grow */
        const unsigned short *bpb = (const unsigned short *)Getbpb((c->to[0] & 0x5F) - 'A');

        for (short i = 0; i < top; i++)
            c->names += !c->list[i].there;
        if (bpb) {
            unsigned short names = bpb[3];

            for (unsigned short size = bpb[0]; size > 32; size >>= 1)
                names <<= 1;
            copy_text(copy_text(c->path, c->to), "*.*");
            Fsetdta(&c->dta);
            for (r = Fsfirst(c->path, 0x16); !r && names; r = Fsnext())
                names--;
            if (names && Fsfirst(c->path, 8) == 0)
                names--;
            c->names_room = names;
        }
    }
    return 0;
}

/* The next file from number i on that is there already, or -1 */
static short copy_next(const struct copying *c, short i)
{
    for (; i < c->n; i++)
        if (c->list[i].there && !(c->list[i].attribute & 0x10))
            return i;
    return -1;
}

/* The answer was to replace file i, and with `all` those behind it.  They may need more room. */
static void copy_replace(struct copying *c, short i, int all)
{
    for (; i >= 0; i = all ? copy_next(c, i + 1) : -1) {
        struct entry *e = &c->list[i];

        e->replace = 1;
        if (!c->same)
            c->need += copy_clusters(c, e->size) - copy_clusters(c, e->old);
    }
}

static int copy_fits(const struct copying *c)
{
    return c->need <= c->room && (c->names_room < 0 || c->names <= c->names_room);
}

/* Read or write in pieces, so that it can be seen, and cancelled.  0 or an error */
static long copy_pieces(struct copying *c, short handle, char *data, unsigned long n, const char *name, int write)
{
    /* three cylinders of a floppy: with less, it waits for the disk to come round again */
    unsigned long most = (write ? c->to[0] : c->from[0]) < 'C' ? 27648 : 65536;

    while (n) {
        unsigned long part = n < most ? n : most;
        long r = write ? Fwrite(handle, part, data) : Fread(handle, part, data);

        if (r < 0)
            return r;
        if ((unsigned long)r != part)
            return write ? COPY_FULL : -11;
        data += part;
        n -= part;
        c->done += part;
        if (c->show(c, name))
            return COPY_CANCELLED;
    }
    return 0;
}

/* Put a new file where one is, without a moment in which there is neither: c->temp is the
   new one, c->path the place.  0 or an error */
static long copy_swap(struct copying *c)
{
    long r = Fdelete(c->path);

    if (r) {
        Fdelete(c->temp);
        return r;
    }
    return Frename(c->temp, c->path);
}

/* A name in the same folder as c->path that nothing has -> c->temp */
static void copy_temp(struct copying *c)
{
    short n;
    char *to;

    copy_text(c->temp, c->path);
    for (n = copy_length(c->temp); c->temp[n - 1] != '\\'; n--)
        ;
    to = copy_text(c->temp + n, "NOBUOS00.TMP") - 5;
    for (unsigned short i = 0; i < 100; i++) {
        to[-1] = '0' + i / 10;
        to[0] = '0' + i % 10;
        if (copy_look(c, c->temp) == -33)
            break;
    }
}

/* Write file i, whose data is in memory; or all of it if it is too large for that: then the
   data begins with the first part, and `h` is the open file.  0 or an error */
static long copy_write(struct copying *c, short i, char *data, short h, char *side)
{
    struct entry *e = &c->list[i];
    unsigned long left = e->size, part = h ? c->size : left, space[4];
    const char *target = c->path;
    long g, r = 0;

    *side = c->to[0];
    copy_path(c, c->path, i, 1);
    if (e->there && Dfree(space, (c->to[0] & 0x5F) - 'A' + 1) == 0 && space[0] >= copy_clusters(c, e->size)) {
        copy_temp(c);                       /* the old one stays until the new one is complete */
        target = c->temp;
    }
    g = Fcreate(target, 0);
    if (g < 0)
        return g;
    for (;;) {
        r = copy_pieces(c, g, data, part, e->name, 1);
        left -= part;
        if (r || !left)
            break;
        part = left < c->size ? left : c->size;
        *side = c->from[0];
        r = copy_pieces(c, h, data, part, e->name, 0);
        if (r)
            break;
        *side = c->to[0];
    }
    if (!r) {
        unsigned short when[2] = { e->time, e->date };

        Fdatime(when, g, 1);
    }
    if (r) {
        Fclose(g);
        Fdelete(target);
        return r;
    }
    r = Fclose(g);
    if (r)
        Fdelete(target);
    else if (target == c->temp)
        r = copy_swap(c);
    if (!r && e->attribute & 7)
        r = Fattrib(c->path, 1, e->attribute & 0x27);
    return r < 0 ? r : 0;
}

/* Ask what to do.  1 to try again; else number i is skipped, or everything is cancelled. */
static int copy_again(struct copying *c, short i, long error, char side, short *cancelled)
{
    short answer = error == COPY_CANCELLED ? COPY_CANCEL : c->ask(c, c->list[i].name, error, side);

    if (answer == COPY_RETRY)
        return 1;
    c->list[i].state = C_SKIPPED;
    *cancelled = answer != COPY_SKIP;
    return 0;
}

/* Is number i out because its folder is? */
static int copy_above(struct copying *c, short i)
{
    struct entry *e = &c->list[i];
    short above = e->parent < 0 ? C_WAITS : c->list[e->parent].state;

    if (above != C_LEFT && above != C_SKIPPED)
        return 0;
    e->state = above;
    c->left += above == C_LEFT && !(e->attribute & 0x10);
    return 1;
}

/* What stays where it is, because of its folder or the room, is no error.  -> is it out? */
static int copy_out(struct copying *c, short i, unsigned long *room, short *names)
{
    struct entry *e = &c->list[i];
    unsigned long need;

    if (copy_above(c, i))
        return 1;
    if (e->there && !(e->attribute & 0x10) && !e->replace) {
        e->state = C_SKIPPED;
        return 1;
    }
    if (!c->fits || (e->there && e->attribute & 0x10))
        return 0;
    need = copy_clusters(c, e->attribute & 0x10 ? (unsigned long)(e->kids + 2) << 5 : e->size);
    if (e->there) {
        unsigned long old = copy_clusters(c, e->old);

        need = need > old ? need - old : 0;
    }
    if (need > *room || (e->parent < 0 && !e->there && *names == 0)) {
        e->state = C_LEFT;
        c->left += !(e->attribute & 0x10);
        return 1;
    }
    *room -= need;
    if (e->parent < 0 && !e->there && *names > 0)
        --*names;
    return 0;
}

/* A move on one drive: the entries go, the data stays.  0, or COPY_CANCELLED */
static long copy_same(struct copying *c)
{
    unsigned long room = 0;
    short names = -1, cancelled = 0;

    for (short i = 0; i < c->n && !cancelled; i++) {
        struct entry *e = &c->list[i];
        long r;

        if (copy_out(c, i, &room, &names))
            continue;
        do {
            r = 0;
            if (!(e->attribute & 0x10))
                c->file++;
            if (e->there && e->attribute & 0x10)
                break;                      /* both have the folder: what is in it moves */
            copy_path(c, c->path, i, 1);
            copy_path(c, c->other, i, 0);
            if (e->attribute & 1)
                Fattrib(c->other, 1, e->attribute & 0x26);
            if (e->there) {
                copy_temp(c);
                r = Frename(c->path, c->temp);  /* the old one waits beside it */
                if (!r) {
                    r = Frename(c->other, c->path);
                    if (r)
                        Frename(c->temp, c->path);
                    else
                        Fdelete(c->temp);
                }
            } else {
                r = Frename(c->other, c->path);
            }
            if (e->attribute & 1)
                Fattrib(r ? c->other : c->path, 1, e->attribute & 0x27);
            if (!r)
                e->state = C_DONE;
        } while (r && copy_again(c, i, r, c->to[0], &cancelled));
    }
    return cancelled ? COPY_CANCELLED : 0;
}

/* The originals from..to of a move go.  Not one that has no complete copy. */
static void copy_delete(struct copying *c, short from, short to, short *cancelled)
{
    for (short i = from; i < to && !*cancelled; i++) {
        struct entry *e = &c->list[i];
        long r;

        if (e->state != C_DONE || e->attribute & 0x10)
            continue;
        copy_path(c, c->path, i, 0);
        do {
            if (e->attribute & 1)
                Fattrib(c->path, 1, e->attribute & 0x26);
            r = Fdelete(c->path);
        } while (r && copy_again(c, i, r, c->from[0], cancelled));
    }
}

/* Folders whose contents have all been moved go, too, the inner ones first. */
static void copy_folders(struct copying *c)
{
    for (short i = c->n - 1; i >= 0; i--) {
        struct entry *e = &c->list[i];

        if (!(e->attribute & 0x10) || (c->same && !e->there))
            continue;
        if (e->state != C_LEFT && e->state != C_SKIPPED && (c->same || e->state == C_DONE)) {
            copy_path(c, c->path, i, 0);
            if (Ddelete(c->path) == 0)      /* it is not empty: something had to stay */
                continue;
        }
    }
}

/*
 * Do it.  0, or COPY_CANCELLED; what was finished before that stays.  c->left files did not
 * fit.
 */
static long copy_go(struct copying *c)
{
    unsigned long room = c->room, used;
    short names = c->names_room, cancelled = 0, i = 0;
    char side;

    if (c->same) {
        long r = copy_same(c);

        copy_folders(c);
        return r;
    }
    used = ((unsigned long)(c->list + c->n) - (unsigned long)c->memory + 15) & -16;
    c->buffer = c->memory + used;
    c->size = (c->size - used) & -4096;
    while (i < c->n && !cancelled) {
        short first = i, large = 0, end;
        char *at = c->buffer;

        /* Read as much as there is memory for. */
        for (; i < c->n && !cancelled && !large; i++) {
            struct entry *e = &c->list[i];
            unsigned long part = e->size, done = c->done, left = c->size - (unsigned long)(at - c->buffer);
            long h, r;

            if (part > left && at != c->buffer)
                break;                      /* in the next round */
            if (copy_out(c, i, &room, &names)) {
                c->done += part << 1;
                continue;
            }
            if (e->attribute & 0x10)
                continue;
            c->file++;
            copy_path(c, c->path, i, 0);
            do {
                side = c->from[0];
                c->done = done;
                h = r = Fopen(c->path, 0);
                if (h >= 0) {
                    r = copy_pieces(c, h, at, part < c->size ? part : c->size, e->name, 0);
                    if (r || part <= c->size)
                        Fclose(h);
                    else
                        large = h;
                }
            } while (r && copy_again(c, i, r, side, &cancelled));
            if (!r)
                at += (part + 3) & -4;
            else
                c->done = done + (part << 1);
        }
        end = i;

        /* Write it all. */
        at = c->buffer;
        for (short k = first; k < end && !cancelled; k++) {
            struct entry *e = &c->list[k];
            unsigned long done = c->done;
            long r;

            if (e->state != C_WAITS)
                continue;
            if (copy_above(c, k)) {         /* its folder could not be made */
                at += (e->size + 3) & -4;
                c->done = done + e->size;
                continue;
            }
            do {
                c->done = done;
                side = c->to[0];
                if (e->attribute & 0x10) {
                    copy_path(c, c->path, k, 1);
                    r = e->there ? 0 : Dcreate(c->path);
                } else {
                    r = copy_write(c, k, at, large, &side);
                    if (r && large)         /* from the start, and the memory holds a later part */
                        break;
                }
            } while (r && copy_again(c, k, r, side, &cancelled));
            if (r && large && e->state == C_WAITS) {
                Fclose(large);
                large = 0;
                if (copy_again(c, k, r, side, &cancelled)) {
                    c->file--;
                    i = k;                  /* read it again; what it was to take is free */
                    room += copy_clusters(c, e->size);
                    if (names >= 0 && e->parent < 0 && !e->there)
                        names++;
                    c->done = done - c->size;
                    break;
                }
            }
            if (!r)
                e->state = C_DONE;
            if (!(e->attribute & 0x10)) {
                c->done = e->size > c->size ? done - c->size + (e->size << 1) : done + e->size;
                at += (e->size + 3) & -4;
            }
        }
        if (large)
            Fclose(large);
        if (c->move)
            copy_delete(c, first, end, &cancelled);
    }
    if (c->move)
        copy_folders(c);
    return cancelled ? COPY_CANCELLED : 0;
}

/* After copy_begin with move and no `to`, a list and copy_measure: all of it is deleted, what
   is read only, too.  0, or COPY_CANCELLED */
static __attribute__((unused)) long copy_erase(struct copying *c)
{
    short cancelled = 0;

    for (short i = 0; i < c->n; i++)
        c->list[i].state = C_DONE;
    copy_delete(c, 0, c->n, &cancelled);
    copy_folders(c);
    return cancelled ? COPY_CANCELLED : 0;
}

#endif
