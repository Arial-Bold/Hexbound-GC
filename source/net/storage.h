/* storage.h - the SD card, and where Hexbound Legends keeps its own files: the
 * folder its .dol was started from, or apps/hexbound. */
#pragma once
#include <stdbool.h>
#include <stddef.h>

bool  storage_init(void);                        /* mounts the SD card (SD2SP2, SD Gecko or GC Loader) */
void  storage_set_program(const char *argv0);   /* the .dol we were started from, if the loader said */
bool  storage_ok(void);                          /* there's an SD card */
const char *storage_root(void);                  /* "sd:/" */
const char *storage_app_dir(void);               /* e.g. "sd:/apps/hexbound" */
const char *storage_program_file(void);          /* the running .dol, or NULL if not known */
void  storage_path(char *out, size_t cap, const char *name);   /* a file in the app's folder */
char *storage_read(const char *path, size_t *len);             /* malloc'd, NUL-terminated; NULL if missing */
bool  storage_write_atomic(const char *path, const void *data, size_t len);
/* (storage_bg.c) the same, from a background thread, so the caller never waits on the card:
 * the data is copied, and a newer copy of the same file replaces one not yet written.
 * storage_read waits for a file that is being written; storage_flush waits for them all. */
bool  storage_write_later(const char *path, const void *data, size_t len);
bool  storage_writing(const char *path);         /* that file (NULL: any) is still to be written */
void  storage_flush(void);
bool  storage_is_file(const char *path);
bool  storage_is_dir(const char *path);
char *storage_read_other_cacert(size_t *len);    /* another app's cacert.pem on the card */
