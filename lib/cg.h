/* cg.h: the shared base for Sayer's fx-CG100 add-ins.

   Start:   if(!cg_init()) return 1;
   Loop:    keys_update(); ...draw...; dupdate(); cg_sleep_ms(16);
   Finish:  cg_quit(); return 0;

   Drawing is gint's (gint/display.h): dclear, drect, dline, dpixel, dimage,
   dupdate. The screen is 396 x 224 (DWIDTH x DHEIGHT), colours are RGB565:
   C_RGB(r, g, b) with each part 0-31. Rules and background: ../README.md. */
#ifndef CG_H
#define CG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <gint/display.h>

//--- System ------------------------------------------------------------------

/* Checks the calculator and OS, protects the add-in's code pages against the
   OS (needed for files), starts the millisecond clock, waits for the launch
   key to be released. If it returns false, return from main() at once.
   Hold DEL while launching for a safe start (no page pinning). */
bool cg_init(void);
/* Set true before cg_init() to list each start-up step on screen: if the
   add-in dies while starting, the last line names the step. */
extern bool cg_trace;
/* Waits for all keys to be released and stops the clock. Call before
   returning from main(). */
void cg_quit(void);
/* Milliseconds since cg_init() (4 ms steps; pauses during file access). */
uint32_t cg_ms(void);
void cg_sleep_ms(int ms);
/* "02.20.0000" */
char const *cg_os_version(void);
/* Free heap in bytes (malloc can give about this much in total). */
size_t cg_ram_free(void);
/* Size of the add-in's code + data image in bytes. */
uint32_t cg_image_size(void);
/* Emergency exit: hold SHIFT + 7 + 3 + AC for 2 s and the add-in quits, even
   from an endless loop. On by default. */
void cg_kill_chord(bool enabled);

//--- Remote link --------------------------------------------------------------

/* With the calculator on USB, `cg100-remote` on the laptop takes screenshots
   and presses keys in the running add-in. cg_init() opens the link unless
   cg_remote is set to false first; cg_quit() closes it. Key presses arrive
   through keys_update() / key_wait() like real ones. */
extern bool cg_remote;
bool cg_remote_start(void);
/* One block of cg100-remote's LZ format; returns the unpacked size or -1 */
int cg_lz_unpack(uint8_t const *s, int slen, uint8_t *dst, int dmax);
void cg_remote_stop(void);
bool cg_remote_connected(void);

//--- Keys ---------------------------------------------------------------------

/* Codes are (row << 4) | (7 - column), read straight from the keyboard chip.
   gint's own key names are wrong for part of this keyboard: never use
   getkey() or keydown(). */
enum {
    K_ON = 0x91, K_HOME = 0x92, K_PREVTAB = 0x93, K_UP = 0x94, K_NEXTTAB = 0x95, K_PGUP = 0x96,
    K_SETTINGS = 0x81, K_BACK = 0x82, K_LEFT = 0x83, K_OK = 0x84, K_RIGHT = 0x85, K_PGDOWN = 0x86,
    K_SHIFT = 0x71, K_ALPHA = 0x72, K_VARIABLE = 0x73, K_DOWN = 0x74, K_CATALOG = 0x75, K_TOOLS = 0x76,
    K_XTT = 0x61, K_FRAC = 0x62, K_SQRT = 0x63, K_POW = 0x64, K_SQUARE = 0x65, K_EXP = 0x66,
    K_COMMA = 0x51, K_SIN = 0x52, K_COS = 0x53, K_TAN = 0x54, K_LPAR = 0x55, K_RPAR = 0x56,
    K_7 = 0x41, K_8 = 0x42, K_9 = 0x43, K_DEL = 0x44,
    K_4 = 0x31, K_5 = 0x32, K_6 = 0x33, K_MUL = 0x34, K_DIV = 0x35,
    K_1 = 0x21, K_2 = 0x22, K_3 = 0x23, K_PLUS = 0x24, K_MINUS = 0x25,
    K_0 = 0x11, K_DOT = 0x12, K_EXP10 = 0x13, K_FORMAT = 0x14, K_EXE = 0x15,
    K_AC = 0x07,
};

/* Read the keyboard. Call once per frame; the functions below answer from
   this reading. */
void keys_update(void);
bool key_down(int code);       /* held now */
bool key_pressed(int code);    /* went down since the last keys_update() */
bool key_released(int code);   /* went up since the last keys_update() */
/* Like key_pressed(), and then again and again while the key stays held
   (after 350 ms, every 60 ms). For cursors and lists. */
bool key_repeat(int code);
/* Code of a key that was just pressed, or -1. */
int key_any_pressed(void);
bool key_any_down(void);
/* Wait for the next key press (with repeat) and return its code. */
int key_wait(void);
/* The same, but gives up after ms milliseconds and returns -1 (for blinking). */
int key_wait_timeout(int ms);
/* Wait (at most 3 s) until every key is up. */
void key_wait_release(void);
/* "EXE", "sin", "7"... for a code; "?" if unknown. */
char const *key_name(int code);

//--- Text ---------------------------------------------------------------------

/* Four fonts with ASCII, Latin-1, Greek, arrows and maths symbols. Write the
   symbols straight into strings: "θ = π/3, √2 ≈ 1.414". */
extern font_t font_s;      /* small, 13 px lines */
extern font_t font_m;      /* normal, 17 px lines */
extern font_t font_l;      /* large bold, 23 px lines */
extern font_t font_mono;   /* fixed width, 14 px lines */

/* printf-style text with its top-left corner at (x, y). Returns the x just
   after the text. */
int text(int x, int y, int color, font_t const *font, char const *fmt, ...);
/* Same, centred on x / ending at x. */
void text_center(int x, int y, int color, font_t const *font, char const *fmt, ...);
void text_right(int x, int y, int color, font_t const *font, char const *fmt, ...);
int text_width(font_t const *font, char const *str);
int text_height(font_t const *font);
/* Word-wrapped text in a column of the given width; "\n" starts a new line.
   Returns the y below the last line. */
int text_wrap(int x, int y, int width, int color, font_t const *font, char const *str);

//--- Screens ------------------------------------------------------------------

#define CG_BG      C_WHITE
#define CG_FG      C_BLACK
#define CG_BAR     C_RGB(3, 4, 6)       /* title bar */
#define CG_ACCENT  C_RGB(31, 14, 2)     /* selection */
#define CG_DIM     C_RGB(12, 12, 12)

/* Clears the screen and draws the title bar. Content starts at y = 30. */
void ui_frame(char const *title);
/* A line of help at the bottom of the screen. */
void ui_hint(char const *hint);
/* A list to pick from. Up/down move, OK or EXE picks, BACK leaves.
   Returns the index picked, or -1. start = item selected at first. */
int ui_menu(char const *title, char const *const *items, int count, int start);
/* A message; waits for OK, EXE or BACK. */
void ui_message(char const *title, char const *text);
/* A question; OK or EXE = true, BACK = false. */
bool ui_confirm(char const *title, char const *text);

//--- Files --------------------------------------------------------------------

/* Files live in the root of the calculator's storage. Names are 8.3 ("SCORES.DAT").
   Each call hands control to the OS for a moment (tens of ms; writes can take
   longer): never call these every frame. Negative results are errors:
   -1 = no such file, -100.. = this library refused (bad name, no memory). */

/* Reads up to max bytes; returns the number read. */
int file_read(char const *name, void *buf, int max);
/* Reads up to size bytes starting at offset (for streaming a big file);
   returns the number read, 0 at or past the end. */
int file_read_part(char const *name, int offset, void *buf, int size);
/* Storage files matching a pattern ("*.g3a"), in the OS's order, as MPM
   lists add-ins. Returns how many were written to out, or an error. */
typedef struct { char name[16]; uint32_t size; } file_entry_t;
int file_list(char const *pattern, file_entry_t *out, int max);
/* Creates or replaces the file. Sizes are rounded up to an even number of
   bytes (an OS limit). Returns 0 or an error. */
int file_write(char const *name, void const *data, int size);
/* A big file in parts: offset 0 first (creates it with size total), then the
   rest in order; even part sizes except the last. Use for files over ~64 KB. */
int file_write_part(char const *name, int offset, void const *data, int size, int total);
/* Size in bytes, or an error. */
int file_size(char const *name);
int file_delete(char const *name);

/* Save data with a length and a checksum, so a damaged or foreign file is
   refused instead of loaded. save_read() returns the size, or an error
   (-110 = not a save file or damaged, -111 = larger than max). */
int save_write(char const *name, void const *data, int size);
int save_read(char const *name, void *buf, int max);

/* Numbers for a diagnostics screen. */
typedef struct {
    int pages;        /* code pages found */
    int pinned;       /* code pages the OS can no longer evict */
    int repairs;      /* pages put back after file access */
    int misses;       /* pages reloaded on demand */
    int os_calls;     /* file operations so far */
    bool safe_start;  /* DEL was held at launch */
} cg_protect_t;
cg_protect_t cg_protect_info(void);

#endif /* CG_H */
