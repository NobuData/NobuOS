/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS tests - keyboard and console, in whatever resolution is showing.
 *
 * The console is checked against a model: random text and VT52 codes go both
 * to Bconout and to a grid of cells kept here, and then every cell on the
 * screen is compared with what the grid says it should look like.
 */
#include "../src/boot.h"
#include "trap.h"

#define Bconstat(d)    T_ww(13, 1, d)
#define Bconin(d)      T_ww(13, 2, d)
#define Bconout(d, c)  T_www(13, 3, d, c)
#define Bcostat(d)     T_ww(13, 8, d)
#define Kbshift(m)     T_ww(13, 11, m)
#define Kbrate(d, r)   T_www(14, 35, d, r)
#define Kbdvbase()     T_w(14, 34)
#define Iorec(d)       T_ww(14, 14, d)
#define Cconin()       T_w(1, 1)
#define Crawio(c)      T_ww(1, 6, c)
#define Cconrs(b)      T_wl(1, 10, b)

extern void check(const char *name, int ok);

/* ------------------------------------------------------------ console --- */

struct cell { u8 ch, fg, bg, pad; };
#define grid (*(struct cell (*)[25][80])0x3A000UL)    /* free memory, to keep the variables small */
static short col, row, save_col, save_row;
static u16 cols, planes, fg, bg, reversed, wrap;
static u32 noise;

static u16 below(u16 n)
{
    noise ^= noise << 13;
    noise ^= noise >> 17;
    noise ^= noise << 5;
    return (u32)(u16)noise * n >> 16;
}

static void blank(short r, short from, short to)
{
    for (short c = from; c <= to; c++) {
        grid[r][c].ch = ' ';
        grid[r][c].fg = grid[r][c].bg = bg;
    }
}

static void shift_rows(short from, short to)
{
    /* row `from` goes, everything up to `to` closes up; to < from opens one */
    short step = to > from ? 1 : -1;

    for (short r = from; r != to; r += step)
        for (u16 c = 0; c < cols; c++)
            grid[r][c] = grid[r + step][c];
    blank(to, 0, cols - 1);
}

static void model_feed(void)
{
    if (row < 24)
        row++;
    else
        shift_rows(0, 24);
}

static void model_char(u8 ch)
{
    grid[row][col].ch = ch;
    grid[row][col].fg = reversed ? bg : fg;
    grid[row][col].bg = reversed ? fg : bg;
    if (col < (short)cols - 1) {
        col++;
    } else if (wrap) {
        col = 0;
        model_feed();
    }
}

static void model_escape(u8 code)
{
    short last = cols - 1;

    switch (code) {
    case 'A': if (row) row--; break;
    case 'B': if (row < 24) row++; break;
    case 'C': if (col < last) col++; break;
    case 'D': if (col) col--; break;
    case 'E': for (short r = 0; r < 25; r++) blank(r, 0, last); /* fall through */
    case 'H': row = col = 0; break;
    case 'I': if (row) row--; else shift_rows(24, 0); break;
    case 'J': for (short r = row + 1; r < 25; r++) blank(r, 0, last); /* fall through */
    case 'K': blank(row, col, last); break;
    case 'L': col = 0; shift_rows(24, row); break;
    case 'M': col = 0; shift_rows(row, 24); break;
    case 'd': for (short r = 0; r < row; r++) blank(r, 0, last); /* fall through */
    case 'o': blank(row, 0, col); break;
    case 'j': save_col = col; save_row = row; break;
    case 'k': col = save_col; row = save_row; break;
    case 'l': blank(row, 0, last); col = 0; break;
    case 'p': reversed = 1; break;
    case 'q': reversed = 0; break;
    case 'v': wrap = 1; break;
    case 'w': wrap = 0; break;
    }
}

static int screen_matches(void)
{
    const u8 *start = (const u8 *)REG32(0x44E);
    const struct cell *from = grid[0];
    u16 high = planes == 1 ? 16 : 8, line = planes == 1 ? 80 : 160;

    for (u16 r = 0; r < 25; r++, start += 1280, from += 80)
        for (u16 c = 0; c < cols; c++) {
            const struct cell *g = &from[c];
            const u8 *glyph = planes == 1 ? font8x16 + ((g->ch - 32) << 4)
                                          : font8x8 + ((g->ch - 32) << 3);
            const u8 *at = start + (planes == 1 ? c : planes == 2 ? (c >> 1 << 2) + (c & 1)
                                                                  : (c >> 1 << 3) + (c & 1));

            for (u16 y = 0; y < high; y++, at += line)
                for (u16 p = 0; p < planes; p++) {
                    u8 want = (g->fg >> p & 1 ? glyph[y] : 0) |
                              (g->bg >> p & 1 ? ~glyph[y] : 0);
                    if (at[2 * p] != want)
                        return 0;
                }
        }
    return 1;
}

static void both_escape(u8 code)
{
    Bconout(2, 27);
    Bconout(2, code);
    model_escape(code);
}

/* Known colors, no reverse video, wrap on, no cursor, empty screen. */
static void fresh_console(void)
{
    Cconws(planes == 4 ? "\033b/" : planes == 2 ? "\033b#" : "\033b!");
    Cconws("\033c \033q\033v\033f\033E\033j");
}

static int console_model(u16 rounds, int strings)
{
    static const char codes[] = "ABCDEHIJKLMdojklpqvw";

    cols = REG8(0x44C) ? 80 : 40;
    planes = 4 >> REG8(0x44C);
    fg = (1 << planes) - 1;
    bg = reversed = 0;
    wrap = 1;
    col = row = save_col = save_row = 0;
    fresh_console();
    model_escape('E');
    for (u16 i = 0; i < rounds; i++) {
        u16 what = below(20);

        if (what < 9) {
            static char s[100];
            u16 n = 1 + below(below(4) ? 12 : 99);

            for (u16 k = 0; k < n; k++) {
                s[k] = 32 + below(95);
                model_char(s[k]);
            }
            s[n] = 0;
            if (strings)
                Cconws(s);
            else
                for (u16 k = 0; k < n; k++)
                    Bconout(2, s[k]);
        } else if (what < 11) {
            Cconws("\r\n");
            col = 0;
            model_feed();
        } else if (what == 11) {
            Bconout(2, 9);
            col = (col & ~7) + 8;
            if (col > (short)cols - 1)
                col = cols - 1;
        } else if (what == 12) {
            Bconout(2, 8);
            if (col)
                col--;
        } else if (what < 15) {
            row = below(25);
            col = below(cols);
            Bconout(2, 27);
            Bconout(2, 'Y');
            Bconout(2, 32 + row);
            Bconout(2, 32 + col);
        } else if (what == 15) {
            u16 c = below(1 << planes);

            Bconout(2, 27);
            if (below(2)) {
                Bconout(2, 'b');
                fg = c;
            } else {
                Bconout(2, 'c');
                bg = c;
            }
            Bconout(2, 32 + c);
        } else {
            both_escape(codes[below(sizeof codes - 1)]);
        }
        if (i % 25 == 24 && !screen_matches())
            return 0;
    }
    return screen_matches();
}

/* Weights each longword by its position, so regular changes cannot cancel. */
static u32 checksum(void)
{
    const u32 *s = (const u32 *)REG32(0x44E);
    u32 sum = 0, weighted = 0;

    for (u16 i = 0; i < 8000; i++) {
        sum += *s++;
        weighted += sum;
    }
    return weighted;
}

/* The cursor must leave nothing behind and must not blink into the text. */
static int cursor_is_clean(void)
{
    u32 before, shown, frames;
    int changes = 0;

    fresh_console();
    Cconws("cursor test\r\nsecond line");
    before = checksum();
    Cconws("\033e");
    shown = checksum();
    for (frames = REG32(0x466); REG32(0x466) < frames + 70;)
        if (checksum() != shown) {
            shown = checksum();
            changes++;
        }
    Cconws("\033f");
    return changes >= 2 && changes <= 8 && checksum() == before;
}

/* ----------------------------------------------------------- keyboard --- */

static void press(u8 scan) { keyboard_byte(scan); }
static void release(u8 scan) { keyboard_byte(scan | 0x80); }

static u32 tap(u8 scan)
{
    press(scan);
    release(scan);
    return Bconstat(2) ? (u32)Bconin(2) : 0xFFFFFFFF;
}

static u32 with(u8 shift, u8 scan)
{
    u32 key;

    press(shift);
    key = tap(scan);
    release(shift);
    return key;
}

static void flush(void)
{
    while (Bconstat(2))
        Bconin(2);
}

extern void on_packet(void);
extern const u8 *last_packet;
__asm__(".text\n.globl on_packet\non_packet: move.l a0,last_packet\n\taddq.w #1,packets_seen\n\trts\n"
        ".comm last_packet,4\n.comm packets_seen,2\n");
extern volatile u16 packets_seen;

static int mouse_packets(void)
{
    u32 *vectors = (u32 *)Kbdvbase(), old = vectors[4];
    int ok;

    vectors[4] = (u32)on_packet;
    packets_seen = 0;
    keyboard_byte(0xFA);
    keyboard_byte(0x1E);                    /* data that looks like a key */
    ok = packets_seen == 0;
    keyboard_byte(0xFF);
    ok &= packets_seen == 1 && last_packet[0] == 0xFA && last_packet[1] == 0x1E &&
          last_packet[2] == 0xFF && !Bconstat(2);
    vectors[4] = old;
    return ok && tap(0x1E) == 0x001E0061;   /* back in step */
}

static int key_repeat(void)
{
    u32 start;
    u16 n = 0;
    int old = Kbrate(10, 3);

    press(0x1E);
    for (start = REG32(0x4BA); REG32(0x4BA) < start + 200;)     /* one second */
        ;
    release(0x1E);
    while (Bconstat(2))
        n += Bconin(2) == 0x001E0061;
    for (start = REG32(0x4BA); REG32(0x4BA) < start + 60;)
        ;
    Kbrate(old >> 8 & 255, old & 255);
    /* first press, then after 200 ms one every 60 ms */
    return n >= 13 && n <= 16 && !Bconstat(2);
}

static int line_input(void)
{
    static u8 line[12];
    static const u8 keys[] = { 0x1E, 0x30, 0x0E, 0x2E, 0x3B, 0x20, 0x1C }; /* a b BS c F1 d CR */

    line[0] = 3;
    for (u16 i = 0; i < sizeof keys; i++) {
        press(keys[i]);
        release(keys[i]);
    }
    Cconrs(line);
    return line[1] == 3 && line[2] == 'a' && line[3] == 'c' && line[4] == 'd';
}

static int full_buffer(void)
{
    u16 n = 0;

    for (u16 i = 0; i < 100; i++) {
        press(0x1E);
        release(0x1E);
    }
    while (Bconstat(2)) {
        n++;
        Bconin(2);
    }
    return n == 63;                         /* 256 bytes, one entry kept free */
}

#define Keytbl(a, b, c) ({ register long _k __asm__("d0");                    \
    __asm__ volatile("move.l %3,-(sp)\n\tmove.l %2,-(sp)\n\tmove.l %1,-(sp)\n\t" \
                     "move.w #16,-(sp)\n\ttrap #14\n\tlea 14(sp),sp"           \
                     : "=d"(_k) : "ir"((long)(a)), "ir"((long)(b)), "ir"((long)(c))   \
                     : CLOBBER); _k; })
#define Bioskeys()     T_w(14, 24)
#define Cursconf(f, r) ((short)T_www(14, 21, f, r))
#define Ikbdws(n, p)   T_wwl(14, 25, n, p)
#define Cconos()       T_w(1, 16)
#define Midiws(n, p)   T_wwl(14, 12, n, p)

static int key_tables(void)
{
    static u8 mine[128];
    u32 *tables = (u32 *)Keytbl(-1L, -1L, -1L), plain = tables[0], shifted = tables[1];
    int ok;

    mine[0x1E] = 'z';
    Keytbl(mine, -1L, -1L);
    ok = tables[0] == (u32)mine && tables[1] == shifted && tap(0x1E) == 0x001E007A;
    Bioskeys();
    return ok && tables[0] == plain && tap(0x1E) == 0x001E0061;
}

static int cursor_calls(void)
{
    int old = Cursconf(5, 0), ok;
    u32 before;

    fresh_console();
    before = checksum();
    Cursconf(4, 7);
    ok = Cursconf(5, 0) == 7;
    Cursconf(3, 0);                         /* steady */
    Cursconf(1, 0);
    ok &= checksum() != before;
    Cursconf(0, 0);
    ok &= checksum() == before;
    Cursconf(2, 0);
    Cursconf(4, old);
    return ok;
}

static int echo_input(void)
{
    u32 before;

    fresh_console();
    before = checksum();
    press(0x1E);
    release(0x1E);
    if (Crawcin() != 0x001E0061 || checksum() != before)
        return 0;                           /* must not echo */
    press(0x1E);
    release(0x1E);
    return Cconin() == 0x001E0061 && checksum() != before;
}

static int single_letters(void)
{
    u32 before;

    fresh_console();
    Cconws("Q");
    before = checksum();
    fresh_console();
    if (checksum() == before)
        return 0;
    Cconout('Q');
    return checksum() == before;
}

/* The documented record: buffer, size, head, tail. Four bytes for each key. */
static int buffer_record(void)
{
    volatile u16 *io = (volatile u16 *)Iorec(1);
    u16 size = io[2], tail = io[4], next = tail + 4 == size ? 0 : tail + 4;
    int ok = io[3] == tail;

    press(0x1E);
    release(0x1E);
    ok &= io[4] == next && *(u32 *)(*(u32 *)io + next) == 0x001E0061;
    ok &= Cnecin() == 0x001E0061 && io[3] == next;
    return ok && Iorec(2) != (long)io && Iorec(2) != 0;
}

/* tools/runtests.py checks that these bytes really left the machine. The port
   is busy with the last ones at first, then ready again. */
static int midi_out(void)
{
    u32 start = REG32(0x4BA);
    int busy;

    Midiws(6, "NobuOS!");
    busy = Bcostat(3) == 0;
    while (Bcostat(3) == 0 && REG32(0x4BA) < start + 20)
        ;
    return busy && Bcostat(3) == -1;
}

/* Ask the real controller for the time of day: seven bytes come back. */
static int controller_answers(void)
{
    static const u8 ask[] = { 0x1C };
    u32 *vectors = (u32 *)Kbdvbase(), old = vectors[5], start = REG32(0x4BA);

    vectors[5] = (u32)on_packet;
    packets_seen = 0;
    Ikbdws(0, ask);
    while (!packets_seen && REG32(0x4BA) < start + 100)
        ;
    vectors[5] = old;
    return packets_seen == 1;
}

/* A key that is let go before the interrupt is on: its byte waits, and must not keep the
   keyboard silent for ever. */
static int byte_waits(void)
{
    static const u8 ask[] = { 0x1C };
    u32 *vectors = (u32 *)Kbdvbase(), old[9], start;
    u8 term = REG8(0x484);
    int waited;

    for (u16 i = 0; i < 9; i++)
        old[i] = vectors[i];
    REG8(0xFFFFFA09) &= ~0x40;              /* MFP: no interrupts from the keyboard */
    Ikbdws(0, ask);
    start = REG32(0x4BA);
    while (REG32(0x4BA) < start + 20)       /* long enough for the whole answer */
        ;
    waited = REG8(0xFFFFFC00) & 1;
    keyboard_init();
    for (u16 i = 0; i < 9; i++)
        vectors[i] = old[i];
    REG8(0x484) = term;
    return waited && controller_answers();
}

/* Runs in supervisor mode, from the system call tests. */
long test_console(void)
{
    static const char *results[32];
    static u8 ok[32];
    u16 n = 0;
    u8 term = REG8(0x484);

#define NOTE(name, test) (results[n] = name, ok[n] = (test) != 0, n++)
    noise = 0x13579BDF;
    NOTE("console strings", console_model(400, 1));
    NOTE("console chars", console_model(400, 0));
    NOTE("cursor", cursor_is_clean());

    flush();
    NOTE("keys", tap(0x1E) == 0x001E0061 && tap(0x39) == 0x00390020 &&
                 tap(0x1C) == 0x001C000D && tap(0x3B) == 0x003B0000 &&
                 tap(0x48) == 0x00480000 && tap(0x61) == 0x00610000);
    NOTE("Shift", with(0x2A, 0x1E) == 0x001E0041 && with(0x36, 0x02) == 0x00020021 &&
                  with(0x2A, 0x3B) == 0x00540000 && tap(0x1E) == 0x001E0061);
    NOTE("Control", with(0x1D, 0x1E) == 0x001E0001 && with(0x1D, 0x1C) == 0x001C000A &&
                    with(0x1D, 0x4B) == 0x00730000);
    NOTE("Alternate", with(0x38, 0x1E) == 0x001E0000 && with(0x38, 0x02) == 0x00780000);
    press(0x3A);
    release(0x3A);
    NOTE("Caps Lock", tap(0x1E) == 0x001E0041 && tap(0x02) == 0x00020031 && Kbshift(-1) == 16);
    press(0x3A);
    release(0x3A);
    press(0x2A);
    NOTE("Kbshift", Kbshift(-1) == 2);
    release(0x2A);
    REG8(0x484) = term | 8;
    NOTE("conterm shifts", with(0x1D, 0x1E) == 0x041E0001);
    REG8(0x484) = term;
    NOTE("key repeat", key_repeat());
    NOTE("mouse packet", mouse_packets());
    NOTE("Cconrs", line_input());
    NOTE("buffer full", full_buffer());
    NOTE("Keytbl", key_tables());
    NOTE("Cursconf", cursor_calls());
    NOTE("Cconin Crawcin", echo_input());
    NOTE("Ikbdws", controller_answers());
    NOTE("byte before start", byte_waits());
    NOTE("Cconout", single_letters());
    NOTE("Iorec Cnecin", buffer_record());
    NOTE("Midiws Bcostat", midi_out());
    NOTE("Bcostat Cconos", Bcostat(2) == -1 && Bcostat(3) == -1 && Bcostat(4) == -1 &&
                           Cconos() == -1);
    press(0x1E);
    release(0x1E);
    NOTE("Crawio Cconis", Cconis() == -1 && Crawio(0xFF) == 0x001E0061 &&
                          Cconis() == 0 && Crawio(0xFF) == 0);
    fresh_console();
    for (u16 i = 0; i < n; i++)
        check(results[i], ok[i]);
    return 0;
}
