/* cg: text and the standard screens. */
#include "cg.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static int draw(int x, int y, int color, font_t const *font, int halign, char const *str)
{
    font_t const *old = dfont(font);
    int w, h;
    dsize(str, font, &w, &h);
    dtext_opt(x, y, color, C_NONE, halign, DTEXT_TOP, str, -1);
    dfont(old);
    return w;
}

int text(int x, int y, int color, font_t const *font, char const *fmt, ...)
{
    char str[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(str, sizeof str, fmt, args);
    va_end(args);
    return x + draw(x, y, color, font, DTEXT_LEFT, str);
}

void text_center(int x, int y, int color, font_t const *font, char const *fmt, ...)
{
    char str[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(str, sizeof str, fmt, args);
    va_end(args);
    draw(x, y, color, font, DTEXT_CENTER, str);
}

void text_right(int x, int y, int color, font_t const *font, char const *fmt, ...)
{
    char str[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(str, sizeof str, fmt, args);
    va_end(args);
    draw(x, y, color, font, DTEXT_RIGHT, str);
}

int text_width(font_t const *font, char const *str)
{
    int w, h;
    dsize(str, font, &w, &h);
    return w;
}

int text_height(font_t const *font)
{
    return font->line_height;
}

int text_wrap(int x, int y, int width, int color, font_t const *font, char const *str)
{
    char line[128];
    int len = 0, step = text_height(font) + 1;
    line[0] = 0;

    while(1) {
        /* Next word: up to a space, a newline or the end */
        int n = 0;
        while(str[n] && str[n] != ' ' && str[n] != '\n')
            n++;

        if(n > 0) {
            char trial[128];
            int sep = (len > 0) ? 1 : 0;
            if(len + sep + n < (int)sizeof trial) {
                memcpy(trial, line, len);
                if(sep) trial[len] = ' ';
                memcpy(trial + len + sep, str, n);
                trial[len + sep + n] = 0;
                if(len > 0 && text_width(font, trial) > width) {
                    draw(x, y, color, font, DTEXT_LEFT, line);
                    y += step;
                    memcpy(line, str, n);
                    len = n;
                    line[len] = 0;
                }
                else {
                    len += sep + n;
                    memcpy(line, trial, len + 1);
                }
            }
        }

        str += n;
        if(*str == '\n' || !*str) {
            if(len > 0 || *str == '\n') {
                draw(x, y, color, font, DTEXT_LEFT, line);
                y += step;
            }
            len = 0;
            line[0] = 0;
            if(!*str)
                break;
        }
        str++;
    }
    return y;
}

//--- Screens ------------------------------------------------------------------

void ui_frame(char const *title)
{
    dclear(CG_BG);
    drect(0, 0, DWIDTH - 1, 25, CG_BAR);
    text(8, 4, C_WHITE, &font_m, "%s", title);
}

void ui_hint(char const *hint)
{
    drect(0, DHEIGHT - 17, DWIDTH - 1, DHEIGHT - 1, CG_BG);
    dline(0, DHEIGHT - 18, DWIDTH - 1, DHEIGHT - 18, C_RGB(24, 24, 24));
    text(8, DHEIGHT - 15, CG_FG, &font_s, "%s", hint);
}

int ui_menu(char const *title, char const *const *items, int count, int start)
{
    enum { ROW = 20, TOP = 30, ROWS = 8 };
    int cur = (start >= 0 && start < count) ? start : 0;
    int scroll = 0;
    if(count <= 0)
        return -1;

    key_wait_release();
    while(1) {
        if(cur < scroll) scroll = cur;
        if(cur >= scroll + ROWS) scroll = cur - ROWS + 1;

        ui_frame(title);
        for(int i = 0; i < ROWS && scroll + i < count; i++) {
            int y = TOP + i * ROW, k = scroll + i;
            if(k == cur)
                drect(0, y, DWIDTH - 1, y + ROW - 1, CG_ACCENT);
            text(12, y + 1, (k == cur) ? C_WHITE : CG_FG, &font_m, "%s", items[k]);
        }
        if(scroll > 0)
            text_right(DWIDTH - 6, 5, C_WHITE, &font_s, "↑");
        if(scroll + ROWS < count)
            text_right(DWIDTH - 6, DHEIGHT - 15, CG_FG, &font_s, "↓");
        ui_hint("OK: open     BACK: leave");
        dupdate();

        int k = key_wait();
        if(k == K_UP)    cur = (cur + count - 1) % count;
        if(k == K_DOWN)  cur = (cur + 1) % count;
        if(k == K_PGUP)  cur = (cur >= ROWS) ? cur - ROWS : 0;
        if(k == K_PGDOWN) cur = (cur + ROWS < count) ? cur + ROWS : count - 1;
        if(k == K_OK || k == K_EXE) {
            key_wait_release();
            return cur;
        }
        if(k == K_BACK) {
            key_wait_release();
            return -1;
        }
    }
}

static bool dialog(char const *title, char const *body, char const *hint)
{
    key_wait_release();
    ui_frame(title);
    text_wrap(12, 36, DWIDTH - 24, CG_FG, &font_m, body);
    ui_hint(hint);
    dupdate();
    while(1) {
        int k = key_wait();
        if(k == K_OK || k == K_EXE) {
            key_wait_release();
            return true;
        }
        if(k == K_BACK) {
            key_wait_release();
            return false;
        }
    }
}

void ui_message(char const *title, char const *body)
{
    dialog(title, body, "OK: continue");
}

bool ui_confirm(char const *title, char const *body)
{
    return dialog(title, body, "OK: yes     BACK: no");
}
