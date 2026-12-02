/* cg: gint's last-resort heap is the OS heap, reached through OS calls. This
   definition replaces it at link time with one that always fails, so running
   out of memory gives NULL instead of a jump into the OS at a bad moment.
   Same idea as CGDoom's src/gint/no_osheap.c. */
#include <gint/kmalloc.h>
#include <stddef.h>

static void *os_malloc(size_t size, void *data) { (void)size; (void)data; return NULL; }
static void *os_realloc(void *p, size_t size, void *data) { (void)p; (void)size; (void)data; return NULL; }
static void os_free(void *p, void *data) { (void)p; (void)data; }

kmalloc_arena_t kmalloc_arena_osheap = {
    .malloc = os_malloc, .realloc = os_realloc, .free = os_free,
    .malloc_max = NULL, .name = "_os", .start = NULL, .end = NULL,
    .data = NULL, .is_default = 1, .stats = { 0 },
};
