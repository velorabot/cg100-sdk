/* cg: the receiving end of a file upload over the remote link. lib/remote.c
   hands it the "putb", "putc", "pute" and "putv" messages; nothing in it
   needs gint, so cgos/tests/puthost.c runs it on the PC with files in RAM.
   See putrecv.c for the protocol. */
#ifndef CG_PUTRECV_H
#define CG_PUTRECV_H

#include <stdbool.h>
#include <stdint.h>

/* Largest packed upload (or part of one) held in RAM: bigger blocks from
   malloc run into memory the OS still uses (a 1.1 MB upload froze the
   calculator). */
#define PUT_CAP (900u << 10)

/* Supplied by the caller (remote.c on the calculator, the host test) */
int put_io_read(void *dst, uint32_t size);     /* the message's payload; < 0: none came */
void put_io_reply(char const *text);           /* a text message back */

/* The text of PUTLAST.TXT as this run of the add-in found it (once, before
   the first message): it says where an upload in parts got to. */
void put_state(char const *putlast);
void put_begin(uint32_t size);                 /* "putb" with a payload of size bytes */
void put_chunk(uint32_t size);                 /* "putc" */
void put_version(void);                        /* "putv" */
/* "pute", with the link already closed: saves, writes PUTLAST.TXT and puts
   its text in t (the caller then leaves with code 3). Returns the text's length. */
int put_save(char *t, int max);

/* lib/files.c (cg.h), declared here too so the host test needs no gint */
int file_write(char const *name, void const *data, int size);
int file_write_part(char const *name, int offset, void const *data, int size, int total);
int file_read_part(char const *name, int offset, void *buf, int size);
int file_size(char const *name);
int file_delete(char const *name);
int cg_lz_unpack(uint8_t const *s, int slen, uint8_t *dst, int dmax);

#endif
