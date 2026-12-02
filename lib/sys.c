/* cg: start-up, clock, memory. */
#include "cg.h"
#include "tlb/tlb.h"

#include <gint/clock.h>
#include <gint/hardware.h>
#include <gint/kmalloc.h>
#include <gint/timer.h>
#include <stdlib.h>
#include <string.h>

/* Provided by the CG100 gint fork: which OS address table gint picked. */
extern int gint_cg100_get_CASIOWIN_API(void);

#define TICK_MS 4
#define KEYSC ((volatile uint16_t *)0xa44b0000)

static char g_os[11];
static volatile uint32_t g_ms;
static int g_timer = -1;
static volatile bool g_chord_on = true;
static volatile int g_chord_ms;
static volatile bool g_abort_armed;

/* Set to true before cg_init() to show each start-up step on screen. If the
   add-in dies while starting, the last line shown names the step. */
bool cg_trace = false;
/* The remote link is opened by cg_init() unless this is set to false first. */
bool cg_remote = true;

static void trace(int step, char const *what)
{
    if(!cg_trace)
        return;
    if(step == 1)
        dclear(C_WHITE);
    dprint(8, 8 + 14 * (step - 1), C_BLACK, "start %d: %s", step, what);
    dupdate();
}

char const *cg_os_version(void)
{
    if(!g_os[0]) {
        char const *v = (char const *)0x80020020;
        for(int i = 0; i < 10; i++)
            g_os[i] = (v[i] >= 0x20 && v[i] < 0x7f) ? v[i] : '?';
    }
    return g_os;
}

static bool supported(void)
{
    if(gint[HWCALC] != HWCALC_FXCG100)
        return false;
    char const *v = cg_os_version();
    int api = gint_cg100_get_CASIOWIN_API();
    return (!memcmp(v, "02.20.0000", 10) && api == 3)
        || (!memcmp(v, "02.00.0000", 10) && api == 2);
}

/* Linker symbols (gint's fxcg50.ld): the sections copied out of the image.
   The furthest end is the end of the binary. */
extern char srom[], ldata[], sdata[], lilram[], silram[], lxyram[], sxyram[];

uint32_t cg_image_size(void)
{
    uintptr_t end = 0x00300000u + (uintptr_t)srom, e;
    e = (uintptr_t)ldata + (uintptr_t)sdata;
    if(e > end) end = e;
    e = (uintptr_t)lilram + (uintptr_t)silram;
    if(e > end) end = e;
    e = (uintptr_t)lxyram + (uintptr_t)sxyram;
    if(e > end) end = e;
    return end - 0x00300000u;
}

/* 250 Hz. Also watches the kill chord, so it works inside an endless loop:
   SHIFT (0x71) + 7 (0x41) + 3 (0x23) + AC (0x07), read from the raw matrix. */
static int tick(void)
{
    g_ms += TICK_MS;

    bool chord = g_chord_on
        && (KEYSC[3] & 0x4000)    /* row 7, column 6: SHIFT */
        && (KEYSC[2] & 0x0040)    /* row 4, column 6: 7 */
        && (KEYSC[1] & 0x0010)    /* row 2, column 4: 3 */
        && (KEYSC[0] & 0x0001);   /* row 0, column 0: AC */
    g_chord_ms = chord ? g_chord_ms + TICK_MS : 0;
    if(g_chord_ms >= 2000 && g_abort_armed) {
        g_abort_armed = false;
        abort();   /* gint runs the destructors, then returns to MPM */
    }
    return TIMER_CONTINUE;
}

void cg_kill_chord(bool enabled)
{
    g_chord_on = enabled;
}

uint32_t cg_ms(void)
{
    return g_ms;
}

void cg_sleep_ms(int ms)
{
    if(ms > 0)
        sleep_us((uint64_t)ms * 1000);
}

size_t cg_ram_free(void)
{
    static char const *const arenas[] = { "_uram", "_ld1" };
    size_t total = 0;
    for(int i = 0; i < 2; i++) {
        kmalloc_arena_t *a = kmalloc_get_arena(arenas[i]);
        if(!a)
            continue;
        kmalloc_gint_stats_t *s = kmalloc_get_gint_stats(a);
        if(s)
            total += s->free_memory;
    }
    return total;
}

/* fxlibc leaves %f/%e/%g out of printf unless asked (it saves space) */
extern void __printf_enable_fp(void);

bool cg_init(void)
{
    __printf_enable_fp();
    /* No OS call, heap or UTLB change before this check. */
    if(!supported()) {
        dclear(C_WHITE);
        dtext(8, 8, C_BLACK, "This add-in needs an fx-CG100 on OS 02.20 or 02.00.");
        dprint(8, 24, C_BLACK, "This OS: %s", cg_os_version());
        dupdate();
        sleep_ms(4000);
        return false;
    }

    /* The OS heap is replaced by a refusing arena (noosheap.c); drop it from
       the list too, so malloc() only ever uses our own RAM. */
    trace(1, "calculator and OS accepted");
    kmalloc_arena_t *os = kmalloc_get_arena("_os");
    if(os)
        kmalloc_remove_arena(os);

    /* DEL held: safe start, before the UTLB is touched. */
    bool safe = (KEYSC[2] & 0x0008) != 0;   /* row 4, column 3 */
    trace(2, safe ? "protecting code pages (safe start)" : "protecting code pages");
    gtlb_init(safe, cg_image_size());
    trace(3, "starting the clock");

    g_ms = 0;
    g_timer = timer_configure(TIMER_ANY, TICK_MS * 1000, GINT_CALL(tick));
    if(g_timer >= 0) {
        g_abort_armed = true;
        timer_start(g_timer);
    }

    /* The remote link (screenshots and key presses from the laptop). Skipped
       on a safe start. */
    if(cg_remote && !safe) {
        trace(4, "opening the USB link");
        cg_remote_start();
    }
    trace(5, "waiting for keys to be released");
    key_wait_release();
    keys_update();
    trace(6, "started");
    return true;
}

void cg_quit(void)
{
    key_wait_release();
    cg_remote_stop();
    g_abort_armed = false;
    if(g_timer >= 0) {
        timer_stop(g_timer);
        g_timer = -1;
    }
}

/* Put MPM's page layout back on every way out, abort() included: gint runs
   destructors after exit() and after abort(). */
__attribute__((destructor))
static void cg_unprotect(void)
{
    g_abort_armed = false;
    gtlb_quit();
}
