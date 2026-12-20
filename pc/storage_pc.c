/* (PC test builds) storage.h on the PC: the app's folder is pc/sd/apps/hexbound */
#include "net/storage.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
static char dir[256] = "pc/sd/apps/hexbound";
bool storage_init(void) { mkdir("pc/sd", 0755); mkdir("pc/sd/apps", 0755); mkdir(dir, 0755); return true; }
void storage_set_program(const char *a) { (void)a; }
bool storage_ok(void) { return true; }
const char *storage_root(void) { return "pc/sd/"; }
const char *storage_app_dir(void) { return dir; }
const char *storage_program_file(void) { return NULL; }
void storage_path(char *out, size_t cap, const char *name) { snprintf(out, cap, "%s/%s", dir, name); }
char *storage_read(const char *path, size_t *len) {
	if (storage_writing(path)) storage_flush();
	FILE *f = fopen(path, "rb"); if (!f) return NULL;
	fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
	char *b = malloc((size_t)n + 1); size_t got = fread(b, 1, (size_t)n, f); fclose(f); b[got] = 0; if (len) *len = got; return b;
}
bool storage_write_atomic(const char *path, const void *data, size_t len) {
	char tmp[512]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
	FILE *f = fopen(tmp, "wb"); if (!f) return false; fwrite(data, 1, len, f); fclose(f); return rename(tmp, path) == 0;
}
bool storage_is_file(const char *p) { struct stat s; return !stat(p, &s) && S_ISREG(s.st_mode); }
bool storage_is_dir(const char *p) { struct stat s; return !stat(p, &s) && S_ISDIR(s.st_mode); }
char *storage_read_other_cacert(size_t *len) { (void)len; return NULL; }
