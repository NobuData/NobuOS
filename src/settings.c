/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS - the System Settings, in the first menu of every program.
 *
 * One table has all of them: from it come the form, the file, and what is standard.  Sections
 * are on the left, and what belongs to the chosen one on the right.  A change holds at once;
 * saving only decides whether it does after a restart, too.
 *
 *   Tab, Shift Tab      the next section, the one before
 *   up, down            another line
 *   left, right         change it; Space does, too, or takes the next choice
 *   Control S           save
 *   Return, Esc         done
 *
 * The form takes its memory when it is opened.  The file, NOBUOS.INF on the drive the system
 * has started from, is text; lines it does not know are skipped.  From a line that begins
 * with [ on it belongs to the desktop, which hands it to shel_put: see shell.c.
 */
#include "boot.h"
#include "../test/trap.h"
#include "../programs/objects.h"
#include "../programs/settings.h"
#include "aes.h"

struct settings settings;
u16 desktop_runs;                           /* shell.c: no other program is in front */

/* mouse.s: all 0 is what the controller says, unchanged */
extern u16 mouse_left, mouse_speed, mouse_more, mouse_rests[2];
extern u16 double_click;                    /* aes.c */

enum { CHECK, CHOICE, SLIDER, PENS, COLORS_OF, GUN, CLOCK, PROGRAM };
enum { LOW = 1, MEDIUM = 2, HIGH = 4, COLOR = LOW | MEDIUM, ALL = 7 };
enum { DESKTOP, MENUS, MOUSE, KEYBOARD, SCREEN, SOUND, TIME, DRIVES, STARTUP, SECTIONS };

struct row {
    u8 section, kind, id, where, most, standard;    /* where: in which resolutions */
    const char *key, *label, *names;        /* in the file; on the screen; what a choice offers */
};

static const char *const section_names[SECTIONS] = {
    "Desktop", "Menus", "Mouse", "Keyboard", "Screen", "Sound", "Date & time", "Drives", "Startup"
};

static const struct row rows[] = {
    { DESKTOP, PENS, S_PEN, LOW, 15, 8, "desk_low", "Color", 0 },
    { DESKTOP, PENS, S_PEN + 1, MEDIUM, 3, 3, "desk_medium", "Color", 0 },
    { DESKTOP, PENS, S_PEN + 2, HIGH, 1, 1, "desk_high", "Color", 0 },
    { DESKTOP, SLIDER, S_PATTERN, LOW, 7, 7, "pattern_low", "Pattern", 0 },
    { DESKTOP, SLIDER, S_PATTERN + 1, MEDIUM, 7, 7, "pattern_medium", "Pattern", 0 },
    { DESKTOP, SLIDER, S_PATTERN + 2, HIGH, 7, 4, "pattern_high", "Pattern", 0 },
    { DESKTOP, CHOICE, S_SORT, ALL, 3, 0, "sort", "Sort files", "By name|By kind|By size|By date" },
    { DESKTOP, CHECK, S_ASK, ALL, 1, 1, "ask", "Delete: ask", 0 },
    { MENUS, CHOICE, S_HOVER, ALL, 1, 0, "hover", "Open with", "A click|The mouse" },
    { MOUSE, SLIDER, S_SPEED, ALL, 6, 3, "speed", "Speed", 0 },
    { MOUSE, SLIDER, S_ACCELERATION, ALL, 4, 0, "acceleration", "Accel", 0 },
    { MOUSE, SLIDER, S_DOUBLE, ALL, 4, 3, "double_click", "Doubleclick", 0 },
    { MOUSE, CHOICE, S_LEFT_HAND, ALL, 1, 0, "left_hand", "Main button", "Left|Right" },
    { KEYBOARD, SLIDER, S_DELAY, ALL, 8, 2, "delay", "Repeat after", 0 },
    { KEYBOARD, SLIDER, S_REPEAT, ALL, 5, 4, "repeat", "How fast", 0 },
    { KEYBOARD, CHECK, S_CLICK, ALL, 1, 0, "click", "Click", 0 },
    { SCREEN, CHOICE, S_REZ, COLOR, 1, 0, "resolution", "Resolution", "Low|Medium" },
    { SCREEN, CHOICE, S_60HZ, COLOR, 1, 1, "hertz", "Frequency", "50 Hz|60 Hz" },
    { SCREEN, COLORS_OF, 0, COLOR, 15, 0, 0, "Colors", 0 },
    { SCREEN, GUN, 0, COLOR, 15, 0, 0, "Red", 0 },
    { SCREEN, GUN, 1, COLOR, 15, 0, 0, "Green", 0 },
    { SCREEN, GUN, 2, COLOR, 15, 0, 0, "Blue", 0 },
    { SCREEN, CHECK, S_INVERSE, HIGH, 1, 0, "inverse", "Dark Mode", 0 },
    { SOUND, SLIDER, S_VOLUME, ALL, 20, 20, "volume", "Volume", 0 },
    { SOUND, CHECK, S_BELL, ALL, 1, 1, "bell", "Bell", 0 },
    { TIME, CLOCK, 0, ALL, 119, 0, 0, "Year", 0 },
    { TIME, CLOCK, 1, ALL, 12, 0, 0, "Month", 0 },
    { TIME, CLOCK, 2, ALL, 31, 0, 0, "Day", 0 },
    { TIME, CLOCK, 3, ALL, 23, 0, 0, "Hour", 0 },
    { TIME, CLOCK, 4, ALL, 59, 0, 0, "Minute", 0 },
    { TIME, CHECK, S_12H, ALL, 1, 0, "hours12", "Hours", 0 },
    { DRIVES, CHOICE, S_STEP, ALL, 3, 3, "step", "Floppy steps", "6 ms|12 ms|2 ms|3 ms" },
    { DRIVES, CHECK, S_VERIFY, ALL, 1, 1, "verify", "Read back", 0 },
    { STARTUP, CHECK, S_AUTO, ALL, 1, 1, "auto", "AUTO folder", 0 },
    { STARTUP, CHECK, S_ACCESSORIES, ALL, 1, 1, "accessories", "Accessories", 0 },
    { STARTUP, PROGRAM, 0, ALL, 0, 0, 0, "Program", 0 },
};
enum { ROWS = sizeof rows / sizeof *rows };

static u8 rez(void) { return REG8(0x44C); }

/* ------------------------------------------------------------ what they do --- */

/* The volume of everything goes to the sound chip bit by bit; it says when it is done. */
static void volume(u16 v)
{
    volatile u16 *data = (volatile u16 *)0xFFFF8922, *mask = (volatile u16 *)0xFFFF8924;

    for (u16 i = 0; i < 2000 && *mask != 0x7FF; i++)
        ;
    *mask = 0x7FF;
    *data = 0x4C0 | v * 2;                  /* chip 2, main volume, 0 to 40 */
}

/* One of them holds from now on. */
static void apply(short id)
{
    static const u8 speeds[7] = { 3, 4, 6, 8, 12, 16, 24 };     /* eighths */
    const u8 *v = settings.value;
    u8 bits = REG8(0x484) & ~5;

    switch (id) {
    case S_HOVER:
        menu_click(!v[S_HOVER], 1);
        break;
    case S_SPEED:
    case S_ACCELERATION:
        mouse_more = v[S_ACCELERATION];
        mouse_rests[0] = mouse_rests[1] = 0;
        mouse_speed = v[S_SPEED] == 3 && !v[S_ACCELERATION] ? 0 : speeds[v[S_SPEED]];
        break;
    case S_DOUBLE:
        double_click = v[S_DOUBLE];
        break;
    case S_LEFT_HAND:
        mouse_left = v[S_LEFT_HAND];
        break;
    case S_DELAY:
    case S_REPEAT:
        Kbrate((v[S_DELAY] + 1) * 5, 6 - v[S_REPEAT]);
        break;
    case S_CLICK:
    case S_BELL:
        REG8(0x484) = bits | v[S_CLICK] | v[S_BELL] << 2;
        break;
    case S_60HZ:
        REG8(0xFFFF820A) = (REG8(0xFFFF820A) & ~2) | (v[S_60HZ] ? 0 : 2);
        break;
    case S_INVERSE:
        set_palette();
        break;
    case S_VOLUME:
        volume(v[S_VOLUME]);
        break;
    case S_STEP:
        *(volatile u16 *)0x440 = v[S_STEP];
        break;
    case S_VERIFY:
        *(volatile u16 *)0x444 = v[S_VERIFY];
        break;
    }
}

/* void settings_apply(void): all of them hold.  The resolution is changed by the shell. */
void settings_apply(void)
{
    for (short id = 0; id < S_COUNT; id++)
        apply(id);
}

/* int settings_set(short which, u16 v): a program changes a setting, the only way it may.
   which: one of enum setting, or SET_COLOR + n, or SET_MEDIUM + n; see programs/settings.h.
   It holds at once, as in the System Settings, but only the user saves it.
   -> 1 if it holds now; 0 if there is no such setting, the value cannot be, or it is the
   resolution, which only the user changes. */
int settings_set(short which, u16 v)
{
    if (which >= SET_COLOR) {
        short n = which & 0xFF;

        if (v > 0xFFF || (which & ~0xFF) > SET_MEDIUM || n >= ((which & ~0xFF) == SET_COLOR ? 16 : 4))
            return 0;
        *((which & ~0xFF) == SET_COLOR ? &settings.colors[n] : &settings.medium[n]) = v;
        set_palette();
        return 1;
    }
    for (short i = 0; i < ROWS; i++) {
        const struct row *r = &rows[i];

        if (!r->key || r->id != which)
            continue;
        if (which == S_REZ || v > r->most)
            return 0;
        if (settings.value[which] == v)
            return 1;
        settings.value[which] = v;
        apply(which);
        if (which < S_SORT) {               /* the background */
            if (desktop_runs && front()) {
                short message[8] = { SETTINGS_CHANGED, 0, 0, 0, 0, 0, 0, 0 };

                post(front(), message);
            } else {
                wind_refresh(0, 0, 640, 400);
            }
        }
        return 1;
    }
    return 0;
}

/* The colors as they come from the ROM */
static void standard_colors(void)
{
    static const u16 colors[16] = {
        0xFFF, 0xD33, 0x293, 0xEB3, 0x36C, 0x94B, 0x2AB, 0xCCC,
        0x777, 0xF99, 0x9D9, 0xFE9, 0x9BF, 0xD9E, 0x9DE, 0x000 };
    static const u16 medium[4] = { 0xFFF, 0x36C, 0xCCC, 0x000 };

    for (short i = 0; i < 16; i++)
        settings.colors[i] = colors[i];
    for (short i = 0; i < 4; i++)
        settings.medium[i] = medium[i];
}

/* void settings_init(void): what is standard; nothing is changed in the machine yet */
void settings_init(void)
{
    settings.size = sizeof settings;
    for (short i = 0; i < ROWS; i++)
        if (rows[i].key)
            settings.value[rows[i].id] = rows[i].standard;
    standard_colors();
    settings.start[0] = 0;
}

/* ---------------------------------------------------------------- the file --- */

enum { MOST_TEXT = 1400 };

static char *append(char *to, const char *from)
{
    while (*from)
        *to++ = *from++;
    return to;
}

static char *append_number(char *to, u16 n)
{
    if (n > 9)
        to = append_number(to, n / 10);
    *to++ = '0' + n % 10;
    return to;
}

static char *append_colors(char *to, const char *key, const u16 *c, short n)
{
    to = append(to, key);
    while (n--) {
        for (short shift = 8; shift >= 0; shift -= 4)
            *to++ = "0123456789ABCDEF"[*c >> shift & 15];
        c++;
        *to++ = n ? ',' : '\r';
    }
    *to++ = '\n';
    return to;
}

/* If the line at s begins with this key, what comes after the = */
static const char *after(const char *s, const char *key)
{
    while (*key && *s == *key)
        s++, key++;
    return !*key && *s == '=' ? s + 1 : 0;
}

static void read_colors(const char *s, u16 *c, short n)
{
    while (n--) {
        u16 color = 0;

        for (short i = 0; i < 3; i++, s++) {
            char d = *s;

            if (d >= '0' && d <= '9')
                d -= '0';
            else if (d >= 'A' && d <= 'F')
                d -= 'A' - 10;
            else
                return;
            color = color << 4 | d;
        }
        *c++ = color;
        if (*s++ != ',')
            return;
    }
}

static void read_line(const char *s)
{
    const char *v;

    for (short i = 0; i < ROWS; i++) {
        const struct row *r = &rows[i];
        u16 n = 0;

        if (!r->key || !(v = after(s, r->key)) || *v < '0' || *v > '9')
            continue;
        for (; *v >= '0' && *v <= '9' && n < 1000; v++)
            n = n * 10 + *v - '0';
        if (n <= r->most)
            settings.value[r->id] = n;
        return;
    }
    if ((v = after(s, "colors")))
        read_colors(v, settings.colors, 16);
    else if ((v = after(s, "medium")))
        read_colors(v, settings.medium, 4);
    else if ((v = after(s, "start"))) {
        short n = 0;

        while (v[n] > ' ' && n < 63) {
            settings.start[n] = v[n];
            n++;
        }
        settings.start[n] = 0;
    }
}

static const char file_name[] = "A:\\NOBUOS.INF";

static void name_file(char to[16])
{
    append(to, file_name)[0] = 0;
    to[0] += *(volatile u16 *)0x446;        /* _bootdev */
}

/* void settings_load(void): from the file on the boot drive, if there is one */
void settings_load(void)
{
    char name[16], *text, *s;
    long file, n;

    name_file(name);
    file = Fopen(name, 0);
    if (file < 0)
        return;
    text = (char *)Malloc((long)MOST_TEXT + SHELL_KEPT + 1);
    if (text) {
        n = Fread(file, (long)MOST_TEXT + SHELL_KEPT, text);
        text[n < 0 ? 0 : n] = 0;
        for (s = text; *s;) {
            if (*s == '[') {                /* the rest is the desktop's */
                char *kept = shell_kept();

                for (u16 i = 0; kept && i < SHELL_KEPT - 1 && (kept[i] = s[i]); i++)
                    kept[i + 1] = 0;
                break;
            }
            read_line(s);
            while (*s && *s++ != '\n')
                ;
        }
        Mfree(text);
    }
    Fclose(file);
}

/* 0 or an error */
static long save(void)
{
    char name[16], *text = (char *)Malloc((long)MOST_TEXT + SHELL_KEPT), *to = text;
    const char *kept = shell_kept();
    long file, r, n;

    if (!text)
        return -39;
    to = append(to, "# NobuOS System Settings\r\n");
    for (short i = 0; i < ROWS; i++)
        if (rows[i].key) {
            to = append(to, rows[i].key);
            *to++ = '=';
            to = append(append_number(to, settings.value[rows[i].id]), "\r\n");
        }
    to = append_colors(to, "colors=", settings.colors, 16);
    to = append_colors(to, "medium=", settings.medium, 4);
    to = append(append(append(to, "start="), settings.start), "\r\n");
    if (kept && kept[0] == '[')             /* what the desktop has open */
        for (u16 i = 0; i < SHELL_KEPT && kept[i]; i++)
            *to++ = kept[i];
    n = to - text;
    name_file(name);
    file = r = Fcreate(name, 0);
    if (file >= 0) {
        r = Fwrite(file, n, text);
        if (r >= 0)
            r = r == n ? 0 : -1000;         /* no room */
        n = Fclose(file);
        if (!r)
            r = n;
        if (r == -1000)
            Fdelete(name);
    }
    Mfree(text);
    return r;
}

/* ---------------------------------------------------------------- the form --- */

enum { ROOT, TITLE, STANDARD, SAVE, DONE, OBJECTS };
enum { W = 312, SIDE = 112, CONTROL = 214, CONTROL_W = 92, LINES = 9 };

/* All that the open form needs */
static struct ui {
    struct object tree[OBJECTS], menu[6];
    struct text_info title;
    struct below below;
    short x, y, high;                       /* the lines: where they begin, and their height */
    short section, line, n, pen;            /* line: the one the keys change; pen: the one being mixed */
    u8 shown[LINES], at[LINES];             /* which rows, and in which line of the form */
    char items[72], path[128], file[14];
    short background, new_rez;              /* changed since it was opened */
} *ui;

static short pens(void) { return rez() == 0 ? 16 : rez() == 1 ? 4 : 2; }

/* The hardware's number of a pen, and its color */
static u16 *color_of(short pen)
{
    static const u8 low[16] = { 0, 15, 1, 2, 4, 6, 3, 5, 7, 8, 9, 10, 12, 14, 11, 13 }, medium[4] = { 0, 3, 1, 2 };

    return rez() ? &settings.medium[medium[pen]] : &settings.colors[low[pen]];
}

static void date_parts(u16 part[5])
{
    u16 date = Tgetdate(), time = Tgettime();

    part[0] = date >> 9;
    part[1] = date >> 5 & 15;
    part[2] = date & 31;
    part[3] = time >> 11;
    part[4] = time >> 5 & 63;
}

static short value_of(const struct row *r)
{
    u16 part[5];

    switch (r->kind) {
    case COLORS_OF:
        return ui->pen;
    case GUN:
        return *color_of(ui->pen) >> (8 - 4 * r->id) & 15;
    case CLOCK:
        date_parts(part);
        return part[r->id];
    case PROGRAM:
        return settings.start[0] != 0;
    }
    return r->id == S_REZ && !ui->new_rez ? rez() : settings.value[r->id];
}

/* The part of names between two | */
static short part_of(const char *names, short n, const char **from)
{
    short length = 0;

    for (; n; names++)
        n -= *names == '|';
    *from = names;
    while (names[length] && names[length] != '|')
        length++;
    return length;
}

/* An arrow in the middle of 8 x 8 pixels */
static const u16 arrow_down[8] = { 0, 0, 0xFE00, 0x7C00, 0x3800, 0x1000, 0, 0 };
static const u16 arrow_left[8] = { 0x0400, 0x0C00, 0x1C00, 0x3C00, 0x1C00, 0x0C00, 0x0400, 0 };
static const u16 arrow_right[8] = { 0x4000, 0x6000, 0x7000, 0x7800, 0x7000, 0x6000, 0x4000, 0 };

static void frame(short x, short y, short w, short h, u16 pen, u16 inside)
{
    aes_rect(x, y, w, h, pen, SOLID, REPLACE);
    aes_rect(x + 1, y + 1, w - 2, h - 2, inside, SOLID, REPLACE);
}

static void draw_control(const struct row *r, short x, short y, short h)
{
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    short v = value_of(r), text_y = y + ((h - line_height()) >> 1), n = 0, w = CONTROL_W;
    const char *s = 0;
    char number[8];

    switch (r->kind) {
    case CHECK:                             /* a switch */
        if (r->id == S_12H) {               /* between two: 12 on the left, 24 on the right */
            draw_letters(x, text_y, "12", 2, 1, OVER);
            draw_letters(x + 52, text_y, "24", 2, 1, OVER);
            x += 22;
            v = !v;
        }
        aes_rect(x, y + (h >> 1) - 5, 24, 10, 1, SOLID, REPLACE);
        aes_rect(x + 1, y + (h >> 1) - 4, 22, 8, v ? accent_pen() : 0, SOLID, REPLACE);
        frame(v ? x + 14 : x, y + (h >> 1) - 5, 10, 10, 1, 0);
        break;
    case SLIDER:
    case GUN:
        n = divide((u32)(u16)v * (u16)(w - 8), r->most);
        aes_rect(x, y + (h >> 1) - 1, w, 3, 1, 3, REPLACE);
        aes_rect(x, y + (h >> 1) - 1, n, 3, accent_pen(), SOLID, REPLACE);
        frame(x + n, y + (h >> 1) - 5, 8, 11, 1, accent_pen());
        break;
    case PENS:
    case COLORS_OF:
        w = pens() == 16 ? 11 : 22;
        for (short pen = 0; pen < pens(); pen++) {
            short at = x + (pen & 7) * w, top = y + (pen & 8 ? h : 0);

            aes_rect(at, top, w, h, pen == v ? 1 : 0, SOLID, REPLACE);
            aes_rect(at + 1, top + 1, w - 2, h - 2, pen == v ? 0 : 1, SOLID, REPLACE);
            aes_rect(at + 2, top + 2, w - 4, h - 4, pen, SOLID, REPLACE);
        }
        break;
    case CLOCK:
        frame(x, y, w, h, 1, 0);
        one_color(x + 4, y + ((h - 7) >> 1), 16, 7, arrow_left, 1, 0, 0, 1);
        one_color(x + w - 11, y + ((h - 7) >> 1), 16, 7, arrow_right, 1, 0, 0, 1);
        s = number;
        if (r->id == 1) {
            s = months + (v - 1) * 3;
            n = 3;
        } else {
            char *to = number;

            if (r->id == 3 && settings.value[S_12H]) {
                to = append(append_number(to, v % 12 ? v % 12 : 12), v < 12 ? " AM" : " PM");
            } else {
                if (r->id == 4 && v < 10)
                    *to++ = '0';
                to = append_number(to, r->id ? v : v + 1980);
            }
            *to = 0;
            n = text_length(number);
        }
        draw_letters(x + ((w - n * 8) >> 1), text_y, s, n, 1, OVER);
        break;
    case CHOICE:
    case PROGRAM:
        frame(x, y, w, h, 1, 0);
        one_color(x + w - 11, y + ((h - 7) >> 1), 16, 8, arrow_down, 1, 0, 0, 1);
        if (r->kind == CHOICE) {
            n = part_of(r->names, v, &s);
        } else if (v) {
            s = settings.start;
            for (const char *p = s; *p; p++)
                if (*p == '\\' || *p == ':')
                    s = p + 1;
            n = text_length(s);
            if (n > 9)
                n = 9;
        } else {
            s = "None";
            n = 4;
        }
        draw_letters(x + 4, text_y, s, n, 1, OVER);
    }
}

/* Line k of the section: its name, and what can be changed */
static void draw_line(short k)
{
    const struct row *r = &rows[ui->shown[k]];
    short y = ui->y + ui->at[k] * ui->high, in = (ui->high - line_height()) >> 1, x = ui->tree[ROOT].x;
    short tall = r->kind == PENS || r->kind == COLORS_OF ? 2 * ui->high : ui->high;

    aes_hide();
    aes_rect(x + SIDE, y, W - SIDE, tall, 0, SOLID, REPLACE);
    if (k == ui->line)                      /* the keys are for this one */
        aes_rect(x + SIDE, y + 1, 2, ui->high - 2, accent_pen(), SOLID, REPLACE);
    draw_letters(x + SIDE + 5, y + in, r->label, text_length(r->label), 1, OVER);
    draw_control(r, x + CONTROL, y + 1, ui->high - 2);
    aes_show(1);
}

static void draw_section(short n)
{
    short y = ui->y + n * ui->high, x = ui->tree[ROOT].x;
    u16 on = n == ui->section;

    aes_rect(x, y, SIDE - 6, ui->high, on ? accent_pen() : rez() ? 0 : 8, SOLID, REPLACE);
    draw_letters(x + 6, y + ((ui->high - line_height()) >> 1), section_names[n], text_length(section_names[n]), on ? 0 : 1, OVER);
}

/* Another section */
static void show_section(short n)
{
    short was = ui->section, line = 0, x = ui->tree[ROOT].x;

    ui->section = n;
    ui->line = ui->n = 0;
    for (short i = 0; i < ROWS; i++)
        if (rows[i].section == n && rows[i].where >> rez() & 1) {
            ui->shown[ui->n] = i;
            ui->at[ui->n++] = line++;
            line += rows[i].kind == PENS || rows[i].kind == COLORS_OF;
        }
    aes_hide();
    draw_section(was);
    draw_section(n);
    aes_rect(x + SIDE, ui->y, W - SIDE, LINES * ui->high, 0, SOLID, REPLACE);
    for (short k = 0; k < ui->n; k++)
        draw_line(k);
    aes_show(1);
}

/* The button to save has said so, and now there is something new. */
static void not_saved(int yes)
{
    const char *s = yes ? "Save" : "Saved";

    if (ui->tree[SAVE].spec == (long)s)
        return;
    ui->tree[SAVE].spec = (long)s;
    objc_draw(ui->tree, SAVE, 0);
}

static void set_clock(short id, short v)
{
    u16 part[5], date;

    date_parts(part);
    part[id] = v;
    if (id < 3) {
        do                                  /* not every month has a 31st */
            date = part[0] << 9 | part[1] << 5 | part[2];
        while (Tsetdate(date) && --part[2]);
    } else {
        Tsettime(part[3] << 11 | part[4] << 5);
    }
}

/* Something gets another value, and it holds at once. */
static void change(short k, short v)
{
    const struct row *r = &rows[ui->shown[k]];

    if (v < 0 || v > r->most || v == value_of(r))
        return;
    switch (r->kind) {
    case COLORS_OF:
        ui->pen = v;
        break;
    case GUN: {
        u16 *c = color_of(ui->pen), shift = 8 - 4 * r->id;

        *c = (*c & ~(15 << shift)) | v << shift;
        set_palette();
        break;
    }
    case CLOCK:
        set_clock(r->id, v);
        break;
    default:
        settings.value[r->id] = v;
        if (r->id < S_SORT)
            ui->background = 1;
        if (r->id == S_REZ)
            ui->new_rez = 1;
        apply(r->id);
        if (r->id == S_VOLUME || (r->id == S_BELL && v))
            Cconout(7);
    }
    if (r->kind != COLORS_OF && r->kind != CLOCK)
        not_saved(1);
    draw_line(k);
    if (r->kind == COLORS_OF || r->kind == CLOCK || r->id == S_12H)
        for (short i = 0; i < ui->n; i++)   /* others depend on it */
            if (i != k && rows[ui->shown[i]].kind >= GUN && rows[ui->shown[i]].kind <= CLOCK)
                draw_line(i);
}

/* One more or one less; a date goes round. */
static void step(short k, short by)
{
    const struct row *r = &rows[ui->shown[k]];
    short v = value_of(r) + by;

    if (r->kind == CLOCK) {
        short least = r->id == 1 || r->id == 2;

        v = v > r->most ? least : v < least ? r->most : v;
    } else if (r->kind == CHECK) {
        v = r->id == S_12H ? by < 0 : by > 0;
    }
    change(k, v);
}

/* What can be chosen, in a menu below it.  -> the number, or -1 */
static short choose(const char *names, short now, short x, short y)
{
    struct popup m = { ui->menu, 0, 1, 0, 0 }, chosen;
    char *to = ui->items;
    short line = line_height(), n = 0, widest = 0, more = 1;

    for (; more; n++) {
        const char *from;
        short length = part_of(names, n, &from);
        struct object *o = &ui->menu[n + 1];

        more = from[length];
        *o = (struct object){ -1, -1, -1, G_STRING, 0, n == now ? CHECKED : 0, (long)to, 0, n * line, 0, line };
        to = append(to, "  ");
        for (short i = 0; i < length; i++)
            *to++ = from[i];
        *to++ = 0;
        if (length > widest)
            widest = length;
    }
    ui->menu[0] = (struct object){ -1, -1, -1, G_BOX, 0, 0, BOX_SPEC(0, -1, COLORS(1, 1, 0, 0, 0)), 0, 0, (widest + 3) * 8, n * line };
    for (short i = 1; i <= n; i++) {
        ui->menu[i].w = (widest + 3) * 8;
        objc_add(ui->menu, 0, i);
    }
    ui->menu[n].flags = LASTOB;
    n = menu_popup(&m, x, y, &chosen) ? chosen.item - 1 : -1;
    set_clip(0, 0, 640, 400);
    return n;
}

static void choose_program(void)
{
    short button = 0, n = 0, last = 0;

    append(ui->path, settings.start[0] ? settings.start : "A:\\")[0] = 0;
    if (!settings.start[0])
        ui->path[0] += *(volatile u16 *)0x446;
    for (; ui->path[n]; n++)
        if (ui->path[n] == '\\')
            last = n + 1;
    append(ui->file, settings.start[0] ? ui->path + last : "")[0] = 0;
    append(ui->path + last, "*.*")[0] = 0;
    fsel_input(ui->path, ui->file, "Start with", &button);
    set_clip(0, 0, 640, 400);
    if (!button || !ui->file[0])
        return;
    for (n = last = 0; ui->path[n]; n++)
        if (ui->path[n] == '\\')
            last = n + 1;
    if (last + text_length(ui->file) > 63) {
        form_alert(1, "[1][It is too deep in folders|to be started from here.][ OK ]");
        return;
    }
    append(ui->path + last, ui->file)[0] = 0;
    append(settings.start, ui->path)[0] = 0;
}

/* Space, or a click on one that has no parts.  A menu needs the mouse, so with keys the next
   choice comes at once. */
static void use(short k, int keys)
{
    const struct row *r = &rows[ui->shown[k]];
    short x = ui->tree[ROOT].x + CONTROL, y = ui->y + ui->at[k] * ui->high + ui->high, v = value_of(r);

    if (r->kind == CHECK) {
        change(k, !v);
    } else if (r->kind == CHOICE) {
        if (r->id == S_REZ && !desktop_runs)
            form_alert(1, "[1][The resolution can only be|changed on the desktop.][ OK ]");
        else
            change(k, !keys ? choose(r->names, v, x, y) : v < r->most ? v + 1 : 0);
    } else if (r->kind == PROGRAM) {
        v = keys ? !v : choose("None|Choose...", v, x, y);
        if (v < 0)
            return;
        if (v)
            choose_program();
        else
            settings.start[0] = 0;
        not_saved(1);
        draw_line(k);
    }
}

/* Another line for the keys */
static void go_to(short k)
{
    short was = ui->line;

    if (k < 0 || k >= ui->n || k == was)
        return;
    ui->line = k;
    draw_line(was);
    draw_line(k);
}

/* The mouse is on what line k changes, at x. */
static void press(short k, short x, short y)
{
    const struct row *r = &rows[ui->shown[k]];
    short my = y, w = CONTROL_W - 8, left = ui->tree[ROOT].x + CONTROL;

    if (r->kind == SLIDER || r->kind == GUN) {
        short down;

        do {
            short at = x - left - 4;

            at = at < 0 ? 0 : at > w ? w : at;
            change(k, divide((u32)(u16)at * r->most + (w >> 1), w));
            down = mouse_held(&x, &my);
        } while (down);
    } else if (r->kind == PENS || r->kind == COLORS_OF) {
        short pen = divide((u16)(x - left), pens() == 16 ? 11 : 22);

        if (pen > 7)
            pen = 7;
        if (y >= ui->y + (ui->at[k] + 1) * ui->high)
            pen += 8;
        if (pen < pens())
            change(k, pen);
    } else if (r->kind == CLOCK) {
        short by = x < left + (CONTROL_W >> 1) ? -1 : 1;
        u32 next = REG32(0x4BA) + 80;       /* held: again, after a moment */

        do {
            step(k, by);
            while ((long)(REG32(0x4BA) - next) < 0)
                if (!mouse_held(&x, &my))
                    return;
            next = REG32(0x4BA) + 14;
        } while (seen & 1);
    } else {
        mouse_up();
        use(k, 0);
    }
}

/* This section as it was in the ROM; the clock stays. */
static void standard(void)
{
    for (short k = 0; k < ui->n; k++) {
        const struct row *r = &rows[ui->shown[k]];

        if (r->key && !(r->id == S_REZ && !desktop_runs))
            change(k, r->standard);
        if (r->kind == PROGRAM)
            settings.start[0] = 0;
        if (r->kind == COLORS_OF) {
            standard_colors();
            set_palette();
        }
    }
    not_saved(1);
    show_section(ui->section);
}

static void save_now(void)
{
    long r = save();

    set_clip(0, 0, 640, 400);
    if (!r)
        not_saved(0);
    else if (r == -1000 || r == -36)
        form_alert(1, "[1][There is no room for them|on the disk.][ OK ]");
    else if (r < -17)
        form_alert(1, "[1][They could not be saved.][ OK ]");
}

static void button(short n, const char *text, short x, short y, short w, short h, u16 flags)
{
    ui->tree[n] = (struct object){ -1, -1, -1, G_BUTTON, SELECTABLE | EXIT | flags, 0, (long)text, x, y, w, h };
    objc_add(ui->tree, ROOT, n);
}

static void build(void)
{
    short line = line_height(), y;

    ui->high = line == 16 ? 24 : 14;
    y = line + 5 + LINES * ui->high + 5;
    ui->tree[ROOT] = (struct object){ -1, -1, -1, G_BOX, 0, OUTLINED, BOX_SPEC(0, 0, COLORS(1, 1, 0, 7, 0)), 0, 0, W, y + line + 9 };
    ui->title = (struct text_info){ (char *)"System Settings", (char *)"", (char *)"", 3, 0, 2, COLORS(accent_pen(), 0, 0, 7, accent_pen()), 0, 0, 16, 1 };
    ui->tree[TITLE] = (struct object){ -1, -1, -1, G_BOXTEXT, 0, 0, (long)&ui->title, 0, 0, W, line + 3 };
    objc_add(ui->tree, ROOT, TITLE);
    button(STANDARD, "Defaults", SIDE + 5, y, 76, line + 4, 0);
    button(SAVE, "Save", SIDE + 87, y, 52, line + 4, 0);
    button(DONE, "OK", SIDE + 147, y, 44, line + 4, DEFAULT | LASTOB);
}

/* void settings_open(void): the form, until the user is done with it.  menu.c calls it for the
   program in front, which waits meanwhile. */
void settings_open(void)
{
    static short last_section;
    short area[4], done = 0, side;
    u16 pointer[43];
    int changed;

    if (ui || !(ui = (struct ui *)Malloc((long)sizeof *ui)))
        return;
    build();
    form_center(ui->tree, area);
    if (!below_save(&ui->below, area, 0, 0, 1)) {
        Mfree(ui);
        ui = 0;
        return;
    }
    ui->y = ui->tree[ROOT].y + line_height() + 5;
    ui->section = last_section;
    ui->pen = ui->background = ui->new_rez = 0;
    ask_begin();
    pointer_borrow(pointer);
    set_clip(0, 0, 640, 400);
    objc_draw(ui->tree, ROOT, 8);
    aes_hide();
    side = ui->y - 2 - ui->tree[ROOT].y;
    if (!rez())
        aes_rect(ui->tree[ROOT].x, ui->y - 2, SIDE - 6, ui->tree[ROOT].h - side, 8, SOLID, REPLACE);
    aes_rect(ui->tree[ROOT].x + SIDE - 6, ui->y - 2, 1, ui->tree[ROOT].h - side, 1, SOLID, REPLACE);
    for (short n = 0; n < SECTIONS; n++)
        draw_section(n);
    aes_show(1);
    show_section(ui->section);
    while (!done) {
        struct wait w;

        w.what = KEY | BUTTON;
        w.clicks = w.mask = w.state = 1;
        if (wait_for(&w) & KEY) {
            short scan = w.key >> 8;
            char c = w.key;

            set_clip(0, 0, 640, 400);
            if (c == 13 || c == 27 || w.key == 0x6100)
                done = 1;
            else if (scan == 0x0F)
                show_section(shift_keys() & 3 ? (ui->section ? ui->section - 1 : SECTIONS - 1)
                                              : ui->section < SECTIONS - 1 ? ui->section + 1 : 0);
            else if (scan == 0x48 || scan == 0x50)
                go_to(ui->line + (scan == 0x48 ? -1 : 1));
            else if (scan == 0x4B || scan == 0x4D) {
                if (rows[ui->shown[ui->line]].id == S_REZ && rows[ui->shown[ui->line]].kind == CHOICE && !desktop_runs)
                    use(ui->line, 1);       /* it says why not */
                else
                    step(ui->line, scan == 0x4B ? -1 : 1);
            } else if (c == ' ')
                use(ui->line, 1);
            else if (c == 19)
                save_now();
        } else {
            short n = objc_find(ui->tree, ROOT, 8, w.x, w.y), x = w.x - ui->tree[ROOT].x, y = w.y - ui->y;

            set_clip(0, 0, 640, 400);
            if (n < 0) {
                Cconout(7);
            } else if (n >= STANDARD) {
                if (graf_watchbox(ui->tree, n, SELECTED, 0)) {
                    if (n == STANDARD)
                        standard();
                    else if (n == SAVE)
                        save_now();
                    else
                        done = 1;
                    if (!done)
                        objc_change(ui->tree, n, 0, 1);
                }
            } else if (y >= 0 && y < LINES * ui->high) {
                y = divide((u16)y, ui->high);
                if (x < SIDE - 6) {
                    if (y != ui->section)
                        show_section(y);
                } else {
                    for (n = ui->n - 1; n > 0 && ui->at[n] > y; n--)
                        ;
                    if (y <= ui->at[n] + (rows[ui->shown[n]].kind == PENS || rows[ui->shown[n]].kind == COLORS_OF)) {
                        go_to(n);
                        if (x >= CONTROL)
                            press(n, w.x, w.y);
                    }
                }
            }
            mouse_up();
        }
    }
    last_section = ui->section;
    changed = ui->background || (ui->new_rez && settings.value[S_REZ] != rez());
    below_back(&ui->below);
    pointer_return(pointer);
    ask_end();
    Mfree(ui);
    ui = 0;
    if (changed && desktop_runs && front()) {
        short message[8] = { SETTINGS_CHANGED, 0, 0, 0, 0, 0, 0, 0 };

        post(front(), message);
    } else if (changed) {
        wind_refresh(0, 0, 640, 400);
    }
}
