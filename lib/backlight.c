/* backlight.c: fx-CG100 (OS 02.20) backlight control for gint add-ins.
   See backlight.h for the API and REPORT.md for where every constant comes from.

   [V] = verified from the OS 02.20 disassembly (address given)
   [G] = guess / design choice, not from the OS code */

#include "backlight.h"

#include <string.h>
#include <gint/hardware.h>
#include <gint/dma.h>
#include <gint/cpu.h>

/* ---------------------------------------------------------------------------
   Hardware (all [V])
   --------------------------------------------------------------------------- */

/* LCD data/command port, 16-bit, P2. [V 0x80074B02: mov #-76; shll8; shll16] */
#define LCD   ((volatile uint16_t *)0xB4000000)
/* Port R data: bit 4 = LCD RS (0 = command, 1 = data). [V lcd_select 0x80075090] */
#define PRDR  ((volatile uint8_t *)0xA405013C)
/* Port N data: bit 4 = backlight "EN2" (high-current range). [V set_level 0x80074AA0] */
#define PNDR  ((volatile uint8_t *)0xA4050138)
#define EN2_BIT 0x10

#define synco() __asm__ volatile (".word 0x00ab" ::: "memory")

/* OS 02.20 RAM, all below gint's memory (gint static RAM starts at 0x8C160000). [V] */
#define OS_DUTY_SHADOW  ((volatile uint32_t *)0x8C04D7CC) /* last 0x51 value, new display  */
#define OS_LEVEL_APPLIED ((volatile uint8_t *)0x8C0B11B8)  /* level index applied now 0..5  */
#define OS_LEVEL_USER    ((volatile uint8_t *)0x8C0B11B9)  /* System > Backlight Level 1..5 */

/* New-display controller IDs read from command 0xDA (second read). [V 0x80073ED4] */
#define LCD_ID_NEW_A 0x32
#define LCD_ID_NEW_B 0x52

/* OS tables, copied from 0x803E0BE0.. [V]. Index = OS level 0..6 (OS uses 1..5;
   0 = old-display dim target; 6 is in the table but no OS path was seen using it). */
static uint8_t const os_en2[7]  = { 0, 0, 0, 0, 1, 1, 1 };                   /* 0x803E0BE0 */
static uint8_t const os_duty[7] = { 0x14, 0x4B, 0x78, 0xD2, 0x6E, 0xA0, 0xC8 }; /* 0x803E0BE7 */

/* PWM frequency, index 0..9 (54.9 kHz .. 0.21 kHz, labels at 0x80487D0C).
   Old R61524 register 0x5A2 value [V 0x803E0BEE]; new controller command 0xC9
   parameters p1, p2, p3 [V 0x803E0BF8, 0x803E0C02, 0x803E0C0C], then a fixed 0x01. */
static uint8_t const pwm_old_5a2[10] = { 0x00,0x01,0x02,0x03,0x07,0x0F,0x1F,0x3F,0x7F,0xFF };
static uint8_t const pwm_c9_p1[10]   = { 0x04,0x04,0x04,0x04,0x04,0x04,0x04,0x04,0x04,0x14 };
static uint8_t const pwm_c9_p2[10]   = { 0x01,0x02,0x03,0x04,0x09,0x12,0x24,0x48,0x91,0x29 };
static uint8_t const pwm_c9_p3[10]   = { 0x23,0x47,0x6A,0x8D,0x1C,0x39,0x56,0xAD,0x59,0xA0 };
#define PWM_FAST 5  /* 3.43 kHz: OS levels 2..5          [V set_level 0x80074ABE] */
#define PWM_SLOW 9  /* 0.21 kHz: OS level 1 and the dimmer [V 0x80074AC2, 0x80074A08] */

/* ---------------------------------------------------------------------------
   Fine table [G]: piecewise geometric between the OS levels, which are exact.
   b = duty with EN2 low, ~K * duty with EN2 high; K is unknown (the OS order only
   proves K > 210/110 = 1.9), so step 30 (EN2 low, 0xF0) may be brighter than step 31
   if K < 2.2. PWM_SLOW is used up to the OS level-1 duty, as the OS does.
   --------------------------------------------------------------------------- */
typedef struct { uint8_t en2, duty, pwm; } bl_state_t;

static bl_state_t const fine[] = {
    {0, 0x00, PWM_SLOW}, /*  0  off */
    {0, 0x01, PWM_SLOW}, /*  1 */
    {0, 0x02, PWM_SLOW}, /*  2 */
    {0, 0x03, PWM_SLOW}, /*  3 */
    {0, 0x04, PWM_SLOW}, /*  4 */
    {0, 0x05, PWM_SLOW}, /*  5 */
    {0, 0x06, PWM_SLOW}, /*  6 */
    {0, 0x08, PWM_SLOW}, /*  7 */
    {0, 0x0A, PWM_SLOW}, /*  8  = OS dimmed state (new display) */
    {0, 0x0C, PWM_SLOW}, /*  9 */
    {0, 0x0E, PWM_SLOW}, /* 10 */
    {0, 0x11, PWM_SLOW}, /* 11 */
    {0, 0x14, PWM_SLOW}, /* 12  = OS dimmed state (old display) */
    {0, 0x18, PWM_SLOW}, /* 13 */
    {0, 0x1C, PWM_SLOW}, /* 14 */
    {0, 0x21, PWM_SLOW}, /* 15 */
    {0, 0x27, PWM_SLOW}, /* 16 */
    {0, 0x2E, PWM_SLOW}, /* 17 */
    {0, 0x36, PWM_SLOW}, /* 18 */
    {0, 0x3F, PWM_SLOW}, /* 19 */
    {0, 0x4B, PWM_SLOW}, /* 20  = OS level 1 */
    {0, 0x54, PWM_FAST}, /* 21 */
    {0, 0x5F, PWM_FAST}, /* 22 */
    {0, 0x6B, PWM_FAST}, /* 23 */
    {0, 0x78, PWM_FAST}, /* 24  = OS level 2 */
    {0, 0x86, PWM_FAST}, /* 25 */
    {0, 0x96, PWM_FAST}, /* 26 */
    {0, 0xA8, PWM_FAST}, /* 27 */
    {0, 0xBC, PWM_FAST}, /* 28 */
    {0, 0xD2, PWM_FAST}, /* 29  = OS level 3 (OS default) */
    {0, 0xF0, PWM_FAST}, /* 30 */
    {1, 0x6E, PWM_FAST}, /* 31  = OS level 4 */
    {1, 0x7D, PWM_FAST}, /* 32 */
    {1, 0x8D, PWM_FAST}, /* 33 */
    {1, 0xA0, PWM_FAST}, /* 34  = OS level 5 (OS maximum) */
};
static int const os_to_fine[6] = { 8, 20, 24, 29, 31, 34 }; /* [0] = dimmed */

/* BACKLIGHT_MAX in the header must match the table */
_Static_assert(sizeof fine / sizeof fine[0] == BACKLIGHT_MAX + 1, "fine table size");

/* ---------------------------------------------------------------------------
   State
   --------------------------------------------------------------------------- */
static bool ready;
static bool new_lcd;
static int cur_fine;          /* -1 = custom raw state */
static int saved_fine;        /* for backlight_on() */
static int cur_pwm = -1;      /* last PWM index sent (-1 = unknown, always send) */
static bl_state_t cur;

/* ---------------------------------------------------------------------------
   LCD bus, same sequence as the OS's lcd_select() 0x80075090 [V]
   --------------------------------------------------------------------------- */
static void lcd_cmd(uint16_t cmd)
{
    *PRDR &= ~0x10;
    synco();
    *LCD = cmd;
    synco();
    *PRDR |= 0x10;
    synco();
}

static void lcd_data(uint16_t v)
{
    *LCD = v;
    synco();
}

static uint16_t lcd_read(void)
{
    return *LCD;
}

/* Wait for gint's LCD DMA (channel 0) and block interrupts around one bus
   transaction, so that nothing else switches RS or the command mid-way. */
static void bus_begin(void)
{
    dma_transfer_wait(0);
    cpu_atomic_start();
}

static void bus_end(void)
{
    cpu_atomic_end();
}

/* ---------------------------------------------------------------------------
   Primitive writes, mirroring the OS functions
   --------------------------------------------------------------------------- */

/* = OS 0x80074AF8 bl_set_duty() [V] */
static void hw_duty(uint8_t duty)
{
    if(new_lcd) {
        lcd_cmd(0x51);
        lcd_data(duty);
        *OS_DUTY_SHADOW = duty;      /* the OS does this too (0x80074B4A) */
    }
    else {
        lcd_cmd(0x5A1);
        lcd_data(duty);
    }
}

/* = OS 0x80074B92 bl_set_pwm_freq() [V] */
static void hw_pwm(int idx)
{
    if(idx < 0) idx = 0;
    if(idx > 9) idx = 9;
    if(new_lcd) {
        lcd_cmd(0xC9);
        lcd_data(pwm_c9_p1[idx]);
        lcd_data(pwm_c9_p2[idx]);
        lcd_data(pwm_c9_p3[idx]);
        lcd_data(0x01);
    }
    else {
        lcd_cmd(0x5A2);
        lcd_data(pwm_old_5a2[idx]);
    }
    cur_pwm = idx;
}

static void hw_en2(int on)
{
    if(on) *PNDR |= EN2_BIT;
    else   *PNDR &= ~EN2_BIT;
    synco();
}

/* Apply a state. Order [G]: when EN2 goes up, lower/set the duty first; when it
   goes down, drop EN2 first. This never passes through "EN2 high + old high duty",
   which the OS's own order (EN2, PWM, duty) briefly does. */
static void apply(bl_state_t s, int os_level_for_ram)
{
    int en2_now = (*PNDR & EN2_BIT) != 0;

    bus_begin();
    if(s.en2 && !en2_now) {
        hw_duty(s.duty);
        if(s.pwm != cur_pwm) hw_pwm(s.pwm);
        hw_en2(1);
    }
    else {
        if(!s.en2) hw_en2(0);
        if(s.pwm != cur_pwm) hw_pwm(s.pwm);
        hw_duty(s.duty);
    }
    bus_end();

    cur = s;
    /* Applied level as the OS sees it. 0 = "dimmed": the OS will not dim further
       (0x8029C530: needs applied != 0) and, back in the OS, its key loop
       0x8029C392 re-applies the user level on the next key because applied != user. */
    *OS_LEVEL_APPLIED = (uint8_t)os_level_for_ram;
}

static int os_level_of_fine(int f)
{
    for(int l = 1; l <= 5; l++) if(os_to_fine[l] == f) return l;
    return 0;
}

/* ---------------------------------------------------------------------------
   API
   --------------------------------------------------------------------------- */

bool backlight_init(void)
{
    ready = false;
    if(gint[HWCALC] != HWCALC_FXCG100) return false;
    if(memcmp((void *)0x80020020, "02.20.0000", 10)) return false;
    int user = *OS_LEVEL_USER;
    if(user < 1 || user > 5) return false;     /* OS RAM not what we expect */

    bus_begin();
    /* = OS 0x80073ED4: command 0xDA, read twice, keep the second */
    lcd_cmd(0xDA);
    (void)lcd_read();
    uint16_t id = lcd_read();
    bus_end();
    new_lcd = (id == LCD_ID_NEW_A || id == LCD_ID_NEW_B);

    /* Current state as the OS left it */
    int applied = *OS_LEVEL_APPLIED;
    cur.en2 = (*PNDR & EN2_BIT) != 0;
    if(new_lcd) {
        cur.duty = (uint8_t)*OS_DUTY_SHADOW;
    }
    else {
        bus_begin();
        lcd_cmd(0x5B0);                      /* = OS 0x80074B56 */
        (void)lcd_read();
        cur.duty = (uint8_t)lcd_read();
        bus_end();
    }
    cur.pwm = (applied >= 2) ? PWM_FAST : PWM_SLOW;
    cur_pwm = -1;                            /* unknown: resend on first change */

    /* nearest fine level */
    cur_fine = os_to_fine[user];
    for(int i = 0; i <= BACKLIGHT_MAX; i++)
        if(fine[i].en2 == cur.en2 && fine[i].duty == cur.duty) { cur_fine = i; break; }
    saved_fine = cur_fine;
    ready = true;
    return true;
}

void backlight_set(int level)
{
    if(!ready) return;
    if(level < 0) level = 0;
    if(level > BACKLIGHT_MAX) level = BACKLIGHT_MAX;
    apply(fine[level], os_level_of_fine(level));
    cur_fine = level;
}

int backlight_get(void)
{
    return cur_fine;
}

int backlight_from_os_level(int os_level)
{
    if(os_level < 1) os_level = 1;
    if(os_level > 5) os_level = 5;
    return os_to_fine[os_level];
}

int backlight_os_level(void)
{
    return *OS_LEVEL_USER;
}

void backlight_off(void)
{
    if(!ready) return;
    if(cur_fine != 0 && cur_fine != os_to_fine[0]) saved_fine = cur_fine;
    /* The OS power-off path 0x80074672 does exactly "0x51 <- 0" first [V];
       EN2 low as in every low OS level [V]. */
    bl_state_t s = { 0, 0x00, (cur_pwm >= 0) ? (uint8_t)cur_pwm : PWM_SLOW };
    apply(s, 0);
    cur_fine = 0;
}

void backlight_dim(void)
{
    if(!ready) return;
    if(cur_fine != 0 && cur_fine != os_to_fine[0]) saved_fine = cur_fine;
    /* = end state of the OS dimmer 0x800749B6 (target duty 10 new / 0x14 old,
       EN2 low, PWM_SLOW), without its 2-units-per-step fade. [V] */
    bl_state_t s = { 0, new_lcd ? 0x0A : 0x14, PWM_SLOW };
    apply(s, 0);
    cur_fine = new_lcd ? 8 : 12;
}

void backlight_on(void)
{
    if(!ready) return;
    backlight_set(saved_fine);
}

void backlight_restore(void)
{
    if(!ready) return;
    int l = *OS_LEVEL_USER;
    if(l < 1) l = 1;
    if(l > 5) l = 5;
    /* = OS set_level 0x80074A7E [V], in the OS's own order */
    bus_begin();
    hw_en2(os_en2[l]);
    hw_pwm(l >= 2 ? PWM_FAST : PWM_SLOW);
    hw_duty(os_duty[l]);
    bus_end();
    *OS_LEVEL_APPLIED = (uint8_t)l;
    cur.en2 = os_en2[l];
    cur.duty = os_duty[l];
    cur.pwm = (l >= 2) ? PWM_FAST : PWM_SLOW;
    cur_fine = os_to_fine[l];
    saved_fine = cur_fine;
}

void backlight_set_raw(int en2, int duty, int freq_index)
{
    if(!ready) return;
    if(duty < 0) duty = 0;
    if(duty > 255) duty = 255;
    if(freq_index < 0) freq_index = 0;
    if(freq_index > 9) freq_index = 9;
#ifndef BACKLIGHT_ALLOW_BOOST
    /* Never above what the OS itself drives (EN2 high, duty 0xA0 = level 5). */
    if(en2 && duty > os_duty[5]) duty = os_duty[5];
#endif
    bl_state_t s = { (uint8_t)(en2 != 0), (uint8_t)duty, (uint8_t)freq_index };
    apply(s, 0);
    cur_fine = -1;
}
