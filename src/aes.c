/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS - AES: programs, messages and events.
 *
 * A program that waits asks again and again whether something came for it, and lets the
 * others do the same in between.  When nobody has anything to do, the processor stops
 * until the next interrupt.
 *
 * Written from the published AES documentation.
 */
#include "boot.h"
#include "../test/trap.h"
#include "../programs/page.h"
#include "../programs/objects.h"
#include "../programs/settings.h"
#include "aes.h"

enum { PROCESSES = 24, PIPE = 256, NESTED = 4 };

extern const struct page *run;              /* the program GEMDOS works for */
extern const short pointers[8][37];

extern void aes_switch(struct process *from, struct process *to);
extern u32 aes_first_stack(u32 *top, const struct page *page);

static struct process processes[PROCESSES], *now;
static u8 pipes[NESTED][PIPE];              /* for programs; accessories bring their own */
static u16 station;                         /* the AES's own workstation */
u16 aes_used;                               /* has a program called appl_init? */
u16 seen;
struct process *clicker;
u16 double_click;                           /* speed, 0 to 4 */
static struct process *asked;               /* the one the AES asks something for */
static u16 asks;                            /* how deep: a disk error in the file selector */
static u16 alone;                           /* nobody else may run */
static u16 idle;                            /* programs in a row that had nothing to do */

static u32 clock_now_200(void)
{
    return REG32(0x4BA);
}

/* ---------------------------------------------------------------- programs --- */

/* void aes_init(void): nobody is there yet. */
void aes_init(void)
{
    for (u16 i = 0; i < PROCESSES; i++)
        processes[i].page = 0;
    now = 0;
    station = 0;
    double_click = 3;
    seen = idle = 0;
    buttons_in = buttons_out = 0;
    asked = 0;
    asks = alone = 0;
    clicker = 0;
    menu_init();
    forms_forget(0);
    wind_init();
}

static struct process *process_of(const struct page *page)
{
    for (struct process *p = processes; p < processes + PROCESSES; p++)
        if (p->page == page)
            return p;
    return 0;
}

/* short number_of(...): what programs call it, its ap_id */
short number_of(const struct process *p)
{
    short n = 0;

    while (p != &processes[n])
        n++;
    return n;
}

/* struct process *by_number(...): 0 if there is none */
struct process *by_number(short n)
{
    return n >= 0 && n < PROCESSES && processes[n].page ? &processes[n] : 0;
}

/* struct process *front(void): the program whose menu is seen, the last that is no accessory.
   While something is asked it is the one that is asked for. */
struct process *front(void)
{
    struct process *found = 0;

    if (asked)
        return asked;
    for (struct process *p = processes; p < processes + PROCESSES; p++)
        if (p->page && (!found || !p->accessory))
            found = p;
    return found;
}

/* int may_run(...): will it get a turn?  Not if it waits for a program that it has started. */
int may_run(const struct process *p)
{
    return p->page && (p->accessory || p == front());
}

/* The one that gets the keys */
static struct process *focus(void)
{
    struct process *p = asked;

    if (!p)
        p = wind_holder();
    if (!p)
        p = wind_front();
    return p ? p : front();
}

/* Whose click is it, if the button goes down at this place?  `nobody` for the AES itself */
static struct process *owner_of(short x, short y)
{
    struct process *p = asked, *f;

    if (!p)
        p = wind_holder();
    if (p)
        return p;
    f = front();
    if (f && menu_owns(f, y))
        return &nobody;
    p = wind_clicked(x, y);
    return p ? p : f;
}

/* `pipe`: its memory for messages, or 0 for a program, which is no accessory */
static struct process *enter(const struct page *page, u8 *pipe)
{
    struct process *p = process_of(0);
    u16 accessory = pipe != 0;

    for (u16 i = 0; i < NESTED && !pipe; i++) {
        pipe = pipes[i];
        for (struct process *q = processes; q < processes + PROCESSES; q++)
            if (q->page && q->pipe == pipe)
                pipe = 0;
    }
    if (!p || !pipe)
        return 0;
    p->pipe = pipe;
    p->page = page;
    p->accessory = accessory;
    p->menu = 0;
    p->first = p->waiting = 0;
    for (u16 i = 0; i < 8; i++)
        p->name[i] = page->more[0x30 + i] ? page->more[0x30 + i] : ' ';
    return p;
}

static void to_front(void)
{
    seen = buttons;
    clicker = 0;
    buttons_out = buttons_in;
    aes_pointer(pointers[0]);
    aes_show(0);
}

/* short aes_start(...): start a loaded program beside the others; it gets its first turn when
   the one that runs now waits.  `room` is for its messages and its supervisor stack, AES_ROOM
   bytes.  -> its number, or -1 */
short aes_start(const struct page *page, u8 *room)
{
    struct process *p = enter(page, room);

    if (!p)
        return -1;
    p->stack = aes_first_stack((u32 *)(room + AES_ROOM), page);
    return number_of(p);
}

/* The workstation the AES draws with.  It belongs to the ROM. */
static void need_station(void)
{
    extern struct page root_page;
    const struct page *user = run;

    if (station)
        return;
    run = &root_page;
    station = open_station();
    run = user;
}

/* void aes_turn(void): while no program runs, let every accessory go on until it waits. */
void aes_turn(void)
{
    struct process *p;

    if (front() && !front()->accessory)
        return;
    need_station();
    p = enter(run, 0);
    if (!p)
        return;
    now = p;
    aes_yield();
    p->page = 0;
    now = 0;
}

/* short aes_say(...): an alert from the ROM, while no program runs */
short aes_say(const char *text)
{
    struct process *p;
    short answer;

    need_station();
    p = enter(run, 0);
    if (!p)
        return 0;
    now = p;
    to_front();
    answer = form_alert(1, text);
    aes_hide();
    p->page = 0;
    now = 0;
    return answer;
}

/* void aes_draws(void): the ROM is about to draw something itself. */
void aes_draws(void)
{
    need_station();
}

/* void aes_leave(void): an accessory has ended, and its memory is gone.  The next one goes
   on, on its own stack; there is always one, or this one would not have had a turn. */
void aes_leave(void)
{
    static struct process gone;

    for (struct process *p = processes; p < processes + PROCESSES; p++)
        if (p->page && may_run(p)) {
            now = p;
            aes_switch(&gone, p);
        }
}

/* const char *aes_named(...): the names that a program has in the first menu: the first one
   behind place `after`, or 0 */
const char *aes_named(short number, short after)
{
    return menu_name(number, after);
}

/* A program ends, or has called appl_exit. */
void aes_end(const struct page *page)
{
    struct process *p = process_of(page);

    if (!p || !page)
        return;
    p->page = 0;
    menu_forget(number_of(p));
    forms_forget(page);
    if (p == asked) {
        asked = 0;
        asks = alone = 0;
    }
    if (p == now)
        now = 0;
    if (p == clicker)
        clicker = 0;
    if (!p->accessory) {
        if (front() && !front()->accessory) {
            to_front();
            if (front()->menu)              /* it may be another one that is seen */
                menu_draw(front()->menu);
        } else {
            aes_hide();
        }
    }
    wind_forget(p, !p->accessory && front() && !front()->accessory);
    if (p->accessory || (front() && !front()->accessory))
        return;
    /* the last program is gone: accessories close, and wait for the next one */
    for (struct process *q = processes; q < processes + PROCESSES; q++)
        if (q->page)
            wind_forget(q, 0);
    menu_closing();
}

/* void aes_busy(void): something is about to happen: do not stop the processor now. */
void aes_busy(void)
{
    idle = -1;
}

/* Let the others go on.  Comes back when it is this program's turn again. */
void aes_yield(void)
{
    struct process *p = now, *next = now;
    u16 others = 0;

    if (!p || alone) {
        aes_rest();
        return;
    }
    for (struct process *q = processes; q < processes + PROCESSES; q++)
        others += q->page != 0;
    if (++idle >= others) {
        idle = 0;
        aes_rest();
    }
    do {
        if (++next == processes + PROCESSES)
            next = processes;
        /* a program that waits for a program it has started cannot go on */
    } while (next != p && !may_run(next));
    if (next != p) {
        now = next;
        aes_switch(p, next);
    }
}

static short appl_init(short *global)
{
    struct process *p = process_of(run);

    if (!p) {
        need_station();
        aes_used = 1;
        p = enter(run, 0);
        if (!p)
            return -1;
        to_front();
    }
    now = p;
    global[0] = 0x0320;                     /* the AES whose calls these are */
    global[1] = PROCESSES;
    global[2] = number_of(p);
    return global[2];
}

static short appl_find(const char *name)
{
    for (u16 n = 0; n < PROCESSES; n++) {
        u16 i = 0;

        if (!processes[n].page)
            continue;
        while (i < 8 && (name[i] ? name[i] : ' ') == processes[n].name[i] && name[i])
            i++;
        while (i < 8 && !name[i] && processes[n].name[i] == ' ')
            return n;
        if (i == 8)
            return n;
    }
    return -1;
}

/* ---------------------------------------------------------------- messages --- */

/* Take n bytes out of this program's pipe if they are all there. */
static int take(u8 *to, u16 n)
{
    struct process *p = now;

    if (p->waiting < n)
        return 0;
    p->waiting -= n;
    while (n--) {
        *to++ = p->pipe[p->first];
        p->first = (p->first + 1) & (PIPE - 1);
    }
    return 1;
}

static void watch(int wants_clicks);

static short appl_read(short id, u16 n, u8 *to)
{
    if (by_number(id) != now || n > PIPE)
        return 0;
    while (!take(to, n)) {
        if (n == 16 && !now->waiting && wind_message(now, (short *)to))
            return 1;
        watch(0);
        aes_yield();
    }
    return 1;
}

static void append(struct process *p, u16 n, const u8 *from)
{
    for (u16 at = p->first + p->waiting; n--; at++, p->waiting++)
        p->pipe[at & (PIPE - 1)] = *from++;
    idle = 0;
}

/* int post(...): a message from the AES itself; it is lost if the program has not read the
   last ones */
int post(struct process *p, const short message[8])
{
    if (PIPE - p->waiting < 16)
        return 0;
    append(p, 16, (const u8 *)message);
    return 1;
}

/* Waits if the other has not read enough yet.  -> 0 if there is no such program */
static short appl_write(short id, u16 n, const u8 *from)
{
    struct process *p = by_number(id);

    if (!p || n > PIPE)
        return 0;
    while (PIPE - p->waiting < n) {
        if (p == now)
            return 0;                       /* nobody would ever make room */
        aes_yield();
        if (p != by_number(id))
            return 0;
    }
    append(p, n, from);
    return 1;
}

/* ------------------------------------------------------------------ events --- */

/* From the BIOS while a disk has a problem: GEMDOS is in the middle of something */
static u16 key_waits(void)
{
    register long d0 __asm__("d0");

    if (alone)
        return T_ww(13, 1, 2);

    __asm__ volatile("move.w #11,-(sp)\n\ttrap #1\n\taddq.l #2,sp" : "=d"(d0) : : "d1", "d2", "a0", "a1", "a2", "cc", "memory");
    return d0;
}

static u16 key(void)
{
    register long d0 __asm__("d0");

    if (alone) {
        d0 = T_ww(13, 2, 2);
        return (u16)(d0 >> 8 & 0xFF00) | (u8)d0;
    }
    __asm__ volatile("move.w #7,-(sp)\n\ttrap #1\n\taddq.l #2,sp" : "=d"(d0) : : "d1", "d2", "a0", "a1", "a2", "cc", "memory");
    return (u16)(d0 >> 8 & 0xFF00) | (u8)d0;
}

/* u16 shift_keys(void): 1 right, 2 left, 4 Control, 8 Alternate */
u16 shift_keys(void)
{
    extern u8 shifts[2];

    return shifts[0] & 15;
}

/* u16 click_time(void): how long a second click may take, in 5 ms */
u16 click_time(void)
{
    static const u8 patience[] = { 90, 70, 55, 45, 35 };

    return patience[double_click];
}

/*
 * Did the button do what the program waits for?  Clicks are looked at in the order they
 * happened, however late the program asks.  For a double click it takes a moment to be
 * sure that there is no second one.
 */
static int button_ready(struct wait *w)
{
    u16 want = w->clicks & 0xFF, other = w->clicks & 0x100, target = w->state & w->mask;
    u16 at = buttons_out, end = buttons_in, state = seen, count = 0, keep = at;
    u32 limit = 0;

    if (seen ? clicker && clicker != now : now != focus() && at == end)
        return 0;
#define FITS(s) ((((s) & w->mask) == target) != (other != 0))
    w->x = mouse_x[0];
    w->y = mouse_x[1];
    /* it is so already; but a button seen down may have been let go since */
    if (FITS(state) && (at == end || (!target && !other))) {
        w->clicked = 1;
        w->state_then = state;
        return 1;
    }
    for (; at != end; at = NEXT(at)) {
        const volatile struct button_event *e = EVENT_AT(at);
        int before = FITS(state);

        if (count && e->time >= limit)
            break;
        /* it may have come since watch looked, or behind other clicks */
        if (e->state && !state && owner_of(e->x, e->y) != now) {
            end = at;
            break;
        }
        state = e->state;
        keep = NEXT(at);
        if (!FITS(state) || before)
            continue;
        if (!count++) {
            limit = e->time + click_time();
            w->x = e->x;
            w->y = e->y;
        }
        if (count >= want || !target || other)
            goto done;
    }
    if (!count) {
        if (buttons_out != keep) {          /* nothing in it for anybody */
            buttons_out = keep;
            seen = state;
            clicker = now;
        }
        return 0;
    }
    if (at == end && clock_now_200() < limit)
        return 0;                           /* there may be more to come */
done:
    buttons_out = keep;
    seen = state;
    clicker = now;
    w->clicked = count;
    w->state_then = state;
    return 1;
}

static int area_ready(const struct wait *w, u16 i)
{
    short x = mouse_x[0] - w->area[i].x, y = mouse_x[1] - w->area[i].y;
    int inside = x >= 0 && x < w->area[i].w && y >= 0 && y < w->area[i].h;

    return inside != (w->area[i].leave != 0);
}

/* void ask_begin(void): from now on keys and clicks are for this program alone. */
void ask_begin(void)
{
    asked = now;
    asks++;
}

/* void ask_end(void): as it was */
void ask_end(void)
{
    if (asks && !--asks)
        asked = 0;
}

/* int ask_alone(...): may only this program run?  -> 0 if it does not use the AES */
int ask_alone(int on)
{
    if (!now || now->page != run || !station)
        return 0;
    alone = on;
    return 1;
}

/* A program waits: does the mouse want something from the AES in the meantime?  */
static void watch(int wants_clicks)
{
    if (asks || wind_holder())
        return;
    if (!wants_clicks) {
        /* its own clicks before one for somebody else: nobody will read them */
        struct process *whose = seen ? clicker : 0;
        u16 state = seen;

        for (u16 at = buttons_out; at != buttons_in; at = NEXT(at)) {
            const volatile struct button_event *e = EVENT_AT(at);

            if (e->state && !state) {
                whose = owner_of(e->x, e->y);
                if (whose != now) {
                    if (at != buttons_out) {
                        buttons_out = at;
                        seen = 0;
                    }
                    break;
                }
            } else if (whose && whose != now) {
                break;
            }
            state = e->state;
        }
    }
    if (now == front())
        menu_watch(now);
    if (!seen && buttons_out != buttons_in) {
        const volatile struct button_event *e = EVENT_AT(buttons_out);
        u16 state = e->state;
        short x = e->x, y = e->y;

        if (state && owner_of(x, y) == &nobody && !(front() && menu_owns(front(), y))) {
            seen = state;
            clicker = &nobody;
            buttons_out = NEXT(buttons_out);
            if (state & 1)
                wind_click(x, y);
        }
    }
    wind_watch(now);
}

/* u16 wait_for(...): wait until at least one of the things happens.  -> which ones did */
u16 wait_for(struct wait *w)
{
    for (;;) {
        u16 came = 0;

        watch(w->what & BUTTON);
        if (w->what & KEY && now == focus() && key_waits()) {
            w->key = key();
            came |= KEY;
        }
        if (w->what & BUTTON && button_ready(w))
            came |= BUTTON;
        if (w->what & MOUSE1 && area_ready(w, 0))
            came |= MOUSE1;
        if (w->what & MOUSE2 && area_ready(w, 1))
            came |= MOUSE2;
        if (w->what & MESSAGE && (take(w->message, 16) || (!now->waiting && wind_message(now, w->message))))
            came |= MESSAGE;
        if (w->what & TIMER && (long)(clock_now_200() - w->until) >= 0)
            came |= TIMER;
        if (came || !w->what) {
            if (!(came & BUTTON)) {
                w->x = mouse_x[0];
                w->y = mouse_x[1];
                w->state_then = buttons;
                w->clicked = 0;
            }
            idle = 0;
            return came;
        }
        aes_yield();
    }
}

/* -------------------------------------------------------------- recordings --- */

/* What appl_trecord writes and appl_tplay reads: 0 time has passed, in milliseconds;
   1 the buttons are these; 2 the mouse is there, x below and y above; 3 a key, with the
   Shift keys above */
struct record { u16 what; u32 value; };

extern long keyboard_after(u16 *place);
extern void keyboard_play(long key);
extern void mouse_play(short x, short y, short buttons);

/* One more thing that happened, at that time, and before it the time that has passed.
   -> how many there are now */
static short note(struct record *r, short n, short room, u32 *then, u32 when, u16 what, u32 value)
{
    if ((long)(when - *then) > 0 && n < room) {
        r[n].what = 0;
        r[n++].value = (when - *then) * 5;
        *then = when;
    }
    if (n < room) {
        r[n].what = what;
        r[n++].value = value;
    }
    return n;
}

/* Milliseconds as ticks of the 200 Hz clock, at a speed in hundredths */
static u32 at_speed(u32 ms, u16 speed)
{
    u32 high;

    if (ms > 300000)
        ms = 300000;                        /* a minute is long enough to wait */
    __asm__("divu.w #5,%0" : "+d"(ms) : : "cc");
    ms = (u16)ms;
    __asm__("mulu.w #100,%0" : "+d"(ms) : : "cc");
    /* no 32-bit division without libgcc: the upper word first, then what is left with the lower */
    high = ms >> 16;
    __asm__("divu.w %1,%0" : "+d"(high) : "d"(speed) : "cc");
    ms = (high & 0xFFFF0000) | (u16)ms;
    __asm__("divu.w %1,%0" : "+d"(ms) : "d"(speed) : "cc");
    return (high & 0xFFFF) << 16 | (u16)ms;
}

/*
 * Writing down and playing happen in the vertical blank, not in the turn of the program
 * that asked: while a menu is open or a window is dragged no program has a turn, and
 * that is just when the mouse has to be watched, or moved.
 */
u16 aes_tape;                               /* 1: writing down, 2: playing; irq.s looks at it */
static struct {
    struct record *r;                       /* the next one */
    short n, room;                          /* written down, or left to play */
    u32 then;                               /* when the last thing happened, or the next one is due */
    u32 moved;
    u16 speed, keys, clicks;
    short x, y;
} tape;

/* void aes_tick(void): every vertical blank while something is written down or played */
void aes_tick(void)
{
    u32 key;

    if (aes_tape == 1) {
        struct record *r = tape.r;
        short n = tape.n, room = tape.room;

        while (tape.clicks != buttons_in && n < room) {
            const volatile struct button_event *e = EVENT_AT(tape.clicks);

            if (e->x != tape.x || e->y != tape.y) {
                tape.x = e->x;
                tape.y = e->y;
                n = note(r, n, room, &tape.then, e->time, 2, (u32)(u16)tape.y << 16 | (u16)tape.x);
            }
            n = note(r, n, room, &tape.then, e->time, 1, 0x10000 | e->state);
            tape.clicks = NEXT(tape.clicks);
        }
        while (n < room && (key = keyboard_after(&tape.keys)) != 0)
            n = note(r, n, room, &tape.then, clock_now_200(), 3,
                     (u32)shift_keys() << 16 | (u16)(key >> 8 & 0xFF00) | (u8)key);
        if ((mouse_x[0] != tape.x || mouse_x[1] != tape.y) && clock_now_200() - tape.moved >= 4) {
            tape.x = mouse_x[0];
            tape.y = mouse_x[1];
            tape.moved = clock_now_200();
            n = note(r, n, room, &tape.then, tape.moved, 2, (u32)(u16)tape.y << 16 | (u16)tape.x);
        }
        tape.n = n;
        if (n >= room || (shift_keys() & 3) == 3)
            aes_tape = 0;                   /* full, or both Shift keys say that it is enough */
        return;
    }
    for (; tape.n > 0; tape.n--, tape.r++) {
        const struct record *r = tape.r;

        switch (r->what) {
        case 0:                             /* from when the last wait was over, so that nothing adds up */
            if ((long)(clock_now_200() - (tape.then + at_speed(r->value, tape.speed))) < 0)
                return;
            tape.then += at_speed(r->value, tape.speed);
            break;
        case 1:
            mouse_play(mouse_x[0], mouse_x[1], r->value & 3);
            break;
        case 2:
            mouse_play(r->value, r->value >> 16, -1);
            break;
        case 3:
            keyboard_play((r->value & 0xFF00) << 8 | (r->value & 0xFF));
            break;
        }
    }
    aes_tape = 0;
}

/* One at a time: wait until nothing is written down or played.  The program that asked
   waits inside the call until it is over, so its room for the things cannot go away. */
static void tape_free(void)
{
    while (aes_tape)
        aes_yield();
    tape.then = tape.moved = clock_now_200();
}

/*
 * appl_trecord: write down what the user does until there are `room` things.  The other
 * programs go on and get all of it as always; this one waits.  Keys and clicks are
 * written down as they happen, and where the mouse is 50 times a second while it moves.
 * Both Shift keys together end it before the room is full: that is not in GEM, where
 * the only way to end is to fill the room.
 */
static short appl_trecord(struct record *r, short room)
{
    if (room <= 0)
        return 0;
    tape_free();
    tape.r = r;
    tape.n = 0;
    tape.room = room;
    tape.keys = 0xFFFF;
    keyboard_after(&tape.keys);
    tape.clicks = buttons_in;
    tape.x = mouse_x[0];
    tape.y = mouse_x[1];
    aes_tape = 1;
    while (aes_tape)
        aes_yield();
    return tape.n;
}

/*
 * appl_tplay: do what was written down, as if the user did it, `speed` hundredths as
 * fast.  The Shift keys that were written down with a key are not pressed again: the key
 * is what they made of it.
 */
static short appl_tplay(const struct record *r, short n, u16 speed)
{
    if (n <= 0)
        return 1;
    tape_free();
    tape.r = (struct record *)r;
    tape.n = n;
    tape.speed = speed ? speed : 100;
    aes_tape = 2;
    while (aes_tape)
        aes_yield();
    return 1;
}

/* Milliseconds from now on, as a time of the 200 Hz clock */
static u32 after(u16 low, u16 high)
{
    u32 rest;
    u16 above = high / 5;

    rest = (u32)(u16)(high - above * 5) << 16 | low;
    /* no 32-bit division without libgcc: the quotient of this one fits a word */
    __asm__("divu.w #5,%0" : "+d"(rest) : : "cc");
    return clock_now_200() + ((u32)above << 16 | (u16)rest) + ((rest >> 16) != 0);
}

static void set_area(struct wait *w, u16 i, const short *in)
{
    w->area[i].leave = in[0];
    w->area[i].x = in[1];
    w->area[i].y = in[2];
    w->area[i].w = in[3];
    w->area[i].h = in[4];
}

/* ------------------------------------------------------------------- mouse --- */

static short graf_mouse(u16 shape, const short *form)
{
    if (shape < 8)
        aes_pointer(pointers[shape]);
    else if (shape == 255)
        aes_pointer(form);
    else if (shape == 256)
        aes_hide();
    else if (shape == 257)
        aes_show(1);
    else
        return 0;
    return 1;
}

/* ------------------------------------------------------------------- calls --- */

struct aes_block {
    short *control, *global, *in, *out;
    void **from, **to;
};

/* From trap 2: control[0] says which call.  The answers go to out. */
void aes_call(const struct aes_block *b)
{
    short *in = b->in, *out = b->out;
    u16 call = b->control[0];
    struct wait w;

    if (call == 10) {
        out[0] = appl_init(b->global);
        return;
    }
    if (call == 77) {                       /* asked before appl_init, too */
        u16 line = line_height();

        if (!station)
            appl_init(b->global);
        out[0] = station;
        out[1] = 8;
        out[2] = line;
        out[3] = out[4] = line + 3;
        return;
    }
    if (!now || now->page != run)
        now = process_of(run);
    if (!now) {                             /* without appl_init there is nobody to wait */
        out[0] = 0;
        return;
    }
    w.what = 0;
    switch (call) {
    case 11:
        out[0] = appl_read(in[0], in[1], b->from[0]);
        break;
    case 12:
        out[0] = appl_write(in[0], in[1], b->from[0]);
        break;
    case 13:
        out[0] = appl_find(b->from[0]);
        break;
    case 14:
        out[0] = appl_tplay(b->from[0], in[0], in[1]);
        break;
    case 15:
        out[0] = appl_trecord(b->from[0], in[0]);
        break;
    case 19:                                /* appl_exit */
        if (now->accessory) {               /* it stays, but nobody sees it any more */
            menu_forget(number_of(now));
            wind_forget(now, 0);
        } else {
            aes_end(run);
        }
        out[0] = 1;
        break;
    case 20:                                /* evnt_keybd */
        w.what = KEY;
        wait_for(&w);
        out[0] = w.key;
        break;
    case 21:                                /* evnt_button */
        w.what = BUTTON;
        w.clicks = in[0];
        w.mask = in[1];
        w.state = in[2];
        wait_for(&w);
        out[0] = w.clicked;
        goto mouse;
    case 22:                                /* evnt_mouse */
        w.what = MOUSE1;
        set_area(&w, 0, in);
        wait_for(&w);
        out[0] = 1;
        goto mouse;
    case 23:                                /* evnt_mesag */
        w.what = MESSAGE;
        w.message = b->from[0];
        wait_for(&w);
        out[0] = 1;
        break;
    case 24:                                /* evnt_timer */
        w.what = TIMER;
        w.until = after(in[0], in[1]);
        aes_yield();                        /* even if there is nothing to wait for */
        wait_for(&w);
        out[0] = 1;
        break;
    case 25:                                /* evnt_multi */
        w.what = in[0] & 0x3F;
        w.clicks = in[1];
        w.mask = in[2];
        w.state = in[3];
        set_area(&w, 0, in + 4);
        set_area(&w, 1, in + 9);
        w.message = b->from[0];
        w.until = after(in[14], in[15]);
        w.key = 0;
        if (w.what & TIMER && !in[14] && !in[15])
            aes_yield();
        out[0] = wait_for(&w);
        out[5] = w.key;
        out[6] = w.clicked;
        goto mouse;
    case 26:                                /* evnt_dclick */
        if (in[1] && (u16)in[0] < 5)
            double_click = in[0];
        out[0] = double_click;
        break;
    case 50:
        out[0] = form_do(b->from[0], in[0]);
        break;
    case 51:                                /* form_dial */
        form_dial(in[0], in + 5, run);
        out[0] = 1;
        break;
    case 52:
        out[0] = form_alert(in[0], b->from[0]);
        break;
    case 53:
        out[0] = form_error(in[0]);
        break;
    case 54:
        form_center(b->from[0], out + 1);
        out[0] = 1;
        break;
    case 55: {                              /* form_keybd */
        u16 letter;

        set_clip(0, 0, 640, 400);
        out[0] = form_keybd(b->from[0], in[0], in[1], &out[1], &letter);
        out[2] = letter;
        break;
    }
    case 56:                                /* form_button */
        set_clip(0, 0, 640, 400);
        out[0] = form_button(b->from[0], in[0], in[1], &out[1]);
        break;
    case 70:
        set_clip(0, 0, 640, 400);
        graf_rubberbox(in[0], in[1], in[2], in[3], &out[1], &out[2]);
        out[0] = 1;
        break;
    case 71:                                /* graf_dragbox */
        out[1] = in[2];
        out[2] = in[3];
        graf_dragbox(in[0], in[1], &out[1], &out[2], in + 4);
        out[0] = 1;
        break;
    case 72:                                /* graf_movebox, too */
    case 73:                                /* graf_growbox, graf_shrinkbox: no boxes, no waiting */
    case 74:
        out[0] = 1;
        break;
    case 75:
        set_clip(0, 0, 640, 400);
        out[0] = graf_watchbox(b->from[0], in[1], in[2], in[3]);
        break;
    case 76:
        out[0] = graf_slidebox(b->from[0], in[0], in[1], in[2]);
        break;
    case 90:
        out[0] = fsel_input(b->from[0], b->from[1], 0, &out[1]);
        break;
    case 91:
        out[0] = fsel_input(b->from[0], b->from[1], b->from[2], &out[1]);
        break;
    case 78:
        out[0] = graf_mouse(in[0], b->from[0]);
        break;
    case 79:                                /* graf_mkstate */
        out[0] = 1;
        w.x = mouse_x[0];
        w.y = mouse_x[1];
        w.state_then = buttons;
        goto mouse;
    case 30:                                /* menu_bar */
        if (in[0] < 0) {
            out[0] = front() && front()->menu ? number_of(front()) : -1;
            break;
        }
        menu_show(now, in[0] ? b->from[0] : 0);
        if (in[0] && now == front())
            menu_draw(now->menu);
        out[0] = 1;
        break;
    case 31:
        menu_icheck(b->from[0], in[0], in[1]);
        out[0] = 1;
        break;
    case 32:
        menu_ienable(b->from[0], in[0], in[1], now == front() && now->menu == b->from[0]);
        out[0] = 1;
        break;
    case 33:
        menu_tnormal(b->from[0], in[0], in[1], now == front() && now->menu == b->from[0]);
        out[0] = 1;
        break;
    case 34:
        menu_text(b->from[0], in[0], b->from[1]);
        out[0] = 1;
        break;
    case 35:
        out[0] = menu_register(in[0] < 0 ? number_of(now) : in[0], b->from[0]);
        break;
    case 36:
        out[0] = menu_popup(b->from[0], in[0], in[1], b->from[1]);
        break;
    case 37:
        out[0] = menu_click(in[0], in[1]);
        break;
    case 40:
        out[0] = objc_add(b->from[0], in[0], in[1]);
        break;
    case 41:
        out[0] = objc_delete(b->from[0], in[0]);
        break;
    case 42:
        set_clip(in[2], in[3], in[4], in[5]);
        objc_draw(b->from[0], in[0], in[1]);
        out[0] = 1;
        break;
    case 43:
        out[0] = objc_find(b->from[0], in[0], in[1], in[2], in[3]);
        break;
    case 44:
        objc_offset(b->from[0], in[0], &out[1], &out[2]);
        out[0] = 1;
        break;
    case 45:
        out[0] = objc_order(b->from[0], in[0], in[1]);
        break;
    case 46:                                /* objc_edit */
        set_clip(0, 0, 640, 400);
        out[1] = in[2];
        out[0] = objc_edit(b->from[0], in[0], in[1], &out[1], in[3]);
        break;
    case 47:                                /* objc_change */
        set_clip(in[2], in[3], in[4], in[5]);
        objc_change(b->from[0], in[0], in[6], in[7]);
        out[0] = 1;
        break;
    case 100:
        out[0] = wind_create(now, in[0], in + 1);
        break;
    case 101:
        out[0] = wind_open(now, in[0], in + 1);
        break;
    case 102:
        out[0] = wind_close(now, in[0]);
        break;
    case 103:
        out[0] = wind_delete(now, in[0]);
        break;
    case 104:
        out[0] = wind_get(in[0], in[1], out + 1);
        break;
    case 105:
        out[0] = wind_set(now, in[0], in[1], in + 2);
        break;
    case 106:
        out[0] = wind_find(in[0], in[1]);
        break;
    case 107:
        out[0] = wind_update(now, in[0]);
        break;
    case 108:
        out[0] = wind_calc(in[0], in[1], in + 2, out + 1);
        break;
    case 109:
        wind_new(now);
        out[0] = 1;
        break;
    case 110:
        out[0] = rsrc_load(b->from[0], b->global);
        break;
    case 111:
        out[0] = rsrc_free(b->global);
        break;
    case 112:
        out[0] = rsrc_gaddr(b->global, in[0], in[1], &b->to[0]);
        break;
    case 113:
        out[0] = rsrc_saddr(b->global, in[0], in[1], b->from[0]);
        break;
    case 114:
        rsrc_obfix(b->from[0], in[0]);
        out[0] = 1;
        break;
    case 115:
        out[0] = rsrc_rcfix(b->from[0], b->global);
        break;
    case 120:
        out[0] = shel_read(b->from[0], b->from[1]);
        break;
    case 121:
        out[0] = shel_write(in[0], in[1], b->from[0], b->from[1]);
        break;
    case 122:
        out[0] = shel_get(b->from[0], in[0]);
        break;
    case 123:
        out[0] = shel_put(b->from[0], in[0]);
        break;
    case 124:
        out[0] = shel_find(b->from[0]);
        break;
    case 125:
        out[0] = shel_envrn(b->from[0], b->from[1]);
        break;
    case 80:
        out[0] = scrp_read(b->from[0]);
        break;
    case 81:
        out[0] = scrp_write(b->from[0]);
        break;
    case SETTINGS_SET:
        out[0] = settings_set(in[0], in[1]);
        break;
    default:
        out[0] = 0;
        note_call(call);
    }
    return;
mouse:
    out[1] = w.x;
    out[2] = w.y;
    out[3] = w.state_then;
    out[4] = shift_keys();
}
