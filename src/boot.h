/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/*
 * NobuOS - declarations shared by the C half of the ROM.
 */
#ifndef BOOT_H
#define BOOT_H

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;

#define REG8(a)  (*(volatile u8 *)(a))
#define REG32(a) (*(volatile u32 *)(a))

enum { C_BG, C_TEXT, C_DIM, C_PCB, C_CHIP, C_PASS, C_FAIL, C_PIN, C_WRITE, C_MARCH };

/* Filled in by boot.s and video.s */
extern u32 v_bank[2];
extern u8 v_warm, v_conf, v_mono;

struct page;
struct aes_block;

/* Assembly */
extern int probe_byte(volatile u8 *address);
extern int cpu_type(void);
extern void video_init(void);
extern void vectors_init(void);
extern void interrupts_init(void);
extern void traps_init(int cpu);
extern void screen_at(u32 address);
extern void keyboard_init(void);
extern void keyboard_byte(int byte);
extern void bcon_init(void);
extern void console_init(void);
extern void mem_init(void);
extern void process_init(void);
extern void vdi_init(void);
extern void aes_init(void);
extern void aes_call(const struct aes_block *b);
extern void aes_yield(void);
extern void aes_end(const struct page *page);
enum { AES_ROOM = 4096 };           /* what an accessory needs besides its own memory */
extern short aes_start(const struct page *page, u8 *room);
extern void aes_turn(void);
extern short aes_say(const char *text);
extern void aes_draws(void);
extern u16 aes_used;
extern void (*load_watch)(u32 done, u32 total);     /* process.s: called while a program is loaded */
extern const char *aes_named(short number, short after);
extern void note_call(int call);
extern void floppy_vectors(void);
extern void shell_init(void);
extern void shell_start(void);
extern void floppy_init(void);
extern void hard_init(void);
extern void cache_init(void);
extern void files_init(void);
extern void clock_init(void);
extern long load_image(const void *program, const char *command, const char *environment);

/* A filled rectangle, corners included; see blit.s for modes and pattern. */
struct fill {
    short x1, y1, x2, y2, colour, mode;
    const u16 *pattern;
};
extern void blit_fill(const struct fill *f);

/* A block copy at any alignment; see blit.s. */
struct copy {
    short sx, sy, dx, dy, w, h;
    const void *src;
    void *dst;
    short src_line, dst_line;           /* bytes */
    short src_planes, dst_planes;
    u8 op[4];
};
extern void blit_copy(const struct copy *c);

/* A string in the system font at any pixel position; see blit.s. */
struct text {
    short x, y, colour, mode;
    const void *string;
    short length, wide;                 /* wide: the characters are words */
};
extern void blit_text(const struct text *t);
extern const u8 font8x8[], font8x16[];  /* characters 32 to 127 */

/* C */
extern void clear_line(u16 y);
extern void system_init(void);
extern void set_palette(void);
extern void settings_init(void);
extern void settings_load(void);
extern void settings_apply(void);
extern void shell(void);
extern long accessory(const char *path);
extern void accessory_page(struct page *page, void *room);
extern void crash_screen(int vector);
extern void run_tests(void);
extern void test_blitter(void);
extern long test_console(void);
extern void test_memory(void);
extern void test_programs(void);
extern void test_vdi(void);
extern void test_files(void);
extern void test_formatting(void);
extern void test_aes(void);
extern void test_objects(void);
extern void test_resources(void);
extern void test_menus(void);
extern void test_asking(void);
extern void test_frames(void);
extern void test_beside(void);
extern void test_launch(void);
extern void test_copying(void);
extern void check(const char *name, int ok);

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
static inline void text_right(u16 end, u16 y, u16 colour, const char *s)
{
    u16 n = 0;

    while (s[n])
        n++;
    text(COL(end) - n * ADVANCE, y, colour, s);
}

#endif
