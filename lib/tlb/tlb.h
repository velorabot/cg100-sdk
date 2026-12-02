/* Copied from CGDoom for the fx-CG100 (src/gint/cgd_gint.h, the tlb part, GPL-2.0) by lib/tlb/port.py.
   Do not edit: change port.py and run it again. */

#ifndef CG_TLB_H
#define CG_TLB_H

#include <stdbool.h>
#include <stdint.h>

/* safe: safe start (DEL held at launch): the miss handler
   only, no P2 executor (no pinning, no ldtlb), as when the executor cannot
   be set up */
void gtlb_init(bool safe, uint32_t image_size);
/* Verify the snapshot after a world switch; rewrite missing pages. */
void gtlb_repair(void);
/* Exit normalisation (unpin, URB restore). Called from main.c's destructor
   on every exit path, after gwad_quit(). */
void gtlb_quit(void);
typedef struct {
	int pages;          /* our 64 KiB pages found in the UTLB snapshot */
	bool handler;       /* own TLB-miss handler installed at VBR+0x400 */
	int checks;         /* gtlb_repair() calls */
	int repairs;        /* entries rewritten by gtlb_repair() */
	uint32_t *misses;   /* counter incremented by the miss handler */
	int pinned;         /* image pages pinned above MMUCR.URB (0: none) */
	int urb_orig;       /* MMUCR.URB found at startup (MPM: 54) */
	int urb;            /* MMUCR.URB while pinned */
	int urb_fixes;      /* times gtlb_repair() found URB changed */
	int last_repairs;   /* entries rewritten by the last gtlb_repair() */
	bool executor;      /* P2 UTLB executor available (pin/repair/unpin) */
	bool safe;          /* safe start: executor not used */
} gtlb_stats_t;
extern gtlb_stats_t gtlb_stats;

/* tlbplan.c: UTLB layout planning, pure logic (host-tested in
   tests/gint-host). Pages are the 64 KiB pages of [0x00300000,
   0x00700000); slots are the 64 UTLB entries. */
#define GTLB_SLOTS      64
#define GTLB_PAGES      64
#define GTLB_ROM_BASE   0x00300000u
#define GTLB_ADDR_V     0x00000100u   /* address array: valid bit */
#define GTLB_DATA_V     0x00000100u   /* data array / PTEL: valid bit */
#define GTLB_ADDR_VPN   0xfffffc00u
#define GTLB_DATA_PPN   0x1ffffc00u
#define GTLB_VPN64      0xffff0000u   /* 64 KiB page of an address */
/* Keep at least this many replaceable slots for the OS when pinning */
#define GTLB_MIN_REPLACEABLE 16
/* Capacity of the operation buffer handed to cgd_tlb_apply() */
#define GTLB_MAX_OPS    (GTLB_PAGES + 8)

typedef struct {
	uint32_t pteh;      /* VPN | ASID (0 for "not one of our pages") */
	uint32_t ptel;      /* PTEL value; 0 = page not in the snapshot */
} gtlb_entry_t;

/* Copy of the UTLB address and data arrays (memory-mapped reads) */
typedef struct {
	uint32_t addr[GTLB_SLOTS];
	uint32_t data[GTLB_SLOTS];
} gtlb_view_t;
/* Read the UTLB, for the Diagnostics probe */
void gtlb_read_view(gtlb_view_t *v);

/* One UTLB write, performed by cgd_tlb_apply() (tlbh.S) as
   MMUCR.URC = slot; PTEH = pteh; PTEL = ptel; ldtlb. Before a valid load,
   the executor invalidates every OTHER valid slot that maps the same
   64 KiB page, so the UTLB never holds two entries for one address (a
   multiple hit resets the CPU). Layout known to tlbh.S: 12 bytes. */
typedef struct {
	uint32_t slot;
	uint32_t pteh;
	uint32_t ptel;
} gtlb_op_t;

/* Reference semantics of cgd_tlb_apply() for one op (planner, tests) */
void gtlb_view_apply(gtlb_view_t *v, gtlb_op_t const *op);
/* Plan pinning of image pages 0..n-1 into the n slots just below urb
   (slots urb-n .. urb-1); the caller then sets MMUCR.URB = urb-n. Updates
   v and slot[] (displaced pages get slot -1: reloaded on demand by the
   miss handler). Returns the number of ops, 0 if pinning was refused
   (nothing changed), and sets *new_urb. */
int gtlb_plan_pin(gtlb_view_t *v, gtlb_entry_t const *table, int8_t *slot,
	int n, int urb, gtlb_op_t *ops, int max_ops, int *new_urb);
/* Plan the repair after a world switch: every page with slot[p] >= 0 that
   is not in its slot is rewritten there, except unpinned pages
   (slot[p] < pin_lo) that the miss handler reloaded elsewhere. Pinned
   pages found elsewhere are moved back. Updates v; returns the op count. */
int gtlb_plan_repair(gtlb_view_t *v, gtlb_entry_t const *table,
	int8_t const *slot, int pin_lo, gtlb_op_t *ops, int max_ops);
/* Restrict slot[] to the image pages 0..n-1 (n <= 0: keep all): only
   they are repaired after world switches */
void gtlb_track_image(int8_t *slot, int n);
/* Plan the exit normalisation: every snapshot page p (slot_orig[p] >= 0)
   back in slot_orig[p] and in no other slot (the executor drops the other
   copies). Pages already alone in their slot are skipped. Updates v;
   returns the op count. */
int gtlb_plan_unpin(gtlb_view_t *v, gtlb_entry_t const *table,
	int8_t const *slot_orig, gtlb_op_t *ops, int max_ops);
/* MMUCR value with URB = urb and URC = 0 (other fields kept, TI clear) */
uint32_t gtlb_mmucr_with_urb(uint32_t mmucr, int urb);
static inline int gtlb_mmucr_urb(uint32_t mmucr) { return (mmucr >> 18) & 63; }

#endif
