/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - dialogs, alerts and the file selector, from user mode.  A script presses
 * keys and moves the mouse; afterwards the screen has to be what it was before.
 */
#include "../src/boot.h"
#include "trap.h"
#include "../programs/aes.h"
#include "../programs/objects.h"
#include "script.h"
#include "child.h"

static u16 rez_now;
static short line, wide, tall;
static u32 *before, *during;
static struct act steps[40];
static u16 n_steps;

static void step(u16 after, char what, u16 value, short x, short y)
{
    struct act *a = &steps[n_steps++];

    a->after = after;
    a->what = what;
    a->value = value;
    a->x = x;
    a->y = y;
    a[1].what = 0;
}
static void key(u16 scan) { step(1, 'k', scan, 0, 0); }
static void with(u16 held, u16 scan)            /* 0x2A Shift, 0x38 Alternate */
{
    step(1, 's', held, 0, 0);
    key(scan);
    step(1, 's', held | 0x80, 0, 0);
}
static void click(u16 after, short x, short y)
{
    step(after, 'm', 0, x, y);
    step(1, 'b', 2, 0, 0);
    step(1, 'b', 0, 0, 0);
}
static void begin(void) { play(n_steps ? steps : 0); }     /* a script is played once */
static void over(void)
{
    finish_script();
    n_steps = 0;
}
enum { K_ESC = 1, K_BACK = 14, K_TAB = 15, K_RETURN = 28, K_A = 30, K_S = 31, K_D = 32, K_F = 33, K_L = 38, K_X = 45,
       K_C = 46, K_N = 49, K_O = 24, K_1 = 2, K_2 = 3, K_8 = 9, K_UNDO = 97, K_UP = 72, K_DOWN = 80, K_F1 = 59 };

static int as_before(void)
{
    const u32 *now = (const u32 *)Logbase();
    int ok = 1;

    graf_mouse(256);
    for (u16 i = 0; i < 8000; i++)
        ok &= now[i] == before[i];
    graf_mouse(257);
    return ok;
}

static u16 at(const u32 *picture, short x, short y)
{
    static const u8 planes[] = { 4, 2, 1 };
    u16 n = planes[rez_now], color = 0;
    const u16 *p = (const u16 *)picture + (u16)(rez_now == 2 ? 40 : 80) * y + (x >> 4) * n;

    for (u16 i = 0; i < n; i++)
        color |= (p[i] >> (15 - (x & 15)) & 1) << i;
    return color;
}

static int same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

/* ------------------------------------------------------------------ alerts --- */

static short alert(short standard, const char *text)
{
    short answer;

    begin();
    aes_in[0] = standard;
    aes_from[0] = (void *)text;
    answer = aes(52);
    over();
    return answer;
}

static const char three[] = "[2][Which one?|There are three.][Left|Middle|Cancel]";

/* Where answer n of that one is, as docs/CALLS.md says: 64 pixels wide, 12 apart, at the
   right; the box is 240 pixels wide and in the middle below the bar */
static short answer_x(short n) { return ((wide - 240) >> 1 & -8) + 240 - 12 - (3 - n) * 76 + 12 + 30; }
static short answer_y(void)
{
    short h = 32 + 32 + line, top = line + 3;

    return top + ((tall - top - h) >> 1) + h - line - 14 + 6;
}

static int alerts(void)
{
    int ok = 1;

    key(K_RETURN);
    ok &= alert(2, three) == 2 && as_before();
    key(K_RETURN);                          /* no default: Return means nothing */
    key(K_L);
    ok &= alert(0, three) == 1 && as_before();
    key(K_UNDO);
    ok &= alert(1, three) == 3;
    key(K_ESC);
    ok &= alert(1, three) == 3;
    key(K_UNDO);                            /* the high byte says which one it is */
    ok &= alert(0x0201, three) == 2;
    for (short i = 0; i < 3; i++) {
        key(K_F1 + i);
        ok &= alert(1, three) == i + 1;
    }
    with(0x38, K_C);
    ok &= alert(1, three) == 3;
    for (short i = 0; i < 3; i++) {
        click(4, answer_x(i), answer_y());
        ok &= alert(1, three) == i + 1 && as_before();
    }
    /* beside the box, on its text, and pressed but moved away */
    click(4, 3, tall - 3);
    click(2, answer_x(0), answer_y() - 16 - line);
    step(2, 'm', 0, answer_x(0), answer_y());
    step(1, 'b', 2, 0, 0);
    step(2, 'm', 2, answer_x(0), answer_y() - 30);
    step(2, 'b', 0, 0, 0);
    click(2, answer_x(1), answer_y());
    ok &= alert(1, three) == 2 && as_before();
    /* a click from before is no answer */
    step(0, 'm', 0, answer_x(0), answer_y());
    step(0, 'b', 2, 0, 0);
    step(0, 'b', 0, 0, 0);
    begin();
    over();
    key(K_C);
    ok &= alert(1, three) == 3;
    return ok;
}

/* What an alert looks like: its picture, and nothing outside of it is touched */
static int alert_looks(void)
{
    extern const u32 alert_pictures[5][2][32];
    static const u16 accents[] = { 4, 1, 1 };
    short x0 = (wide - 240) >> 1 & -8, h = 64 + line, y0 = line + 3 + ((tall - line - 3 - h) >> 1);
    int ok = 1;

    snapshot = during;
    step(1, 'm', 0, 2, tall - 2);
    step(6, 'p', 0, 0, 0);
    key(K_RETURN);
    ok = alert(1, three) == 1;
    for (short y = 0; y < tall - 20; y++)
        for (short x = 0; x < wide; x++) {
            u16 is = at(during, x, y);
            short a = x - x0, b = y - y0;

            if (a < -3 || b < -3 || a >= 243 || b >= h + 3) {
                ok &= is == at(before, x, y);
            } else if (a >= 12 && a < 44 && b >= 8 && b < 40) {
                u16 shape = alert_pictures[1][0][b - 8] >> (43 - a) & 1, sign = alert_pictures[1][1][b - 8] >> (43 - a) & 1;

                ok &= is == (sign || !shape ? 0 : accents[rez_now]);
            } else if (a == -3 || b == -3 || a == 242 || b == h + 2) {
                ok &= is != 0;
            } else if (b < 7 && b > 0 && a > 0 && a < 239) {
                ok &= is == 0;
            }
        }
    return ok;
}

/* All the text one can hold, more than that, and none */
static int alert_texts(void)
{
    static const char most[] = "[3][Line one||Line [three]]|Line four|123456789012345678901234567890|A sixth][One|Two|Three|Four]";
    int ok = 1;

    key(K_F1 + 2);
    ok &= alert(1, most) == 3 && as_before();
    key(K_F1 + 3);                          /* there is no fourth */
    key(K_F1);
    ok &= alert(1, most) == 1;
    key(K_F1 + 1);                          /* the text goes on behind ]] */
    ok &= alert(1, "[0][a]] [b][Left|Right]") == 2;
    key(K_RETURN);
    ok &= alert(1, "[0][][x]") == 1 && as_before();
    key(K_RETURN);
    ok &= alert(1, "[9][Not finished") == 1 && as_before();
    for (short i = -40; i < 20; i += 7) {
        key(K_RETURN);
        begin();
        aes_in[0] = i;
        ok &= aes(53) == 1;
        over();
    }
    return ok && as_before();
}

/* The program gets its own pointer back: a hand, where it was. */
static int pointer_stays(void)
{
    const u32 *now = (const u32 *)Logbase();
    int ok = 1;

    mouse_to(10, 30);
    graf_mouse(3);
    for (u16 i = 0; i < 8000; i++)
        during[i] = now[i];
    key(K_RETURN);
    ok = alert(1, three) == 1;
    for (u16 i = 0; i < 8000; i++)
        ok &= now[i] == during[i];
    graf_mouse(0);
    return ok && as_before();
}

/* Without any memory */
static int alert_poor(void)
{
    long most = Malloc(-1L), all = Malloc(most);
    int ok;

    key(K_RETURN);
    ok = alert(1, "[1][No memory.][ OK ]") == 1 && as_before() && Malloc(-1L) == 0;
    Mfree(all);
    key(K_RETURN);
    ok &= alert(1, three) == 1;
    return ok && Malloc(-1L) == most;
}

static long critical(void) { return ((long (*)(long))REG32(0x404))(0xFFFE0000L); }     /* -2, drive A */

/* A disk error asks; without the AES the program is told at once */
static int disk_error(void)
{
    int ok;

    key(K_RETURN);
    begin();
    ok = Supexec(critical) == 0x10000;
    over();
    ok &= as_before();
    key(K_UNDO);
    begin();
    ok &= Supexec(critical) == -2;
    over();
    return ok && as_before();
}

/* ----------------------------------------------------------------- dialogs --- */

enum { BOX, NAME, GROUP, SLOW, FAST, TOUCH, NOTHING, DATE, SOUND, HIDDEN, CANCEL, OK, ALL };
static struct object form[ALL];
static struct text_info name_info, date_info;
static char *name, *date;                   /* 24 letters */

static void put(short parent, short n, u16 type, long spec, u16 flags, short x, short y, short w, short h)
{
    struct object *o = &form[n];

    o->next = o->head = o->tail = -1;
    o->type = type;
    o->flags = flags;
    o->state = 0;
    o->spec = spec;
    o->x = x;
    o->y = y;
    o->w = w;
    o->h = h;
    if (parent >= 0) {
        aes_in[0] = parent;
        aes_in[1] = n;
        aes_from[0] = form;
        aes(40);
    }
}

static void field(struct text_info *t, char *text, const char *templ, const char *valid, short length)
{
    text[0] = 0;
    t->text = text;
    t->template = (char *)templ;
    t->valid = (char *)valid;
    t->font = 3;
    t->justify = 0;
    t->colors = 0x1180;
    t->thickness = 0;
    t->text_length = length;
}

static void build(void)
{
    short h = line + 4;

    field(&name_info, name, "Name: __________", "X", 11);
    field(&date_info, date, "Date: __/__", "9", 5);
    put(-1, BOX, G_BOX, 0x11170, 0, 0, 0, 240, 7 * h);
    form[BOX].state = OUTLINED;
    put(BOX, NAME, G_FTEXT, (long)&name_info, EDITABLE, 8, 4, 130, h);
    put(BOX, GROUP, G_IBOX, 0, 0, 8, 2 * h, 150, h);
    put(GROUP, SLOW, G_BUTTON, (long)"Slow", SELECTABLE | RBUTTON, 0, 0, 60, h - 1);
    put(GROUP, FAST, G_BUTTON, (long)"Fast", SELECTABLE | RBUTTON, 70, 0, 60, h - 1);
    put(BOX, TOUCH, G_BOXCHAR, 'x' * 0x1000000L | 0x11100, TOUCHEXIT, 200, 8, 20, h);
    put(BOX, NOTHING, G_BUTTON, (long)"Nothing", SELECTABLE | EXIT, 160, 2 * h, 70, h - 1);
    form[NOTHING].state = DISABLED;
    put(BOX, DATE, G_FTEXT, (long)&date_info, EDITABLE, 8, 3 * h + 2, 100, h);
    put(BOX, SOUND, G_BUTTON, (long)"  Sound", SELECTABLE, 130, 3 * h + 4, 80, h - 1);
    put(BOX, HIDDEN, G_FTEXT, (long)&date_info, EDITABLE | HIDETREE, 8, 3 * h + 2, 100, h);
    put(BOX, CANCEL, G_BUTTON, (long)" Cancel ", SELECTABLE | EXIT, 60, 5 * h, 70, h);
    put(BOX, OK, G_BUTTON, (long)"OK", SELECTABLE | EXIT | DEFAULT | LASTOB, 150, 5 * h, 70, h);
    form[SLOW].state = SELECTED;
}

static short x_of(short n)
{
    aes_in[0] = n;
    aes_from[0] = form;
    aes(44);
    return aes_out[1] + form[n].w / 2;
}
static short y_of(short n)
{
    aes_in[0] = n;
    aes_from[0] = form;
    aes(44);
    return aes_out[2] + form[n].h / 2;
}

static short place[4];
static void dial(short what)
{
    aes_in[0] = what;
    for (short i = 1; i < 9; i++)
        aes_in[i] = place[(i - 1) & 3];
    aes(51);
}

static u32 seen_after;                      /* how the dialog looked at the end */

/* The dialog, from form_center to form_dial(FMD_FINISH) */
static short use_form(short start)
{
    short end;

    aes_from[0] = form;
    aes(54);
    for (short i = 0; i < 4; i++)
        place[i] = aes_out[i + 1];
    dial(0);
    aes_set(0, 0, 8, 0, 0, 640);
    aes_in[5] = 400;
    aes_from[0] = form;
    aes(42);
    begin();
    aes_in[0] = start;
    aes_from[0] = form;
    end = aes(50);
    over();
    {
        const u32 *p = (const u32 *)Logbase();

        graf_mouse(256);
        seen_after = 0;
        for (u16 i = 0; i < 8000; i++)
            seen_after = (seen_after << 1 | seen_after >> 31) + p[i];
        /* drawn again, it is no different: no cursor is left, and every state is seen */
        aes_set(0, 0, 8, 0, 0, 640);
        aes_in[5] = 400;
        aes_from[0] = form;
        aes(42);
        {
            u32 again = 0;

            for (u16 i = 0; i < 8000; i++)
                again = (again << 1 | again >> 31) + p[i];
            seen_after = again == seen_after;
        }
        graf_mouse(257);
    }
    dial(3);
    return end;
}

static int center(void)
{
    short h = 7 * (line + 4), y = line + 3 + ((tall - line - 3 - h) >> 1);
    int ok;

    build();
    aes_from[0] = form;
    ok = aes(54) == 1 && form[0].x == ((wide - 240) >> 1 & -8) && form[0].y == y;
    ok &= aes_out[1] == form[0].x - 3 && aes_out[2] == y - 3 && aes_out[3] == 246 && aes_out[4] == h + 6;
    form[0].state = SHADOWED;
    form[0].spec = 0xFF1100;                /* a border of 1 outside: its shadow is 2 */
    aes_from[0] = form;
    aes(54);
    return ok && aes_out[1] == form[0].x - 1 && aes_out[3] == 244 && aes_out[4] == h + 4;
}

static int by_keys(void)
{
    int ok;

    build();
    key(K_A); key(K_D); key(K_TAB); key(K_1); key(K_2); key(K_A); key(K_8);     /* A is no digit */
    with(0x2A, K_TAB);
    key(K_S);
    with(0x38, K_F);
    with(0x38, K_S);                        /* Slow or Sound: the next one behind Fast */
    key(K_RETURN);
    ok = use_form(0) == OK && same(name, "ads") && same(date, "128") && form[FAST].state == SELECTED && form[SLOW].state == 0 &&
         form[SOUND].state == SELECTED && form[OK].state == SELECTED && seen_after && as_before();
    build();
    key(K_DOWN); key(K_1); key(K_DOWN); key(K_X); key(K_UP); key(K_2); key(K_BACK); key(K_UNDO);
    ok &= use_form(NAME) == CANCEL && same(name, "x") && same(date, "1") && form[CANCEL].state == SELECTED && seen_after && as_before();
    build();
    key(K_2);                               /* begin with another field */
    with(0x38, K_N);                        /* disabled */
    with(0x38, K_O);
    ok &= use_form(DATE) == OK && same(date, "2") && !name[0] && form[NOTHING].state == DISABLED && as_before();
    build();
    key(K_X); key(K_ESC); key(K_A); key(K_RETURN);      /* Esc clears a field */
    ok &= use_form(0) == OK && same(name, "a");
    build();
    form[HIDDEN].flags = EDITABLE;          /* a third field: back is not forward */
    key(K_TAB);
    with(0x2A, K_TAB);
    key(K_X); key(K_RETURN);
    return use_form(0) == OK && same(name, "x") && ok;
}

static int by_mouse(void)
{
    int ok;

    build();
    aes_from[0] = form;
    aes(54);
    click(3, x_of(FAST), y_of(FAST));
    click(3, x_of(SOUND), y_of(SOUND));
    click(3, x_of(SOUND), y_of(SOUND));
    click(3, x_of(DATE), y_of(DATE));
    key(K_8);
    click(3, x_of(NOTHING), y_of(NOTHING));
    click(3, 1, 100);
    step(3, 'm', 0, x_of(OK), y_of(OK));    /* pressed, but let go beside it */
    step(1, 'b', 2, 0, 0);
    step(3, 'm', 2, x_of(OK), y_of(OK) + 40);
    step(3, 'b', 0, 0, 0);
    click(3, x_of(CANCEL), y_of(CANCEL));
    ok = use_form(0) == CANCEL && form[FAST].state == SELECTED && form[SLOW].state == 0 && form[SOUND].state == 0 && same(date, "8") &&
         !name[0] && form[OK].state == 0 && seen_after && as_before();
    build();
    aes_from[0] = form;
    aes(54);
    click(3, x_of(TOUCH), y_of(TOUCH));
    ok &= use_form(0) == TOUCH && as_before();
    build();
    aes_from[0] = form;
    aes(54);
    click(3, x_of(TOUCH), y_of(TOUCH));
    step(2, 'b', 2, 0, 0);
    step(1, 'b', 0, 0, 0);
    ok &= use_form(0) == (short)(TOUCH | 0x8000) && as_before();
    return ok;
}

/* form_dial keeps what is below in the program's memory, and gives it back */
static int keeping(void)
{
    long most = Malloc(-1L), all;
    int ok;

    build();
    aes_from[0] = form;
    aes(54);
    for (short i = 0; i < 4; i++)
        place[i] = aes_out[i + 1];
    dial(0);
    dial(0);                                /* twice, by mistake */
    ok = Malloc(-1L) < most;
    dial(3);
    ok &= Malloc(-1L) == most;
    dial(3);
    dial(1);
    dial(2);
    all = Malloc(most);
    dial(0);
    dial(3);
    Mfree(all);
    for (short i = 0; i < 5; i++)           /* programs that never finish theirs */
        ok &= run_child('a', 0, CHILD) == 13;
    aes(10);
    dial(0);
    ok &= Malloc(-1L) < most;
    dial(3);
    for (short i = 0; i < 6; i++) {         /* more than it can remember */
        place[0] = i * 16;
        dial(0);
    }
    for (short i = 0; i < 6; i++) {
        place[0] = i * 16;
        dial(3);
    }
    return ok && Malloc(-1L) == most && as_before();
}

/* The two calls form_do is made of, for programs with a loop of their own */
static int pieces(void)
{
    int ok;

    build();
#define KEYBD(object, k) (aes_set(0, object, k, 0, 0, 0), aes_from[0] = form, aes(55))
    ok = KEYBD(NAME, 0x1E61) == 1 && aes_out[1] == NAME && aes_out[2] == 0x1E61;
    ok &= KEYBD(NAME, 0x0F09) == 1 && aes_out[1] == DATE && aes_out[2] == 0;
    ok &= KEYBD(DATE, 0x5000) == 1 && aes_out[1] == NAME;       /* around, past the hidden one */
    ok &= KEYBD(NAME, 0x4800) == 1 && aes_out[1] == DATE;
    ok &= KEYBD(NAME, 0x1C0D) == 0 && aes_out[1] == OK && form[OK].state == SELECTED;
#define PRESS(object, clicks) (aes_set(0, object, clicks, 0, 0, 0), aes_from[0] = form, aes(56))
    ok &= PRESS(FAST, 1) == 1 && aes_out[1] == 0 && form[FAST].state == SELECTED && form[SLOW].state == 0;
    ok &= PRESS(DATE, 1) == 1 && aes_out[1] == DATE;
    ok &= PRESS(BOX, 1) == 1 && aes_out[1] == 0;
    ok &= PRESS(TOUCH, 2) == 0 && aes_out[1] == (short)(TOUCH | 0x8000);
    ok &= PRESS(CANCEL, 1) == 0 && aes_out[1] == CANCEL && form[CANCEL].state == SELECTED;
    return ok && aes(73) == 1 && aes(74) == 1;
}

/* graf_watchbox and graf_slidebox, with the button held down */
static int held(void)
{
    static const short moves[] = { 0, 40, 100, 400 }, results[] = { 250, 583, 1000, 1000 };
    int ok = 1;

    build();
    form[0].x = form[0].y = 40;
    for (short i = 0; i < 2; i++) {
        step(1, 'm', 0, x_of(SOUND), y_of(SOUND));
        step(1, 'b', 2, 0, 0);
        step(4, 'm', 2, x_of(SOUND) + (i ? 100 : 5), y_of(SOUND));
        step(2, 'b', 0, 0, 0);
        begin();
        aes_set(0, 1, 1, 1, 0, 0);
        aes(21);
        aes_set(0, 0, SOUND, SELECTED, 0, 0);
        aes_from[0] = form;
        ok &= aes(75) == !i && form[SOUND].state == (i ? 0 : SELECTED);
        over();
    }
    /* a slider 30 wide in 150: 120 to go, and it begins at 30 */
    put(BOX, GROUP, G_IBOX, 0, 0, 8, 40, 150, 20);
    put(GROUP, SLOW, G_BOX, 0x11170, 0, 30, 0, 30, 20);
    form[GROUP].next = BOX;
    for (short v = 0; v < 2; v++)
        for (short i = 0; i < 4; i++) {
            const u32 *p = (const u32 *)Logbase();
            u32 a = 0, b = 0;

            if (v) {
                form[GROUP].w = 20;
                form[GROUP].h = 150;
                form[SLOW].x = 0;
                form[SLOW].y = 30;
                form[SLOW].w = 20;
                form[SLOW].h = 30;
                form[GROUP].y = -38;
            }
            graf_mouse(256);
            for (u16 k = 0; k < 8000; k++)
                a += p[k];
            graf_mouse(257);
            step(1, 'm', 0, 100, 60);
            step(1, 'b', 2, 0, 0);
            step(3, 'm', 2, 100 + (v ? 0 : moves[i] > 200 ? 200 : moves[i] / 2), 60 + (!v ? 0 : moves[i] > 100 ? 100 : moves[i] / 2));
            step(3, 'm', 2, v ? 100 : moves[i] + 100 > 319 ? 319 : moves[i] + 100, !v ? 60 : moves[i] + 60 > 199 ? 199 : moves[i] + 60);
            step(2, 'b', 0, 0, 0);
            begin();
            aes_set(0, 1, 1, 1, 0, 0);
            aes(21);
            aes_set(0, GROUP, SLOW, v, 0, 0);
            aes_from[0] = form;
            ok &= aes(76) == results[i];
            over();
            graf_mouse(256);
            for (u16 k = 0; k < 8000; k++)
                b += p[k];
            graf_mouse(257);
            ok &= a == b;                   /* the outline is gone */
        }
    /* the button states were drawn: clean up */
    {
        u32 *now = (u32 *)Logbase();

        graf_mouse(256);
        for (u16 i = 0; i < 8000; i++)
            now[i] = before[i];
        graf_mouse(257);
    }
    return ok;
}

/* ------------------------------------------------------------ file selector --- */

static char *path, *file;                   /* 128 and 14 letters */

static void copy(char *to, const char *from)
{
    while ((*to++ = *from++))
        ;
}

static short select(const char *in, const char *name_in)
{
    short ok;

    copy(path, in);
    copy(file, name_in);
    begin();
    aes_from[0] = path;
    aes_from[1] = file;
    aes_from[2] = (void *)"Test";
    ok = aes(91);
    over();
    return ok == 1 ? aes_out[1] : -1;
}

struct dta { char reserved[21], attribute; u16 time, date; u32 size; char name[14]; };

static int less(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a < *b;
}

/* The nth file of A:\FOLDER, folders not counted, in the order of the alphabet */
static void nth_file(short n, char *to)
{
    static struct dta d;
    long old = Fgetdta(), more;
    char last[14] = "";

    Fsetdta(&d);
    do {
        to[0] = 0;
        for (more = Fsfirst("A:\\FOLDER\\*.*", 0x10); more >= 0; more = Fsnext())
            if (!(d.attribute & 0x10) && less(last, d.name) && (!to[0] || less(d.name, to)))
                copy(to, d.name);
        copy(last, to);
    } while (n--);
    Fsetdta(old);
}

static int select_keys(void)
{
    char want[14];
    long most = Malloc(-1L), buffer = Fgetdta();
    int ok = 1;

    with(0x2A, K_DOWN); with(0x2A, K_DOWN); key(K_UP);      /* pages */
    nth_file((rez_now == 2 ? 10 : 9) - 1 - 2, want);
    key(K_RETURN);
    ok = select("A:\\FOLDER\\*.*", "") == 1 && same(file, want);
    /* the first two entries are "..", and the folder DEEP; then come the files */
    static const short files[] = { 0, 1, 10, 27 };

    for (short i = 0; i < 4; i++) {
        short more = i == 3 ? 3 : 0;

        for (short k = 0; k < files[i] + 3 + more; k++)
            key(K_DOWN);
        for (short k = 0; k < more; k++)
            key(K_UP);
        nth_file(files[i], want);
        key(K_RETURN);
        ok &= select("A:\\FOLDER\\*.*", "") == 1 && same(file, want) && same(path, "A:\\FOLDER\\*.*") && as_before();
    }
    key(K_UNDO);
    ok &= select("A:\\FOLDER\\*.*", "KEEP.TXT") == 0 && same(file, "KEEP.TXT") && same(path, "A:\\FOLDER\\*.*") && as_before();
    key(K_RETURN);
    ok &= select("A:\\FOLDER\\*.RSC", "KEEP.TXT") == 1 && same(file, "KEEP.TXT") && same(path, "A:\\FOLDER\\*.RSC");
    key(K_BACK); key(K_BACK); key(K_BACK); key(K_A); key(K_RETURN);         /* the name is changed */
    ok &= select("A:\\FOLDER\\*.*", "KEEP") == 1 && same(file, "KA");
    key(K_DOWN); key(K_DOWN); key(K_DOWN); key(K_RETURN);                   /* only one fits */
    ok &= select("a:\\folder\\t*.rs?", "") == 1 && same(file, "TEST.RSC") && same(path, "A:\\FOLDER\\T*.RS?");
    return ok && Fgetdta() == buffer && Malloc(-1L) == most;
}

static int select_folders(void)
{
    int ok;

    key(K_DOWN); key(K_RETURN);             /* up, with ".." */
    key(K_UNDO);
    ok = select("A:\\FOLDER\\*.*", "") == 0;
    key(K_BACK);                            /* up, then type a name */
    key(K_A); key(K_RETURN);
    ok &= select("A:\\FOLDER\\*.*", "") == 1 && same(path, "A:\\*.*") && same(file, "A");
    with(0x2A, K_8);                        /* *.RSC */
    key(52); key(19); key(K_S); key(K_C); key(K_RETURN);
    key(K_DOWN); key(K_DOWN); key(K_DOWN); key(K_RETURN);
    ok &= select("A:\\FOLDER\\*.*", "") == 1 && same(path, "A:\\FOLDER\\*.RSC") && same(file, "TEST.RSC");
    with(0x38, K_C);                        /* drive C, a hard disk */
    key(K_X); key(K_RETURN);
    ok &= select("A:\\FOLDER\\*.*", "") == 1 && same(path, "C:\\*.*") && same(file, "X");
    Dsetpath("A:\\FOLDER");                 /* no path: where the program is */
    key(K_X); key(K_RETURN);
    ok &= select("*.C", "") == 1 && same(path, "A:\\FOLDER\\*.C");
    key(K_X); key(K_RETURN);
    ok &= select("", "") == 1 && same(path, "A:\\FOLDER\\*.*");
    Dsetpath("A:\\");
    return ok && as_before();
}

static int select_mouse(void)
{
    short x0 = (wide - 296) >> 1 & -8, rows = rez_now == 2 ? 10 : 9, high = rez_now == 2 ? 16 : 9;
    short list = line + 3 + line + 10, below = list + rows * high + 2 + 6, h = below + line + 12;
    short y0 = line + 3 + ((tall - line - 3 - h) >> 1);
    char want[14];
    int ok;

#define ROW(n) (y0 + list + 1 + (n) * high + 4)
    nth_file(2, want);                      /* rows 0 and 1 are folders */
    click(4, x0 + 60, ROW(4));
    click(30, x0 + 260, y0 + below + 6);
    ok = select("A:\\FOLDER\\*.*", "") == 1 && same(file, want) && as_before();
    click(4, x0 + 60, ROW(1));              /* two clicks on one */
    click(30, x0 + 60, ROW(4));
    step(2, 'b', 2, 0, 0);
    step(1, 'b', 0, 0, 0);
    ok &= select("A:\\FOLDER\\*.*", "") == 1 && same(file, want);
    /* a page down with the bar: row 0 is then entry `rows` */
    nth_file(rows, want);
    click(4, x0 + 212, y0 + list + rows * high - 20);
    click(30, x0 + 60, ROW(2));
    click(30, x0 + 260, y0 + below + 6);
    ok &= select("A:\\FOLDER\\*.*", "") == 1 && same(file, want);
    /* one line down with the arrow */
    nth_file(1, want);
    click(4, x0 + 212, y0 + list + rows * high - 4);
    click(30, x0 + 60, ROW(2));
    click(30, x0 + 260, y0 + below + 6);
    ok &= select("A:\\FOLDER\\*.*", "") == 1 && same(file, want);
    /* the slider to the very end: the last row is the last file */
    {
        char next[14];
        short n = 0;

        do {
            copy(want, next);
            nth_file(n++, next);
        } while (next[0]);
    }
    step(4, 'm', 0, x0 + 212, y0 + list + 18);
    step(1, 'b', 2, 0, 0);
    step(3, 'm', 2, x0 + 212, y0 + list + 40);
    step(6, 'm', 2, x0 + 212, y0 + h - 2);
    step(6, 'b', 0, 0, 0);
    click(30, x0 + 60, ROW(rows - 1));
    click(30, x0 + 260, y0 + below + 6);
    ok &= select("A:\\FOLDER\\*.*", "") == 1 && same(file, want);
    for (short i = 0; i < 6; i++)           /* pages, more than there are */
        click(i ? 12 : 4, x0 + 212, y0 + list + rows * high - 17);
    click(12, x0 + 212, y0 + list + rows * high - 4);       /* and a line more */
    click(30, x0 + 60, ROW(rows - 1));
    click(30, x0 + 260, y0 + below + 6);
    ok &= select("A:\\FOLDER\\*.*", "") == 1 && same(file, want);
    click(4, x0 + 190, y0 + below + 6);     /* Cancel */
    ok &= select("A:\\FOLDER\\*.*", "A") == 0;
    return ok && as_before();
}

static int written(short x, short y, const char *s)
{
    const u8 *font = rez_now == 2 ? font8x16 : font8x8;
    int ok = 1;

    for (; *s; s++, x += 8) {
        const u8 *letter = font + (u16)(*s - 32) * (u16)line;

        for (short b = 0; b < line; b++)
            for (short a = 0; a < 8; a++)
                ok &= !at(during, x + a, y + b) == !(letter[b] >> (7 - a) & 1);
    }
    return ok;
}

/* The folder above that one: what is in the list, with the sizes */
static int select_looks(void)
{
    static struct dta d;
    short x0 = (wide - 296) >> 1 & -8, rows = rez_now == 2 ? 10 : 9, high = rez_now == 2 ? 16 : 9;
    short list = line + 3 + line + 10, h = list + rows * high + 8 + line + 12, y0 = line + 3 + ((tall - line - 3 - h) >> 1);
    long old = Fgetdta();
    int ok = 1;

    snapshot = during;
    step(1, 'm', 0, 2, tall - 2);
    step(100, 'p', 0, 0, 0);
    key(K_UNDO);
    ok = select("A:\\FOLDER\\*.DAT", "") == 0 && written(x0 + 8, y0 + line + 8, "A:\\FOLDER\\*.DAT");
    Fsetdta(&d);
    for (short i = 2; i < rows; i++) {
        char want[14], size[8] = "       ";
        u16 n;

        nth_file(i - 2, want);
        copy(path, "A:\\FOLDER\\");
        copy(path + 10, want);
        ok &= Fsfirst(path, 0) == 0 && d.size < 65536;
        n = d.size;
        for (short k = 6; k == 6 || (n && k >= 0); k--) {
            u16 rest = n / 10;

            size[k] = '0' + n - rest * 10;
            n = rest;
        }
        ok &= written(x0 + 25, y0 + list + 1 + i * high + ((high - line) >> 1), want) &&
              written(x0 + 9 + 196 - 60, y0 + list + 1 + i * high + ((high - line) >> 1), size);
    }
    Fsetdta(old);
    return ok;
}

static int select_poor(void)
{
    long most = Malloc(-1L), all = Malloc(most);
    int ok = select("A:\\*.*", "SAME") == -1 && same(file, "SAME") && as_before();

    Mfree(all);
    all = Malloc(most - 8000);              /* enough for some names, not for the screen */
    ok &= select("A:\\*.*", "SAME") == -1 && as_before() && Malloc(-1L) == 8000;
    Mfree(all);
    return ok && Malloc(-1L) == most;
}

/* Results are shown at the end: the screen is what is tested. */
static struct { const char *name; int ok; } results[20];
static u16 n_results;

static void keep(const char *what, int ok)
{
    results[n_results].name = what;
    results[n_results++].ok = ok;
}

/* Called in user mode. */
void test_asking(void)
{
    u32 *room = (u32 *)Malloc(2 * 32000L + 256), *screen = (u32 *)Logbase();
    u32 noise = 0x2468ACE1;
    int ok;

    before = room;
    during = room + 8000;
    name = (char *)(room + 16000);
    date = name + 24;
    file = name + 48;
    path = name + 64;
    rez_now = Getrez();
    line = rez_now == 2 ? 16 : 8;
    wide = rez_now ? 640 : 320;
    tall = rez_now == 2 ? 400 : 200;
    n_steps = n_results = 0;
    Supexec(hook);
#ifndef PROGRAM
    ok = Supexec(critical) == -2;
#endif
    aes(10);
    mouse_to(100, 60);
    graf_mouse(256);
    for (u16 i = 0; i < 8000; i++)
        before[i] = screen[i] = noise = noise << 1 | ((noise >> 31 ^ noise >> 21) & 1);
    graf_mouse(257);
    keep("form_alert", alerts());
    keep("form_alert looks", alert_looks());
    keep("form_alert texts, form_error", alert_texts());
    keep("form_alert pointer", pointer_stays());
    keep("form_alert without memory", alert_poor());
#ifndef PROGRAM     /* drive A may be in use */
    keep("disk error asks", disk_error() && ok);
#endif
    keep("form_center", center());
    keep("form_do keys", by_keys());
    keep("form_do mouse", by_mouse());
    keep("form_dial", keeping());
    keep("form_keybd form_button", pieces());
    keep("graf_watchbox _slidebox", held());
#ifndef PROGRAM     /* these want the folders of the test disk */
    keep("fsel_exinput keys", select_keys());
    keep("fsel_exinput folders", select_folders());
    keep("fsel_exinput mouse", select_mouse());
    keep("fsel_exinput looks", select_looks());
    keep("fsel_exinput without memory", select_poor());
#endif
    aes(19);
    Supexec(unhook);
    Mfree(room);
    for (u16 i = 0; i < n_results; i++)
        check(results[i].name, results[i].ok);
}
