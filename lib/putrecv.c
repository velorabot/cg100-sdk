/* cg: the receiving end of a file upload over the remote link (putrecv.h).

   An upload: "putb" (name and sizes), "putc" parts of up to 1024 bytes, each
   answered "ok <bytes so far>", then "pute": remote.c closes the link, the
   file is saved, the result goes into PUTLAST.TXT and the add-in leaves with
   code 3, so MPM starts it again from storage (the new one, if it was
   CGOS.g3a) and the laptop asks "putstat" for the result.
     putb 16 bytes: name[12], size                 (raw data)
     putb 20 bytes: name[12], packed size, size    (blocks of [packed length]
                    [length][LZ data], at most 32 KiB each, unpacked on save)

   The data waits in RAM until "pute": saving with the link open freezes the
   calculator, and a link opened again in the same run never came back. RAM
   past PUT_CAP isn't safe, so before cab1 a packed upload stopped at 900 KiB.
   Since cab1 a bigger file comes in parts, one per run of the add-in:
     putb 28 bytes: name[12], packed size of this part, file size, at, stage
   (all big-endian). "at" is where the part starts in the file. Every part
   before "stage" is saved into PUTPART.BIN (stage bytes long) and the add-in
   restarts as it is; the last part starts at "stage", and its "pute" writes
   the file from PUTPART.BIN, then the part itself, and deletes PUTPART.BIN.
   Between parts PUTLAST.TXT says "part <name> <end> <size> <stage> <rc>", so
   the next run knows where the last one stopped, and "putstat" shows it.
   "putv" answers "putv 2 <largest packed part>". A CG100+ from before cab1
   doesn't answer "putv" at all: the laptop then knows it takes one part of
   at most 900 KiB packed. */
#include "putrecv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char const STAGE[] = "PUTPART.BIN";
static char const PROBE[] = "PUTROOM.BIN";

static char g_name[13];
static uint8_t *g_buf;
static uint32_t g_size, g_got, g_total, g_at, g_stage;
static bool g_parts;
static uint8_t g_out[32768];

/* The part saved by the run before this one (PUTLAST.TXT "part ...") */
static struct { bool valid; char name[13]; uint32_t end, total, stage; int rc; } g_last;

static uint32_t be32(uint8_t const *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static void reply(char const *fmt, uint32_t a)
{
    char t[48];
    snprintf(t, sizeof t, fmt, (unsigned)a);
    put_io_reply(t);
}

/* "<digits>" at *p: the number, or false */
static bool digits(char const **p, uint32_t *v)
{
    char const *s = *p;
    if(*s < '0' || *s > '9')
        return false;
    uint32_t n = 0;
    while(*s >= '0' && *s <= '9')
        n = n * 10 + (uint32_t)(*s++ - '0');
    *v = n;
    *p = s;
    return true;
}

/* " <digits>" */
static bool num(char const **p, uint32_t *v)
{
    if(**p != ' ')
        return false;
    (*p)++;
    return digits(p, v);
}

void put_state(char const *putlast)
{
    free(g_buf);
    g_buf = NULL;
    g_size = g_got = g_total = g_at = g_stage = 0;
    g_parts = false;
    memset(&g_last, 0, sizeof g_last);
    if(!putlast || strncmp(putlast, "part ", 5))
        return;
    char const *p = putlast + 5;
    int k = 0;
    while(*p && *p != ' ' && k < 12)
        g_last.name[k++] = *p++;
    g_last.name[k] = 0;
    uint32_t rc;
    if(!num(&p, &g_last.end) || !num(&p, &g_last.total) || !num(&p, &g_last.stage))
        return;
    if(*p++ != ' ')
        return;
    bool neg = *p == '-';
    if(neg) p++;
    if(!digits(&p, &rc) || *p)
        return;
    g_last.rc = neg ? -(int)rc : (int)rc;
    g_last.valid = true;
}

void put_version(void)
{
    reply("putv 2 %u", PUT_CAP);
}

void put_begin(uint32_t size)
{
    uint8_t head[28];
    free(g_buf);
    g_buf = NULL;
    g_got = 0;
    g_parts = false;
    g_at = g_stage = 0;
    if((size != 16 && size != 20 && size != 28) || put_io_read(head, size) < 0) { reply("error %u", 1); return; }
    memcpy(g_name, head, 12);
    g_name[12] = 0;
    g_size = be32(head + 12);
    g_total = size >= 20 ? be32(head + 16) : 0;
    if(size == 28) {
        g_parts = true;
        g_at = be32(head + 20);
        g_stage = be32(head + 24);
        bool ok = g_total > 0 && g_stage < g_total && g_at <= g_stage;
        /* a later part goes on from where the run before stopped */
        if(ok && g_at > 0)
            ok = g_last.valid && g_last.rc == 0 && !strcmp(g_last.name, g_name)
                && g_last.end == g_at && g_last.total == g_total && g_last.stage == g_stage;
        if(!ok) { reply("error %u", 6); return; }
    }
    if(g_size > PUT_CAP) { reply("error %u", 5); return; }
    g_buf = malloc(g_size + 1);
    if(!g_buf) { reply("error %u", 2); return; }
    reply("ok %u", 0);
}

void put_chunk(uint32_t size)
{
    static uint8_t tmp[1024];
    if(size > sizeof tmp || put_io_read(tmp, size) < 0) { reply("error %u", 3); return; }
    if(!g_buf || g_got + size > g_size) { reply("error %u", 4); return; }
    memcpy(g_buf + g_got, tmp, size);
    g_got += size;
    reply("ok %u", g_got);
}

/* One block of the LZ format the laptop packs with: a token (literal count
   << 4 | match length - 4, 15 = more bytes follow), the literals, then a
   2-byte offset back into the output; the block ends after literals. */
int cg_lz_unpack(uint8_t const *s, int slen, uint8_t *dst, int dmax)
{
    uint8_t const *se = s + slen;
    uint8_t *d = dst, *de = dst + dmax;
    while(s < se) {
        int tok = *s++, lit = tok >> 4, b;
        if(lit == 15) do { if(s >= se) return -1; b = *s++; lit += b; } while(b == 255);
        if(lit > se - s || lit > de - d) return -1;
        memcpy(d, s, lit);
        d += lit; s += lit;
        if(s >= se) break;
        if(se - s < 2) return -1;
        int off = s[0] | (s[1] << 8), ml = (tok & 15) + 4;
        s += 2;
        if((tok & 15) == 15) do { if(s >= se) return -1; b = *s++; ml += b; } while(b == 255);
        if(off == 0 || off > d - dst || ml > de - d) return -1;
        for(int i = 0; i < ml; i++, d++) *d = d[-off];
    }
    return d - dst;
}

/* The packed blocks in RAM, unpacked into name from offset base (a file of
   ftotal bytes; offset 0 makes it anew). Returns the bytes written or < 0. */
static int unpack_to(char const *name, uint32_t base, uint32_t ftotal)
{
    uint32_t in = 0, off = 0;
    int rc = 0;
    while(in + 8 <= g_size && rc >= 0) {
        uint8_t const *h = g_buf + in;
        uint32_t clen = be32(h), rlen = be32(h + 4);
        in += 8;
        if(clen > g_size - in || rlen > sizeof g_out) return -201;
        if(cg_lz_unpack(g_buf + in, clen, g_out, rlen) != (int)rlen) return -202;
        rc = file_write_part(name, base + off, g_out, rlen, ftotal);
        in += clen;
        off += rlen;
    }
    return rc < 0 ? rc : (int)off;
}

/* The unpacked length of the blocks in RAM, or -1 when they don't fill it */
static int32_t blocks_length(void)
{
    uint32_t in = 0;
    int32_t raw = 0;
    while(in + 8 <= g_size) {
        uint32_t clen = be32(g_buf + in), rlen = be32(g_buf + in + 4);
        in += 8;
        if(clen > g_size - in || rlen > sizeof g_out) return -1;
        raw += rlen;
        in += clen;
    }
    return in == g_size ? raw : -1;
}

/* Before the old file goes: room for the new one beside PUTPART.BIN? A file
   of the difference is made and deleted again (files take their whole size
   when they're made). Nothing has changed when this says no. */
static int room(void)
{
    static uint8_t const zero[2];
    int old = file_size(g_name);
    if(old < 0) old = 0;
    if(g_total <= (uint32_t)old) return 0;
    int rc = file_write_part(PROBE, 0, zero, 2, (int)(g_total - (uint32_t)old));
    file_delete(PROBE);
    return rc < 0 ? -204 : 0;
}

static int save_part(char *t, int max)
{
    int32_t len = blocks_length();
    bool last = g_at == g_stage;
    int rc;
    if(len <= 0 || (last ? g_at + (uint32_t)len != g_total : g_at + (uint32_t)len > g_stage))
        rc = -203;
    else if(!last) {
        rc = unpack_to(STAGE, g_at, g_stage);
        rc = rc < 0 ? rc : 0;
        return snprintf(t, max, "part %s %u %u %u %d", g_name,
            (unsigned)(rc == 0 ? g_at + (uint32_t)len : g_at), (unsigned)g_total, (unsigned)g_stage, rc);
    }
    else {
        rc = g_stage > 0 ? room() : 0;
        for(uint32_t off = 0; off < g_stage && rc >= 0; off += sizeof g_out) {
            int n = g_stage - off < sizeof g_out ? (int)(g_stage - off) : (int)sizeof g_out;
            rc = file_read_part(STAGE, off, g_out, n);
            if(rc >= 0 && rc != n) rc = -205;
            if(rc >= 0) rc = file_write_part(g_name, off, g_out, n, g_total);
        }
        if(rc >= 0) {
            rc = unpack_to(g_name, g_stage, g_total);
            rc = rc < 0 ? rc : 0;
        }
        if(g_stage > 0)
            file_delete(STAGE);
    }
    return snprintf(t, max, "put %s %u %d", g_name, (unsigned)g_total, rc);
}

int put_save(char *t, int max)
{
    int rc = -200, len;
    if(g_buf && g_got == g_size && g_parts)
        len = save_part(t, max);
    else {
        if(g_buf && g_got == g_size && g_total) {
            rc = unpack_to(g_name, 0, g_total);
            rc = rc < 0 ? rc : (uint32_t)rc == g_total ? 0 : -203;
            g_got = g_total;
        }
        else if(g_buf && g_got == g_size) {
            rc = 0;
            for(uint32_t off = 0; off < g_size && rc >= 0; off += 32768) {
                uint32_t n = g_size - off < 32768 ? g_size - off : 32768;
                rc = file_write_part(g_name, off, g_buf + off, n, g_size);
            }
        }
        /* a whole file came in one go: parts left from an upload that stopped are no use */
        if(rc == 0 && g_last.valid)
            file_delete(STAGE);
        len = snprintf(t, max, "put %s %u %d", g_name, (unsigned)g_got, rc);
    }
    free(g_buf);
    g_buf = NULL;
    if(len >= max) len = max - 1;
    file_write("PUTLAST.TXT", t, len);
    return len;
}
