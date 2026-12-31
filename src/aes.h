/* SPDX-License-Identifier: Apache-2.0 */
/* Copyright 2026 The NobuOS Authors */
/* NobuOS - AES: what its files know of each other. */
#ifndef AES_INSIDE_H
#define AES_INSIDE_H

struct object;

/* gem.s */
extern void aes_pointer(const short *form);
extern void aes_hide(void);
extern void aes_show(int count);
/* A rectangle in one of eight shades, 0 for none to 7 for solid, cut to the clip */
extern void aes_rect(short x, short y, short w, short h, u16 pen, u16 style, u16 how);
enum { REPLACE = 1, OVER = 2, INVERT = 3 };
enum { SOLID = 7, HALF = 4 };

/* mouse.s: all calls that hide the pointer or change it have no effect on the other's */
extern void pointer_borrow(u16 room[43]);
extern void pointer_return(const u16 room[43]);

/* objects.c */
extern short open_station(void);
extern u16 line_height(void);
extern u16 accent_pen(void);
/* A picture with one plane, from pixel sx, sy of it on */
extern void one_color(short x, short y, short w, short h, const u16 *data, short words, short sx, short sy, u16 pen);
extern void set_clip(short x, short y, short w, short h);
extern short text_length(const char *s);
/* Letters of the system font */
extern void draw_letters(short x, short y, const char *s, short n, u16 pen, u16 how);
extern void screen_copy(u16 *room, short x, short y, short w, short h, int back);
extern void screen_move(short x, short y, short w, short h, short to_x, short to_y);
extern void objc_offset(const struct object *tree, short number, short *x, short *y);
extern void objc_draw(struct object *tree, short start, short depth);
extern short objc_find(const struct object *tree, short start, short depth, short at_x, short at_y);
extern short objc_add(struct object *tree, short parent, short child);
extern short objc_delete(struct object *tree, short number);
extern short objc_order(struct object *tree, short number, short place);
extern void objc_change(struct object *tree, short number, u16 state, short redraw);
extern short objc_edit(struct object *tree, short number, u16 key, short *at, short kind);

/* aes.c: a program that has called appl_init.  gem.s knows the first two. */
struct page;
struct process {
    u32 stack;
    const struct page *page;                /* 0: free */
    u16 accessory;
    char name[8];
    struct object *menu;                    /* its menu bar, or 0 */
    u16 first, waiting;                     /* bytes in the pipe */
    u8 *pipe;                               /* 256 bytes */
};
extern short number_of(const struct process *p);
extern struct process *by_number(short n);
extern int post(struct process *p, const short message[8]);
extern int may_run(const struct process *p);
extern struct process *front(void);
extern void aes_yield(void);
extern void aes_busy(void);
extern struct process nobody;               /* takes the clicks that are for the AES itself */
extern struct process *clicker;             /* whose click the button that is down belongs to; 0: anybody's */

/* Written by the mouse interrupt; see aes_button in gem.s. */
struct button_event {
    u16 state;
    short x, y;
    u16 unused;
    u32 time;
};
enum { EVENTS = 32 };
extern u16 buttons;
extern short mouse_x[2];                    /* and y */
extern volatile struct button_event button_events[EVENTS];
extern volatile u16 buttons_in, buttons_out; /* in bytes */
extern u16 seen;                            /* buttons, as far as programs were told */
#define NEXT(i) ((i) + sizeof(struct button_event) == sizeof button_events ? 0 : (i) + sizeof(struct button_event))
#define EVENT_AT(i) ((volatile struct button_event *)((volatile u8 *)button_events + (i)))
extern void aes_rest(void);

/* menu.c */
extern void menu_init(void);
extern void menu_draw(struct object *tree);
extern void menu_show(struct process *p, struct object *tree);
extern void menu_watch(struct process *p);
extern int menu_owns(const struct process *p, short y);
extern void menu_forget(short id);
extern void menu_closing(void);
extern void menu_icheck(struct object *tree, short item, short on);
extern void menu_ienable(struct object *tree, u16 item, short on, int shown);
extern void menu_tnormal(struct object *tree, short title, short normal, int shown);
extern void menu_text(struct object *tree, short item, const char *text);
extern short menu_click(short click, short set);
struct popup;
extern short menu_popup(const struct popup *m, short x, short y, struct popup *chosen);
extern short menu_register(short id, const char *name);
extern const char *menu_name(short id, short after);

/* windows.c */
extern void wind_blank(const char *name);
extern void wind_init(void);
extern struct process *wind_holder(void);
extern struct process *wind_front(void);
extern struct process *wind_clicked(short x, short y);
extern void wind_click(short x, short y);
extern void wind_watch(struct process *p);
extern int wind_message(struct process *p, short message[8]);
extern void wind_forget(struct process *p, int all);
extern int wind_refresh(short x, short y, short w, short h);
extern short wind_create(struct process *p, u16 kind, const short full[4]);
extern short wind_open(struct process *p, short handle, const short at[4]);
extern short wind_close(struct process *p, short handle);
extern short wind_delete(struct process *p, short handle);
extern short wind_get(short handle, short field, short out[4]);
extern short wind_set(struct process *p, short handle, short field, const short in[4]);
extern short wind_find(short x, short y);
extern short wind_update(struct process *p, u16 what);
extern short wind_calc(short what, u16 kind, const short in[4], short out[4]);
extern void wind_new(struct process *p);

/* aes.c: waiting */
enum { KEY = 1, BUTTON = 2, MOUSE1 = 4, MOUSE2 = 8, MESSAGE = 0x10, TIMER = 0x20 };
struct wait {
    u16 what;
    u16 clicks, mask, state;
    struct { u16 leave; short x, y, w, h; } area[2];
    u32 until;
    void *message;
    /* answers */
    u16 key, clicked, state_then;
    short x, y;
};
extern u16 wait_for(struct wait *w);
extern u16 shift_keys(void);
extern u16 click_time(void);                /* for a second click, in 5 ms */
/* The AES asks something: keys and clicks are for this program, and menus stay closed */
extern void ask_begin(void);
extern void ask_end(void);
/* Nobody else may run (1), or they may again (0).  -> 0 if no program with the AES runs */
extern int ask_alone(int on);

/* menu.c: room for what lies under a menu or an alert: more than a third of the screen, so
   that the alerts of disk errors fit, which cannot ask for memory */
enum { SCREEN_ROOM = 12000 };
extern u16 screen_room[SCREEN_ROOM / 2];

extern const u8 keys_plain[128];            /* letters by scan code */

/* A product divided by a word; the result has to fit one.  There is no libgcc. */
static inline u16 divide(u32 a, u16 b)
{
    __asm__("divu.w %1,%0" : "+d"(a) : "d"(b) : "cc");
    return a;
}

/* forms.c */
struct below { short x, y, w, h; u16 *saved; short given; };
extern int below_save(struct below *b, const short area[4], u16 *room, u32 size, int ask);
extern void below_back(struct below *b);
extern int mouse_held(short *x, short *y);
extern void mouse_up(void);
extern int second_click(void);
extern short graf_watchbox(struct object *tree, short number, u16 in, u16 out);
extern short graf_slidebox(const struct object *tree, short parent, short number, short vertical);
extern void graf_rubberbox(short x, short y, short least_w, short least_h, short *w, short *h);
extern void graf_dragbox(short w, short h, short *x, short *y, const short bound[4]);
extern short form_keybd(struct object *tree, short field, u16 key, short *next, u16 *letter);
extern short form_button(struct object *tree, short number, short clicks, short *next);
extern short form_do(struct object *tree, short field);
extern void form_center(struct object *tree, short to[4]);
extern void form_dial(short what, const short area[4], const struct page *page);
extern void forms_forget(const struct page *page);
extern short form_alert(short standard, const char *text);
extern short form_error(short error);
extern long aes_critical(short error, short drive);

/* settings.c */
extern struct settings settings;
extern u16 desktop_runs;
extern void settings_open(void);
extern int settings_set(short which, u16 v);

/* selector.c */
extern short fsel_input(char *path, char *file, const char *title, short *button);

/* resources.c */
extern short rsrc_load(const char *name, short *global);
extern short rsrc_free(short *global);
extern short rsrc_gaddr(const short *global, u16 type, u16 number, void **address);
extern short rsrc_saddr(const short *global, u16 type, u16 number, void *address);
extern void rsrc_obfix(struct object *tree, short number);
extern short rsrc_rcfix(void *file, short *global);

/* shell.c */
extern short shel_read(char *command, char *tail);
extern short shel_write(short go, short gem, const char *command, const char *tail);
extern short shel_get(char *to, u16 n);
extern short shel_put(const char *from, u16 n);
enum { SHELL_KEPT = 4096 };
extern char *shell_kept(void);
extern short shel_find(char *name);
extern short shel_envrn(const char **value, const char *name);
extern short scrp_read(char *path);
extern short scrp_write(const char *path);

#endif
