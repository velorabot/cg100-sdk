/* cg: remote link. With the calculator on USB, the laptop's `cg100-remote`
   can take screenshots and press keys in any add-in built on this base.

   gint's fxlink bulk interface carries the messages. Screenshots are gint's
   standard "fxlink/image" message. Keys are our own message, application "cg":
     type "keys": payload = the codes of the keys held down (0 to 8 bytes);
                  replaces the previous set, so an empty payload releases all
     type "shot": no payload; answer with a screenshot of what is on screen
     type "osshot": no payload; answer with the OS's screen buffer instead
                  (the MPM menu as it was when the add-in was launched)
     types "putb", "putc", "pute", "putv": a file upload in chunks, in parts
                  when it's big (putrecv.c)
     type "restart": leave the add-in with code 3; MPM then starts it again
                  (from storage, so a file sent with "put" takes effect)
   keys.c merges the remote keys into every keyboard reading. */
#include "cg.h"

#include <gint/usb.h>
#include <gint/usb-ff-bulk.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <gint/defs/timeout.h>
#include "backlight.h"
#include "putrecv.h"

static bool g_open;
static char g_putlast[64] = "putstat none";
static bool g_putlast_read;
uint8_t cg_remote_rows[12];   /* same layout as the matrix rows in keys.c */

bool cg_remote_start(void)
{
    if(g_open)
        return true;
    if(!g_putlast_read) {
        g_putlast_read = true;
        char t[64];
        int n = file_read("PUTLAST.TXT", t, sizeof t - 1);
        if(n > 0) { t[n] = 0; memcpy(g_putlast, t, n + 1); }
        put_state(g_putlast);
    }
    usb_interface_t const *interfaces[] = { &usb_ff_bulk, NULL };
    /* Does not wait for a host: with no cable this returns at once */
    g_open = (usb_open(interfaces, GINT_CALL_NULL) == 0);
    return g_open;
}

void cg_remote_stop(void)
{
    if(g_open)
        usb_close();
    g_open = false;
    memset(cg_remote_rows, 0, sizeof cg_remote_rows);
}

bool cg_remote_connected(void)
{
    return g_open && usb_is_open();
}

/* The OS's own screen buffer (384 x 216 at 0xAC000000 on OS 02.00 and 02.20).
   Nothing touches it while an add-in runs, so it still holds the last screen
   the OS world drew: the MPM menu the add-in was launched from. */
static void os_screenshot(void)
{
    enum { W = 384, H = 216 };
    usb_fxlink_header_t header;
    usb_fxlink_image_t sub;
    int size = W * H * 2;

    usb_fxlink_fill_header(&header, "fxlink", "image", size + sizeof sub);
    sub.width = __builtin_bswap32(W);
    sub.height = __builtin_bswap32(H);
    sub.pixel_format = __builtin_bswap32(USB_FXLINK_IMAGE_RGB565);

    int pipe = usb_ff_bulk_output();
    usb_write_sync(pipe, &header, sizeof header, false);
    usb_write_sync(pipe, &sub, sizeof sub, false);
    usb_write_sync(pipe, (void const *)0xac000000, size, false);
    usb_commit_sync(pipe);
}

/* File upload: putrecv.c has the protocol; these are its ends on the link */
int put_io_read(void *dst, uint32_t size)
{
    uint32_t got = 0;
    while(got < size) {
        timeout_t tm = timeout_make_ms(2000);
        int n = usb_read_sync_timeout(usb_ff_bulk_input(), (uint8_t *)dst + got, size - got, false, &tm);
        if(n <= 0)
            return -1;
        got += n;
    }
    return 0;
}

void put_io_reply(char const *text)
{
    usb_fxlink_text(text, 0);
}

/* Saving a big add-in takes the OS a long while; reopening the USB link
   afterwards in the same run proved unreliable (the calculator never came
   back). So: close the link, save, note the result in PUTLAST.TXT and leave
   with code 3; MPM starts the (new) add-in, which opens a fresh link, and
   the laptop asks "putstat" for the result (or sends the next part). */
static void put_end(void)
{
    char t[80];
    usb_close();
    put_save(t, sizeof t);
    exit(3);
}

/* The result of the last put, read once before the link opens: a file call
   while a message is being handled closes the link under the reply and the
   reply then waits forever (the calculator froze after every put). */

static void put_stat(void)
{
    usb_fxlink_text(g_putlast, 0);
}

void cg_remote_poll(void)
{
    if(!g_open || !usb_is_open())
        return;

    usb_fxlink_header_t h;
    while(usb_fxlink_handle_messages(&h)) {
        bool ours = !strncmp(h.application, "cg", 16);

        if(ours && !strncmp(h.type, "keys", 16) && h.size <= 8) {
            uint8_t codes[8];
            if(h.size > 0)
                usb_read_sync(usb_ff_bulk_input(), codes, h.size, false);
            memset(cg_remote_rows, 0, sizeof cg_remote_rows);
            for(uint32_t i = 0; i < h.size; i++) {
                int row = codes[i] >> 4, col = 7 - (codes[i] & 15);
                if(row < 12 && col >= 0)
                    cg_remote_rows[row] |= 1 << col;
            }
        }
        else if(ours && !strncmp(h.type, "shot", 16)) {
            if(h.size > 0)
                usb_fxlink_drop_transaction();
            usb_fxlink_screenshot(true);
        }
        else if(ours && !strncmp(h.type, "putb", 16)) put_begin(h.size);
        else if(ours && !strncmp(h.type, "putc", 16)) put_chunk(h.size);
        else if(ours && !strncmp(h.type, "pute", 16)) {
            if(h.size > 0) usb_fxlink_drop_transaction();
            put_end();
        }
        else if(ours && !strncmp(h.type, "mem", 16)) {
            /* where memory comes from: the biggest block malloc gives (and
               its address), next to the stack, VRAM and our own code */
            char t[160];
            uint32_t best = 0; void *at = NULL;
            for(uint32_t s = 4u << 20; s >= 16u << 10; s -= 16u << 10) {
                void *q = malloc(s);
                if(q) { best = s; at = q; free(q); break; }
            }
            int local;
            snprintf(t, sizeof t, "mem max %u at %p..%p stack %p vram %p code %p",
                (unsigned)best, at, (char *)at + best, (void *)&local, (void *)gint_vram, (void *)&put_begin);
            usb_fxlink_text(t, 0);
        }
        else if(ours && !strncmp(h.type, "bl", 16)) {
            /* backlight from the laptop (dim or off while testing): 0..34, 255 = OS setting */
            uint8_t v = 255;
            if(h.size >= 1) usb_read_sync(usb_ff_bulk_input(), &v, 1, false);
            if(h.size > 1) usb_fxlink_drop_transaction();
            static bool init;
            if(!init) init = backlight_init();
            char t[32];
            if(!init) snprintf(t, sizeof t, "bl unavailable");
            else {
                if(v == 255) backlight_restore(); else backlight_set(v);
                snprintf(t, sizeof t, "bl %d", backlight_get());
            }
            usb_fxlink_text(t, 0);
        }
        else if(ours && !strncmp(h.type, "putv", 16)) {
            if(h.size > 0) usb_fxlink_drop_transaction();
            put_version();
        }
        else if(ours && !strncmp(h.type, "putstat", 16)) {
            put_stat();
        }
        else if(ours && !strncmp(h.type, "restart", 16)) {
            if(h.size > 0)
                usb_fxlink_drop_transaction();
            usb_fxlink_text("restarting", 0);
            exit(3);                 /* gint returns 3 to MPM, which starts us again */
        }
        else if(ours && !strncmp(h.type, "osshot", 16)) {
            if(h.size > 0)
                usb_fxlink_drop_transaction();
            os_screenshot();
        }
        else if(h.size > 0)
            usb_fxlink_drop_transaction();
    }
}
