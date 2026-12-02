/* cg: files.

   Every OS file call runs inside one gint_world_switch(), followed by the
   UTLB repair (tlb/). Paths and data handed to the OS live in P1 memory
   (0x8C......): the "_ld1" heap that MPM announces. A caller's buffer that is
   somewhere else is copied through a P1 bounce buffer. The approach is
   CGDoom's (src/gint/files.c), reduced to whole-file reads and writes. */
#include "cg.h"
#include "tlb/tlb.h"

#include <gint/bfile.h>
#include <gint/gint.h>
#include <gint/kmalloc.h>
#include <gint/usb.h>
#include <string.h>

#define ERR_NAME    -100   /* not an 8.3 name */
#define ERR_MEMORY  -101   /* no P1 memory for the transfer */
#define ERR_ARG     -102
#define ERR_SAVE    -110   /* not a save file, or damaged */
#define ERR_TOOBIG  -111   /* save is larger than the caller's buffer */

#define WRITE_CHUNK (32 << 10)

enum { OP_READ, OP_WRITE, OP_SIZE, OP_DELETE, OP_WRITE_PART, OP_READ_PART, OP_FIND };

typedef struct {
    uint16_t path[32];
    int op;
    uint8_t *buf;     /* P1 */
    int size;
    int offset, total;   /* OP_WRITE_PART (offset: OP_READ_PART too) */
    int result;
    uint16_t found[0x10b];          /* OP_FIND */
    struct BFile_FileInfo info;     /* OP_FIND */
} job_t;

static job_t *g_job;      /* P1 */
static int g_os_calls;

static bool is_p1(void const *p)
{
    uintptr_t a = (uintptr_t)p;
    return a >= 0x80000000u && a < 0xa0000000u;
}

static void *p1_alloc(size_t size)
{
    void *p = kmalloc(size, "_ld1");
    if(p && !is_p1(p)) {
        kfree(p);
        return NULL;
    }
    return p;
}

/* 8.3, from the characters the calculator's own Memory app keeps. */
static bool valid_name(char const *name)
{
    int base = 0, ext = -1;
    if(!name)
        return false;
    for(char const *c = name; *c; c++) {
        if(*c == '.') {
            if(ext >= 0 || base == 0)
                return false;
            ext = 0;
            continue;
        }
        bool ok = (*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z')
            || (*c >= '0' && *c <= '9') || *c == '_' || *c == '-';
        if(!ok)
            return false;
        if(ext >= 0) {
            if(++ext > 3)
                return false;
        }
        else if(++base > 8)
            return false;
    }
    return base > 0 && ext != 0;
}

static int write_all(int fd, uint8_t const *data, int size)
{
    int pos = 0;
    while(pos < size) {
        int chunk = size - pos;
        if(chunk > WRITE_CHUNK)
            chunk = WRITE_CHUNK;
        int rc = BFile_Write(fd, data + pos, chunk);
        /* Bytes written, or the new offset, depending on the file system */
        if(rc != chunk && rc != pos + chunk)
            return (rc < 0) ? rc : -1;
        pos += chunk;
    }
    return 0;
}

/* Runs in the OS world. Keep it to OS calls and plain memory access. */
static int os_job(void *arg)
{
    job_t *j = arg;
    int fd, rc;

    switch(j->op) {
    case OP_SIZE:
        fd = BFile_Open(j->path, BFile_ReadOnly);
        if(fd < 0) { j->result = fd; break; }
        j->result = BFile_Size(fd);
        BFile_Close(fd);
        break;

    case OP_READ:
        fd = BFile_Open(j->path, BFile_ReadOnly);
        if(fd < 0) { j->result = fd; break; }
        rc = BFile_Size(fd);
        if(rc >= 0) {
            int fsize = rc, n = (fsize < j->size) ? fsize : j->size;
            if(n > 0) {
                rc = BFile_Read(fd, j->buf, n, 0);
                /* Bytes read, or bytes remaining, depending on the OS */
                rc = (rc == n || (rc >= 0 && rc == fsize - n)) ? n
                   : (rc < 0) ? rc : -1;
            }
            else rc = 0;
        }
        j->result = rc;
        BFile_Close(fd);
        break;

    case OP_READ_PART:
        fd = BFile_Open(j->path, BFile_ReadOnly);
        if(fd < 0) { j->result = fd; break; }
        rc = BFile_Size(fd);
        if(rc >= 0) {
            /* Never ask for more than is there (Fugue pads with zeros) */
            int left = rc - j->offset, n = (left < j->size) ? left : j->size;
            if(n > 0) {
                rc = BFile_Read(fd, j->buf, n, j->offset);
                /* Bytes read, or bytes remaining, depending on the OS */
                rc = (rc == n || (rc >= 0 && rc == left - n)) ? n
                   : (rc < 0) ? rc : -1;
            }
            else rc = 0;
        }
        j->result = rc;
        BFile_Close(fd);
        break;

    case OP_WRITE: {
        int existing = -1;
        fd = BFile_Open(j->path, BFile_ReadOnly);
        if(fd >= 0) {
            existing = BFile_Size(fd);
            BFile_Close(fd);
        }
        /* Same size: overwrite in place (fast, nothing moves in storage) */
        if(existing == j->size && j->size > 0) {
            fd = BFile_Open(j->path, BFile_WriteOnly);
            if(fd >= 0) {
                rc = write_all(fd, j->buf, j->size);
                BFile_Close(fd);
                if(rc >= 0) { j->result = 0; break; }
            }
        }
        if(existing >= 0) {
            rc = BFile_Remove(j->path);
            if(rc < 0 && rc != BFile_EntryNotFound) { j->result = rc; break; }
        }
        int size = j->size;
        rc = BFile_Create(j->path, BFile_File, &size);
        if(rc >= 0) {
            fd = BFile_Open(j->path, BFile_WriteOnly);
            rc = (fd < 0) ? fd : (j->size > 0) ? write_all(fd, j->buf, j->size) : 0;
            if(fd >= 0)
                BFile_Close(fd);
        }
        if(rc < 0)
            BFile_Remove(j->path);   /* no half-written file left behind */
        j->result = (rc < 0) ? rc : 0;
        break;
    }

    case OP_WRITE_PART: {
        /* offset 0: a new file of the total size; then each part in place */
        if(j->offset == 0) {
            rc = BFile_Remove(j->path);
            if(rc < 0 && rc != BFile_EntryNotFound) { j->result = rc; break; }
            int total = j->total;
            rc = BFile_Create(j->path, BFile_File, &total);
            if(rc < 0) { j->result = rc; break; }
        }
        fd = BFile_Open(j->path, BFile_WriteOnly);
        if(fd < 0) { j->result = fd; break; }
        if(j->offset) BFile_Seek(fd, j->offset);
        rc = write_all(fd, j->buf, j->size);
        BFile_Close(fd);
        j->result = (rc < 0) ? rc : 0;
        break;
    }

    case OP_FIND: {
        /* MPM's own filter and order (FindAddins), so list positions agree */
        int h = -1, n = 0;
        rc = BFile_FindFirst(j->path, &h, j->found, &j->info);
        while(rc == 0 && n < j->size) {
            if(j->info.type != 0x00 && j->info.file_size >= 0x7002) {
                file_entry_t *e = (file_entry_t *)j->buf + n;
                int k = 0;
                for(; k < 15 && j->found[k]; k++) e->name[k] = (char)j->found[k];
                e->name[k] = 0;
                e->size = j->info.file_size;
                n++;
            }
            rc = BFile_FindNext(h, j->found, &j->info);
        }
        BFile_FindClose(h);
        j->result = n;
        break;
    }

    case OP_DELETE:
        rc = BFile_Remove(j->path);
        j->result = (rc >= 0 || rc == BFile_EntryNotFound) ? 0 : rc;
        break;
    }
    return 0;
}

/* The OS call with the USB link open freezes the calculator (seen when
   CG100+ started with the cable in and read the add-in list). Close the
   link around every OS call and open it again after. */
static void os_call(job_t *job)
{
    bool usb = usb_is_open();
    if(usb) cg_remote_stop();
    gint_world_switch(GINT_CALL(os_job, (void *)job));
    gtlb_repair();
    g_os_calls++;
    if(usb) cg_remote_start();
}

static int run(int op, char const *name, uint8_t *p1buf, int size)
{
    if(!valid_name(name))
        return ERR_NAME;
    if(!g_job && !(g_job = p1_alloc(sizeof *g_job)))
        return ERR_MEMORY;

    static char const prefix[] = "\\\\fls0\\";
    int n = 0;
    for(int i = 0; prefix[i]; i++)
        g_job->path[n++] = (uint8_t)prefix[i];
    for(int i = 0; name[i]; i++)
        g_job->path[n++] = (uint8_t)name[i];
    g_job->path[n] = 0;

    g_job->op = op;
    g_job->buf = p1buf;
    g_job->size = size;
    g_job->result = -1;

    os_call(g_job);
    return g_job->result;
}

int file_size(char const *name)
{
    return run(OP_SIZE, name, NULL, 0);
}

int file_delete(char const *name)
{
    return run(OP_DELETE, name, NULL, 0);
}

int file_read(char const *name, void *buf, int max)
{
    if(!buf || max < 0)
        return ERR_ARG;
    if(max == 0)
        return 0;
    if(is_p1(buf))
        return run(OP_READ, name, buf, max);

    uint8_t *bounce = p1_alloc(max);
    if(!bounce)
        return ERR_MEMORY;
    int rc = run(OP_READ, name, bounce, max);
    if(rc > 0)
        memcpy(buf, bounce, rc);
    kfree(bounce);
    return rc;
}

/* Part of a file, for streaming: up to size bytes from offset. */
int file_read_part(char const *name, int offset, void *buf, int size)
{
    if(!buf || offset < 0 || size < 0)
        return ERR_ARG;
    if(size == 0)
        return 0;
    if(!g_job && !(g_job = p1_alloc(sizeof *g_job)))
        return ERR_MEMORY;
    g_job->offset = offset;
    if(is_p1(buf))
        return run(OP_READ_PART, name, buf, size);

    uint8_t *bounce = p1_alloc(size);
    if(!bounce)
        return ERR_MEMORY;
    int rc = run(OP_READ_PART, name, bounce, size);
    if(rc > 0)
        memcpy(buf, bounce, rc);
    kfree(bounce);
    return rc;
}

int file_write(char const *name, void const *data, int size)
{
    if(size < 0 || (size > 0 && !data))
        return ERR_ARG;
    /* The OS writes even sizes only: pad with one zero byte */
    int even = (size + 1) & ~1;
    uint8_t *bounce = NULL;
    if(even > 0) {
        bounce = p1_alloc(even);
        if(!bounce)
            return ERR_MEMORY;
        memcpy(bounce, data, size);
        if(even > size)
            bounce[size] = 0;
    }
    int rc = run(OP_WRITE, name, bounce, even);
    kfree(bounce);
    return rc;
}

/* A big file written in parts (each its own OS call, so neither the P1
   bounce buffer nor the time spent in the OS grows with the file): call with
   offset 0 first (creates the file of size total), then the following parts
   in order. Sizes must be even except the last part. */
int file_write_part(char const *name, int offset, void const *data, int size, int total)
{
    if(size < 0 || offset < 0 || total < offset + size)
        return ERR_ARG;
    int even = (size + 1) & ~1;
    uint8_t *bounce = p1_alloc(even > 0 ? even : 2);
    if(!bounce)
        return ERR_MEMORY;
    memcpy(bounce, data, size);
    if(even > size) bounce[size] = 0;
    if(!g_job && !(g_job = p1_alloc(sizeof *g_job))) { kfree(bounce); return ERR_MEMORY; }
    g_job->offset = offset;
    g_job->total = (total + 1) & ~1;
    int rc = run(OP_WRITE_PART, name, bounce, even);
    kfree(bounce);
    return rc;
}

//--- Saves: "CGSV", length, checksum, data ---

typedef struct {
    char magic[4];
    uint32_t size;
    uint32_t sum;
} save_head_t;

static uint32_t checksum(uint8_t const *p, int n)
{
    uint32_t a = 1, b = 0;   /* Adler-32 */
    for(int i = 0; i < n; i++) {
        a = (a + p[i]) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

int save_write(char const *name, void const *data, int size)
{
    if(size < 0 || (size > 0 && !data))
        return ERR_ARG;
    int total = ((int)sizeof(save_head_t) + size + 1) & ~1;
    uint8_t *buf = p1_alloc(total);
    if(!buf)
        return ERR_MEMORY;

    save_head_t head = { { 'C', 'G', 'S', 'V' }, (uint32_t)size, checksum(data, size) };
    memcpy(buf, &head, sizeof head);
    memcpy(buf + sizeof head, data, size);
    if(total > (int)sizeof head + size)
        buf[total - 1] = 0;

    int rc = valid_name(name) ? run(OP_WRITE, name, buf, total) : ERR_NAME;
    kfree(buf);
    return rc;
}

int save_read(char const *name, void *out, int max)
{
    if(!out || max < 0)
        return ERR_ARG;
    int total = (int)sizeof(save_head_t) + max + 1;
    uint8_t *buf = p1_alloc(total);
    if(!buf)
        return ERR_MEMORY;

    int rc = run(OP_READ, name, buf, total);
    if(rc >= 0) {
        save_head_t head;
        if(rc < (int)sizeof head)
            rc = ERR_SAVE;
        else {
            memcpy(&head, buf, sizeof head);
            int have = rc - (int)sizeof head;
            if(memcmp(head.magic, "CGSV", 4))
                rc = ERR_SAVE;
            else if(head.size > (uint32_t)max)
                rc = ERR_TOOBIG;
            else if((int)head.size > have
                || checksum(buf + sizeof head, head.size) != head.sum)
                rc = ERR_SAVE;
            else {
                memcpy(out, buf + sizeof head, head.size);
                rc = (int)head.size;
            }
        }
    }
    kfree(buf);
    return rc;
}

cg_protect_t cg_protect_info(void)
{
    cg_protect_t p = {
        .pages = gtlb_stats.pages,
        .pinned = gtlb_stats.pinned,
        .repairs = gtlb_stats.repairs,
        .misses = (int)*gtlb_stats.misses,
        .os_calls = g_os_calls,
        .safe_start = gtlb_stats.safe,
    };
    return p;
}

/* The storage files matching a pattern such as "*.g3a" (folders and files
   shorter than a g3a header left out, as MPM does), in the OS's order */
int file_list(char const *pattern, file_entry_t *out, int max)
{
    if(max <= 0)
        return 0;
    if(!g_job && !(g_job = p1_alloc(sizeof *g_job)))
        return ERR_MEMORY;
    uint8_t *buf = p1_alloc(max * sizeof(file_entry_t));
    if(!buf)
        return ERR_MEMORY;
    static char const prefix[] = "\\\\fls0\\";
    int n = 0;
    for(int i = 0; prefix[i]; i++) g_job->path[n++] = (uint8_t)prefix[i];
    for(int i = 0; pattern[i] && n < 31; i++) g_job->path[n++] = (uint8_t)pattern[i];
    g_job->path[n] = 0;
    g_job->op = OP_FIND;
    g_job->buf = buf;
    g_job->size = max;
    g_job->result = -1;
    os_call(g_job);
    int rc = g_job->result;
    if(rc > 0) memcpy(out, buf, rc * sizeof(file_entry_t));
    kfree(buf);
    return rc;
}
