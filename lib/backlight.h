/* backlight.h: fx-CG100 (OS 02.20) backlight control for gint add-ins.

   Drives the hardware directly, the same way the OS 02.20 does it (see REPORT.md):
     - LCD command 0x51 (new display) / register 0x5A1 (old R61524) = PWM duty 0..255
     - LCD command 0xC9 (new) / register 0x5A2 (old) = PWM frequency (index 0..9)
     - Port N bit 4 (PNDR 0xA4050138) = "EN2", the LED driver's high-current range
   No OS call and no world switch are needed: the OS functions are plain register writes.

   Call from gint mode only (not inside gint_world_switch()). Each call waits for
   DMA channel 0 (gint's LCD channel) to finish before touching the LCD bus.
   Before returning to the OS, call backlight_restore() (or nothing: see REPORT.md section 6). */

#ifndef CG100_BACKLIGHT_H
#define CG100_BACKLIGHT_H

#include <stdbool.h>
#include <stdint.h>

/* Number of fine steps: backlight_set() takes 0..BACKLIGHT_MAX.
   0 = off (duty 0), 1 = dimmest visible, BACKLIGHT_MAX = OS level 5 (the OS maximum). */
#define BACKLIGHT_MAX 34

/* Returns false (and the other calls then do nothing) unless this is an fx-CG100 on
   OS 02.20.0000 whose OS RAM holds a sane level (1..5). LCD ID 0x32/0x52 = new display;
   anything else = old R61524, as the OS decides. Must be called once before the others. It reads the
   state the OS left (OS level, duty, EN2) so that backlight_restore() can return to it. */
bool backlight_init(void);

/* Fine level 0..BACKLIGHT_MAX. The OS levels 1..5 are exact table entries
   (fine 20, 24, 29, 31, 34): see backlight_from_os_level(). Out of range is clamped. */
void backlight_set(int level);

/* Current fine level, as last set through this module (or the fine level matching
   the state the OS left, right after backlight_init()). -1 after backlight_set_raw(). */
int backlight_get(void);

/* Fine level that reproduces OS level 1..5 exactly (same EN2, duty, PWM frequency). */
int backlight_from_os_level(int os_level);

/* The OS's own Backlight Level setting (1..5, System > Display Settings). Read-only. */
int backlight_os_level(void);

/* Off: duty 0 and EN2 low, as the OS does at the start of its power-off sequence.
   The panel keeps its image (display is NOT turned off); only the LEDs go dark.
   The level before the call is remembered for backlight_on(). */
void backlight_off(void);

/* The OS's "dimmed after the Backlight timeout" state: EN2 low, 0.21 kHz, duty 10
   (new display) / 0x14 (old display). */
void backlight_dim(void);

/* Back to the level that was set before backlight_off()/backlight_dim(). */
void backlight_on(void);

/* Put everything back to the OS's own setting (its Backlight Level 1..5), exactly as
   the OS's set-level routine 0x80074A7E would, and resync the OS's RAM copies. */
void backlight_restore(void);

/* Raw access, for experiments. en2: 0/1. duty: 0..255. freq_index: 0..9
   (0 = 54.9 kHz ... 5 = 3.43 kHz ... 9 = 0.21 kHz; labels from the OS test menu).
   With BACKLIGHT_ALLOW_BOOST undefined, en2=1 caps duty at 0xA0 (OS maximum). */
void backlight_set_raw(int en2, int duty, int freq_index);

#endif /* CG100_BACKLIGHT_H */
