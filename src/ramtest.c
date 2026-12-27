/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS - boot RAM test: sequence and display.
 *
 * Nothing here is time-critical; the loops that touch every byte of RAM are
 * in memtest.s.  boot.s has already sized the banks and proven the first
 * 96 KB, which hold the vectors, this code's variables, the stack and the
 * screen.
 */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;

#define REG8(a)  (*(volatile u8 *)(a))
#define REG32(a) (*(volatile u32 *)(a))

enum { LOWEND = 0x18000, CHUNK = 0x4000 };
enum { C_BG, C_TEXT, C_DIM, C_PCB, C_CHIP, C_PASS, C_FAIL, C_PIN, C_WRITE, C_MARCH };

/* Filled in by boot.s */
u32 v_bank[2];          /* bytes per bank, 0 = empty */
u8 v_warm, v_conf;
/* Set by video_init */
u8 v_mono;

static u32 top;             /* first byte past RAM */
static u16 fail[2];         /* failing data bits, per bank */
static u32 fail_addr;       /* first failure */
static u16 fail_bits;
static u8 failed, full, skip, kbd_ready, full_shown, interactive;
static u16 last_row;
static u32 shown_addr;

extern void video_init(void);
extern int probe_byte(volatile u8 *), cpu_type(void);
extern void pat_write(u32, long), fill_const(u32, long);
extern long pat_verify(u32, long), verify_const(u32, long);
extern long march_up(u32), march_down(u32);

/* ------------------------------------------------ register-call wrappers --- */

/*
 * Text positions are steps of 4 grid pixels.  A character advances two steps
 * in colour (8x8 font) and one in mono (8x16 font); COL(n) is the position of
 * colour column n.  The text functions return the position after the text.
 */
#define COL(n)   ((n) * 2)
#define ADVANCE  (v_mono ? 1 : 2)

/* Fill part of a 16-pixel column; mask selects the pixels. */
static inline void box(u16 col, u16 y, u16 h, u16 mask, u16 colour)
{
    register u16 d0 __asm__("d0") = col, d1 __asm__("d1") = y;
    register u16 d2 __asm__("d2") = h, d3 __asm__("d3") = mask;
    register u16 d4 __asm__("d4") = colour;
    __asm__ volatile("jsr fill" : : "d"(d0), "d"(d1), "d"(d2), "d"(d3), "d"(d4)
                     : "cc", "memory");
}

static inline u16 text(u16 step, u16 y, u16 colour, const char *s)
{
    register u16 d0 __asm__("d0") = step, d1 __asm__("d1") = y;
    register u16 d3 __asm__("d3") = colour;
    register const char *a0 __asm__("a0") = s;
    __asm__ volatile("jsr puts" : "+d"(d0), "+a"(a0) : "d"(d1), "d"(d3)
                     : "d2", "cc", "memory");
    return d0;
}

static inline u16 hex(u16 step, u16 y, u16 colour, u32 value, u16 digits)
{
    register u16 d0 __asm__("d0") = step, d1 __asm__("d1") = y;
    register u16 d3 __asm__("d3") = colour, d4 __asm__("d4") = digits;
    register u32 d5 __asm__("d5") = value;
    __asm__ volatile("jsr puthex" : "+d"(d0) : "d"(d1), "d"(d3), "d"(d4), "d"(d5)
                     : "d2", "cc", "memory");
    return d0;
}

static inline u16 dec(u16 step, u16 y, u16 colour, u16 value)
{
    register u16 d0 __asm__("d0") = step, d1 __asm__("d1") = y;
    register u16 d3 __asm__("d3") = colour;
    register u32 d5 __asm__("d5") = value;
    __asm__ volatile("jsr putdec" : "+d"(d0) : "d"(d1), "d"(d3), "d"(d5)
                     : "d2", "cc", "memory");
    return d0;
}

/* Draw text so that it ends at colour column `end`. */
static void text_right(u16 end, u16 y, u16 colour, const char *s)
{
    u16 n = 0;

    while (s[n])
        n++;
    text(COL(end) - n * ADVANCE, y, colour, s);
}

/* ------------------------------------------------------------- display --- */

/*
 * Each bank is two SIMMs side by side, high byte on the left.  A SIMM is
 * drawn with eight chips, one per data bit (D15 leftmost), 32 rows high;
 * one row stands for 1/32 of the bank.
 */
#define SIMM_Y(b) ((b) ? 126 : 66)
enum { ROWS = 32, STATUS_Y = 176, DETAIL_Y = 187 };

static u16 chip_col(u16 bit)
{
    u16 n = 15 - bit;
    return n < 8 ? n + 1 : n + 3;
}

static u16 row_shift(u16 b)
{
    return v_bank[b] == 0x200000 ? 16 : v_bank[b] == 0x80000 ? 14 : 12;
}

static void clear_line(u16 y)
{
    for (u16 c = 0; c < 20; c++)
        box(c, y, 8, 0xFFFF, C_BG);
}

static void draw_simm(u16 col, u16 y)
{
    for (u16 i = 0; i < 10; i++) {
        u16 mask = i == 0 ? 0x00FF : i == 9 ? 0xFF00 : 0xFFFF;
        box(col + i, y, 40, mask, C_PCB);
        box(col + i, y + 40, 4, mask & 0x7777, C_PIN);
        if (i > 0 && i < 9)
            box(col + i, y + 4, ROWS, 0x3FFC, C_CHIP);
    }
}

static void draw_screen(void)
{
    u16 c;

    text(COL(1), 6, C_TEXT, "NobuOS");
    text_right(39, 6, C_DIM, "RAM test");
    for (c = 0; c < 20; c++)
        box(c, 17, 1, c == 0 ? 0x00FF : c == 19 ? 0xFF00 : 0xFFFF, C_DIM);

    text(COL(1), 22, C_DIM, "Machine");
    c = text(COL(10), 22, C_TEXT, probe_byte(&REG8(0xFFFF8E21)) ? "Mega STE" :
             probe_byte(&REG8(0xFFFF8901)) ? "STE" : "ST");
    c = text(c, 22, C_TEXT, ", 68");
    u16 cpu = cpu_type();
    if (cpu < 10)
        c = text(c, 22, C_TEXT, "0");
    if (cpu == 0)
        text(c, 22, C_TEXT, "00");
    else
        dec(text(c, 22, C_TEXT, "0"), 22, C_TEXT, cpu);

    text(COL(1), 32, C_DIM, "Memory");
    text(dec(COL(10), 32, C_TEXT, top >> 10), 32, C_TEXT, " KB");
    text(COL(1), 42, C_DIM, "Test");

    for (u16 b = 0; b < 2; b++) {
        u16 y = SIMM_Y(b);
        c = dec(text(COL(1), y - 10, C_DIM, "Bank "), y - 10, C_DIM, b);
        if (!v_bank[b]) {
            text(c, y - 10, C_DIM, "  empty");
            continue;
        }
        const char *size = v_bank[b] == 0x200000 ? "1 MB" :
                           v_bank[b] == 0x80000 ? "256K" : "64K";
        text(c + 2, y - 10, C_TEXT, size);
        text_right(19, y - 10, C_DIM, "D15-8");
        text(COL(21), y - 10, C_TEXT, size);
        text_right(39, y - 10, C_DIM, "D7-0");
        draw_simm(0, y);
        draw_simm(10, y);
    }
}

/* Paint one row of a bank; failed chips stay red. */
static void paint_row(u16 b, u16 row, u16 colour)
{
    u16 y = SIMM_Y(b) + 4 + (ROWS - 1) - row;

    for (u16 bit = 0; bit < 16; bit++)
        if (!(fail[b] >> bit & 1))
            box(chip_col(bit), y, 1, 0x3FFC, colour);
}

static void paint_range(u32 from, u32 to, u16 colour)
{
    u16 b = from >= v_bank[0];
    u32 base = b ? v_bank[0] : 0;
    u16 shift = row_shift(b);
    u16 row = (from - base) >> shift, end = (to - 1 - base) >> shift;

    if (row == end && row == last_row)
        return;
    last_row = end;
    for (; row <= end; row++)
        paint_row(b, row, colour);
}

/* Redraw only the digits that changed: this runs once per chunk. */
static void show_addr(u32 a)
{
    for (u16 i = 0; i < 6; i++) {
        u16 s = 20 - 4 * i;
        u16 d = a >> s & 15;
        if (d != (shown_addr >> s & 15))
            hex(COL(10) + i * ADVANCE, STATUS_Y, C_TEXT, d, 1);
    }
    shown_addr = a;
}

static void show_mode(void)
{
    text(COL(10), 42, C_TEXT, full ? "Thorough" : "Quick   ");
    full_shown = full;
}

/* ------------------------------------------------------------ keyboard --- */

/*
 * Held at power-on, a key counts as stuck and the keyboard controller sends
 * its *break* code during self-test, so Shift is recognised either way.
 */
static void poll_kbd(void)
{
    while (REG8(0xFFFFFC00) & 1) {
        u8 k = REG8(0xFFFFFC02);

        if (k == 0xF0 || k == 0xF1)
            kbd_ready = 1;
        else if ((k & 0x7F) == 0x2A || (k & 0x7F) == 0x36)
            full = 1;
        else if (k > 0 && k < 0x73)
            skip = 1;
    }
    if (full != full_shown)
        show_mode();
}

/* ----------------------------------------------------------- the sweeps --- */

enum { PAT_W, PAT_V, FILL, VERIFY, UP, DOWN };
struct sweep { u8 op, colour; long arg; const char *label; };

static const struct sweep sweeps[] = {
    /* quick */
    { PAT_W,  C_WRITE, 0,          "writing address pattern" },
    { PAT_V,  C_PASS,  0,          "checking address pattern" },
    /* thorough adds */
    { PAT_W,  C_WRITE, -1,         "writing inverse pattern" },
    { PAT_V,  C_PASS,  -1,         "checking inverse pattern" },
    { FILL,   C_WRITE, 0xAAAA5555, "writing checkerboard" },
    { VERIFY, C_PASS,  0xAAAA5555, "checking checkerboard" },
    { FILL,   C_WRITE, 0,          "clearing" },
    { UP,     C_MARCH, 0,          "marching ones up" },
    { DOWN,   C_WRITE, 0,          "marching zeros down" },
    { VERIFY, C_PASS,  0,          "checking zeros" },
};
enum { QUICK = 2, THOROUGH = sizeof sweeps / sizeof *sweeps };

/* What a verify sweep expects at a longword. */
static u32 expected(const struct sweep *s, u32 a)
{
    if (s->op != PAT_V)
        return s->arg;
    /* line layout: address 0 F F F 0 0 F */
    return ((a & 31) == 0 ? a : 0x9C >> (a >> 2 & 7) & 1 ? 0xFFFFFFFF : 0) ^ s->arg;
}

/* Slow path: a chunk failed, so find where and mark the chips. */
static void chunk_failed(const struct sweep *s, u32 chunk, u32 bad)
{
    u16 b = chunk >= v_bank[0];
    u32 where = chunk;
    u16 bits = bad | bad >> 16;

    if (!failed) {
        if (s->op == PAT_V || s->op == VERIFY)
            for (u32 a = chunk; a < chunk + CHUNK; a += 4) {
                u32 x = *(volatile u32 *)a ^ expected(s, a);
                if (x) {
                    where = x >> 16 ? a : a + 2;
                    bits = x >> 16 ? x >> 16 : x;
                    break;
                }
            }
        failed = 1;
        fail_addr = where;
        fail_bits = bits;
        bits = bad | bad >> 16;
    }
    bits &= ~fail[b];
    fail[b] |= bits;
    for (u16 bit = 0; bit < 16; bit++)
        if (bits >> bit & 1)
            box(chip_col(bit), SIMM_Y(b) + 4, ROWS, 0x3FFC, C_FAIL);
}

#ifdef FAULT_ADDR
/* Test hook: damage one word after it is written in one pass, as bad RAM would. */
static void inject(u32 chunk, u16 pass)
{
    if (pass == FAULT_PASS && FAULT_ADDR >= chunk && FAULT_ADDR < chunk + CHUNK)
        *(volatile u16 *)FAULT_ADDR ^= FAULT_BITS;
}
#else
#define inject(chunk, pass) ((void)0)
#endif

static void run_sweep(const struct sweep *s, u16 number, u16 total)
{
    u32 bad = 0;

    last_row = 0xFFFF;
    if (interactive) {
        clear_line(DETAIL_Y);
        u16 c = dec(COL(1), DETAIL_Y, C_DIM, number);
        c = dec(text(c, DETAIL_Y, C_DIM, "/"), DETAIL_Y, C_DIM, total);
        text(c + 2, DETAIL_Y, C_DIM, s->label);
    }
    if (s->op != DOWN)
        paint_range(0, LOWEND, s->colour);

    for (u32 n = LOWEND; n < top; n += CHUNK) {
        u32 a = s->op == DOWN ? top - CHUNK - (n - LOWEND) : n;

        switch (s->op) {
        case PAT_W:  pat_write(a, s->arg); break;
        case FILL:   fill_const(a, s->arg); break;
        case PAT_V:  bad = pat_verify(a, s->arg); break;
        case VERIFY: bad = verify_const(a, s->arg); break;
        case UP:     bad = march_up(a); break;
        case DOWN:   bad = march_down(a); break;
        }
        inject(a, number);
        if (bad)
            chunk_failed(s, a, bad);
        paint_range(a, a + CHUNK, s->colour);
        if (interactive) {
            show_addr(a);
            poll_kbd();
            if (skip)
                return;
        }
    }
    if (s->op == DOWN)
        paint_range(0, LOWEND, s->colour);
}

/* Give a slow keyboard controller time to report a held Shift (~0.5 s). */
static void wait_kbd(void)
{
    for (u32 n = 0; n < 30000 && !kbd_ready && !skip; n++)
        poll_kbd();
}

/* ------------------------------------------------------------- results --- */

static void report(void)
{
    u16 c;

    clear_line(STATUS_Y);
    clear_line(DETAIL_Y);
    if (failed) {
        u16 b = fail_addr >= v_bank[0];
        c = text(COL(1), STATUS_Y, C_FAIL, "RAM FAULT");
        c = hex(text(c, STATUS_Y, C_TEXT, " at $"), STATUS_Y, C_TEXT, fail_addr, 6);
        hex(text(c, STATUS_Y, C_TEXT, ", bits $"), STATUS_Y, C_TEXT, fail_bits, 4);
        c = dec(text(COL(1), DETAIL_Y, C_TEXT, "Replace bank "), DETAIL_Y, C_TEXT, b);
        text(c, DETAIL_Y, C_TEXT,
             !(fail[b] & 0xFF) ? ", left SIMM (D15-8)" :
             !(fail[b] & 0xFF00) ? ", right SIMM (D7-0)" : ", both SIMMs");
        return;
    }
    text(COL(1), STATUS_Y, C_TEXT, v_warm ? "RAM kept, warm start" :
         skip ? "RAM not fully tested, skipped" : "RAM OK");
    text(COL(1), DETAIL_Y, C_DIM, "Nothing to boot yet.");
}

/* Entered from boot.s with a stack and zeroed variables. */
void __attribute__((noreturn)) boot_main(void)
{
    top = v_bank[0] + v_bank[1];
    video_init();
    draw_screen();

    if (v_warm) {
        text(COL(10), 42, C_TEXT, "Not run");
    } else {
#ifdef FAULT_ADDR
        full = FAULT_PASS > 1;
#endif
        show_mode();
        text(COL(1), STATUS_Y, C_DIM, "Address");
        shown_addr = 0xFFFFFF;
        text_right(39, STATUS_Y, C_DIM, "Shift: full  Key: skip");
        interactive = 1;
        for (u16 i = 0; i < (full ? THOROUGH : QUICK) && !skip; i++) {
            run_sweep(&sweeps[i], i + 1, full ? THOROUGH : QUICK);
            if (i == QUICK - 1)
                wait_kbd();
        }
        interactive = 0;
        /* Programs expect cleared RAM after a cold start. */
        if (skip || !full)
            for (u32 a = LOWEND; a < top; a += CHUNK)
                fill_const(a, 0);
    }

    if (!failed) {
        REG8(0x424) = v_conf;
        REG32(0x42E) = top;
        REG32(0x432) = LOWEND;
        REG32(0x436) = top;
        REG32(0x420) = 0x752019F3;
        REG32(0x43A) = 0x237698AA;
        REG32(0x51A) = 0x5555AAAA;
    }
    report();
    for (;;)
        ;
}
