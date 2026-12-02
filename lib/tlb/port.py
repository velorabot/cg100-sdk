#!/usr/bin/env python3
"""Regenerate tlb.c, tlbh.S, tlbplan.c and tlb.h from CGDoom's sources.

    port.py <cgdoom-cg100>/src/gint

Changes made to the copies (GPL-2.0, same as CGDoom):
  - "cgd_gint.h" -> "tlb.h" (the gtlb declarations only)
  - buffers come from the P1 "_ld1" heap explicitly, not malloc()
  - gtlb_init() takes the image size instead of reading gmem_stats
  - the PL_Log() calls are removed
"""
import re, sys, os
src = sys.argv[1]
here = os.path.dirname(os.path.abspath(__file__))
NOTE = ("/* Copied from CGDoom for the fx-CG100 (src/gint/%s, GPL-2.0) by lib/tlb/port.py.\n"
        "   Do not edit: change port.py and run it again. */\n\n")

h = open(f"{src}/cgd_gint.h").read()
a = h.index("/* safe: safe start")
b = h.index("static inline int gtlb_mmucr_urb")
b = h.index("\n", b) + 1
body = h[a:b].replace("void gtlb_init(bool safe);", "void gtlb_init(bool safe, uint32_t image_size);")
open(f"{here}/tlb.h", "w").write(
    NOTE % "cgd_gint.h, the tlb part" +
    "#ifndef CG_TLB_H\n#define CG_TLB_H\n\n#include <stdbool.h>\n#include <stdint.h>\n\n"
    + body + "\n#endif\n")

c = open(f"{src}/tlb.c").read()
c = c.replace('#include "cgd_gint.h"', '#include "tlb.h"\n\n#include <gint/kmalloc.h>')
c = c.replace("malloc(GTLB_MAX_OPS * sizeof *ops)", 'kmalloc(GTLB_MAX_OPS * sizeof *ops, "_ld1")')
c = c.replace("\t\tfree(ops);", "\t\tkfree(ops);")
c = c.replace("g_table = malloc(GTLB_PAGES * sizeof *g_table + 4);",
              'g_table = kmalloc(GTLB_PAGES * sizeof *g_table + 4, "_ld1");\n'
              "\tif(g_table && ((uintptr_t)g_table >> 29) != 4) {\t/* must be P1 */\n"
              "\t\tkfree(g_table);\n\t\tg_table = NULL;\n\t}")
c = c.replace("void gtlb_init(bool safe)\n", "void gtlb_init(bool safe, uint32_t image_size)\n")
c = c.replace("gmem_stats.image_size", "image_size")
c, n1 = re.subn(r"\tif\(!gtlb_stats\.executor\)\n\t\tPL_Log\(.*?\);\n", "", c, flags=re.S)
c, n2 = re.subn(r"\tif\(count > 0 \|\| fix_urb\)\n\t\tPL_Log\(.*?\);\n", "", c, flags=re.S)
assert n1 == 1 and n2 == 1 and "PL_Log" not in c and "malloc(" not in c.replace("kmalloc(", "")
open(f"{here}/tlb.c", "w").write(NOTE % "tlb.c" + c)

p = open(f"{src}/tlbplan.c").read().replace('#include "cgd_gint.h"', '#include "tlb.h"')
open(f"{here}/tlbplan.c", "w").write(NOTE % "tlbplan.c" + p)
open(f"{here}/tlbh.S", "w").write(NOTE % "tlbh.S" + open(f"{src}/tlbh.S").read())
print("tlb port written")
